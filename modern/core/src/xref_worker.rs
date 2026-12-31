//! One isolated subprocess per indexing thread. A job has a single in-flight
//! request, so cancellation, a broken pipe or a deadline invalidates that child.
use crate::{
    parser,
    xref::{self, Edge},
};
use anyhow::{Context, Result, ensure};
use std::{
    io::{self, Read, Write},
    path::PathBuf,
    process::{Child, Command, Stdio},
    sync::{atomic::AtomicBool, mpsc},
    thread,
    time::{Duration, Instant},
};

const LIMIT: usize = 32 * 1024 * 1024;
const MAX_FILES: usize = 128;
type Reply = std::result::Result<Vec<Edge>, String>;

fn write_frame(out: &mut impl Write, bytes: &[u8]) -> Result<()> {
    ensure!(bytes.len() <= LIMIT, "Cross-reference message too large");
    out.write_all(&(bytes.len() as u32).to_le_bytes())?;
    out.write_all(bytes)?;
    out.flush()?;
    Ok(())
}

fn read_frame(input: &mut impl Read, limit: usize) -> Result<Vec<u8>> {
    let mut size = [0; 4];
    input.read_exact(&mut size)?;
    let len = u32::from_le_bytes(size) as usize;
    ensure!(len <= limit, "Cross-reference message too large");
    let mut bytes = vec![0; len];
    input.read_exact(&mut bytes)?;
    Ok(bytes)
}

pub fn serve() -> Result<()> {
    let mut input = io::stdin().lock();
    let mut output = io::stdout().lock();
    for _ in 0..MAX_FILES {
        let extension = read_frame(&mut input, 32)?;
        let text = read_frame(&mut input, LIMIT)?;
        let result = xref::analyze(
            std::str::from_utf8(&text)?,
            std::str::from_utf8(&extension)?,
        )
        .map_err(|e| e.to_string());
        write_frame(&mut output, &serde_json::to_vec(&result)?)?;
    }
    Ok(())
}

struct Session {
    child: Child,
    #[cfg(windows)]
    _job: parser::Job,
    requests: Option<mpsc::Sender<(String, String)>>,
    replies: mpsc::Receiver<Result<Reply>>,
    bridge: Option<thread::JoinHandle<()>>,
    remaining: usize,
}

impl Session {
    fn start() -> Result<Self> {
        let mut command = Command::new(std::env::current_exe()?);
        command
            .arg("xref-worker")
            .stdin(Stdio::piped())
            .stdout(Stdio::piped())
            .stderr(Stdio::inherit());
        #[cfg(windows)]
        {
            use std::os::windows::process::CommandExt;
            command.creation_flags(0x08000000);
        }
        let mut child = command.spawn()?;
        #[cfg(windows)]
        let job = match parser::Job::assign(&child) {
            Ok(job) => job,
            Err(e) => {
                let _ = child.kill();
                let _ = child.wait();
                return Err(e);
            }
        };
        let mut stdin = child
            .stdin
            .take()
            .context("Input del parser non disponibile")?;
        let mut stdout = child
            .stdout
            .take()
            .context("Output del parser non disponibile")?;
        let (requests, receive) = mpsc::channel::<(String, String)>();
        let (send, replies) = mpsc::channel();
        // Blocking pipe writes and reads must both be covered by the parent's deadline.
        let bridge = thread::Builder::new().spawn(move || {
            for (ext, text) in receive {
                let result = (|| -> Result<Reply> {
                    write_frame(&mut stdin, ext.as_bytes())?;
                    write_frame(&mut stdin, text.as_bytes())?;
                    Ok(serde_json::from_slice(&read_frame(&mut stdout, LIMIT)?)?)
                })();
                let failed = result.is_err();
                if send.send(result).is_err() || failed {
                    break;
                }
            }
        });
        let bridge = match bridge {
            Ok(handle) => handle,
            Err(e) => {
                let _ = child.kill();
                let _ = child.wait();
                return Err(e.into());
            }
        };
        Ok(Self {
            child,
            #[cfg(windows)]
            _job: job,
            requests: Some(requests),
            replies,
            bridge: Some(bridge),
            remaining: MAX_FILES,
        })
    }
}

impl Drop for Session {
    fn drop(&mut self) {
        self.requests.take();
        let _ = self.child.kill();
        let _ = self.child.wait();
        if let Some(bridge) = self.bridge.take() {
            let _ = bridge.join();
        }
    }
}

#[derive(Default)]
pub struct Worker(Option<Session>);

impl Worker {
    pub fn run(
        &mut self,
        text: String,
        extension: &str,
        timeout_ms: u64,
        flag: &AtomicBool,
        cancel: &Option<PathBuf>,
    ) -> Result<Vec<Edge>> {
        if !xref::supported(extension) {
            return Ok(Vec::new());
        }
        ensure!(text.len() <= LIMIT, "Cross-reference input limit exceeded");
        let deadline = Instant::now() + Duration::from_millis(timeout_ms);
        let mut session = match self.0.take() {
            Some(s) => s,
            None => Session::start()?,
        };
        session
            .requests
            .as_ref()
            .context("Parser non disponibile")?
            .send((extension.into(), text))
            .map_err(|_| anyhow::anyhow!("Parser interrotto"))?;
        loop {
            ensure!(
                !parser::canceled(flag, cancel),
                "Cross-reference analysis canceled"
            );
            let left = deadline.saturating_duration_since(Instant::now());
            ensure!(!left.is_zero(), "Cross-reference parser timeout");
            match session
                .replies
                .recv_timeout(left.min(Duration::from_millis(25)))
            {
                Ok(result) => {
                    let edges = result
                        .context("Cross-reference parser failed")?
                        .map_err(anyhow::Error::msg)?;
                    session.remaining -= 1;
                    if session.remaining > 0 {
                        self.0 = Some(session);
                    }
                    return Ok(edges);
                }
                Err(mpsc::RecvTimeoutError::Disconnected) => anyhow::bail!("Parser interrotto"),
                Err(mpsc::RecvTimeoutError::Timeout) => continue,
            }
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn rejects_oversized_and_truncated_frames_before_parsing() {
        let header = u32::MAX.to_le_bytes();
        assert!(read_frame(&mut header.as_slice(), LIMIT).is_err());
        assert!(read_frame(&mut &b"\x04\x00\x00\x00ab"[..], LIMIT).is_err());
        let mut bytes = vec![];
        write_frame(&mut bytes, b"abc").unwrap();
        write_frame(&mut bytes, b"def").unwrap();
        let mut input = bytes.as_slice();
        assert_eq!(read_frame(&mut input, 3).unwrap(), b"abc");
        assert_eq!(read_frame(&mut input, 3).unwrap(), b"def");
    }
}
