#include "query.h"
#include "localization.h"
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QTimer>
#include <memory>
#include <utility>

Query::~Query() {
    // At exit, queued finished/deleteLater events may never reach the event loop.
    cancel();
    for (auto child : findChildren<QProcess *>(Qt::FindDirectChildrenOnly)) {
        if (child->state() != QProcess::NotRunning) {
            child->kill();
            child->waitForFinished(1500);
        }
    }
}

void Query::cancel() {
    if (!current)
        return;
    auto p = std::exchange(current, nullptr);
    p->disconnect(this);
    if (p->state() == QProcess::NotRunning) {
        p->deleteLater();
        return;
    }
    connect(p, &QProcess::finished, p, &QObject::deleteLater);
    connect(p, &QProcess::errorOccurred, p, [p](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            p->deleteLater();
    });
    p->kill();
}

void Query::start(const QString &program, const QStringList &args, Callback callback) {
    cancel();
    auto p = current = new QProcess(this);
    struct Response {
        QElapsedTimer clock;
        QByteArray output, errors;
        QString failure;
    };
    const auto r = std::make_shared<Response>();
    r->clock.start();
    auto drain = [p, r] {
        r->output += p->readAllStandardOutput();
        r->errors += p->readAllStandardError();
        if (r->output.size() > 64 * 1024 * 1024 || r->errors.size() > 1024 * 1024) {
            r->failure = ui(QStringLiteral("Risposta motore oltre il limite"));
            p->kill();
        }
    };
    connect(p, &QProcess::readyReadStandardOutput, this, drain);
    connect(p, &QProcess::readyReadStandardError, this, drain);
    auto finish = [this, p, r, callback, drain](bool success) {
        if (current != p)
            return;
        current = nullptr;
        p->deleteLater();
        drain();
        QJsonObject data;
        if (r->failure.isEmpty() && !success) {
            r->failure = QJsonDocument::fromJson(r->errors)
                             .object()
                             .value(QStringLiteral("message"))
                             .toString(QString::fromUtf8(r->errors).trimmed());
            if (r->failure.isEmpty())
                r->failure = p->errorString();
        }
        if (r->failure.isEmpty()) {
            data = QJsonDocument::fromJson(r->output).object();
            const auto command = p->arguments().value(0);
            const auto expected = command == QStringLiteral("xref") ? QStringLiteral("xrefs")
                                  : command == QStringLiteral("find-files")
                                      ? QStringLiteral("file_results")
                                      : QStringLiteral("results");
            if (data.value(QStringLiteral("event")) != expected ||
                !data.value(QStringLiteral("results")).isArray())
                r->failure = ui(QStringLiteral("Risposta del motore non valida"));
        }
        data.insert(QStringLiteral("ui_ms"), r->clock.elapsed());
        callback(data, r->failure);
    };
    connect(p, &QProcess::errorOccurred, this, [finish](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            finish(false);
    });
    connect(p, &QProcess::finished, this, [finish](int code, QProcess::ExitStatus status) {
        finish(code == 0 && status == QProcess::NormalExit);
    });
    QTimer::singleShot(15000, p, [p, r] {
        if (p->state() != QProcess::NotRunning) {
            r->failure = ui(QStringLiteral("Tempo limite superato"));
            p->kill();
        }
    });
    p->start(program, args);
}
