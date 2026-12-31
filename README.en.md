[Italiano](README.md) | [English](README.en.md)

# Code Navigator

[Latest release and downloads](https://github.com/lellomele/CodeNavigator/releases/latest)

<img src="modern/assets/source-navigator.png" width="72" alt="Code Navigator icon">

Desktop application for browsing, searching and editing a project's source files. Qt 6 interface, Rust/SQLite engine and Scintilla/Lexilla editor. Italian is the default language; English, French and German are also available. Inspired by Source-Navigator.

## Installation

Download the **CodeNavigator-…-windows-x64.zip** archive from the [latest release](https://github.com/lellomele/CodeNavigator/releases/latest), extract the entire folder and run **CodeNavigator.exe**. Windows x64; parsers and libraries are included, with no separate installation required.

## Usage

- **File → Open project**: choose the root folder and file extensions to index. **File types** supports sorting and permanent exclusions; **F5** updates changed files. **Rebuild index** analyzes all selected files again.
- Selecting a folder in **Project** limits all searches to that folder and its subfolders. Selecting a file uses its containing folder. **Entire project** restores the root scope.
- Search file contents, symbols or file names using text, wildcards or regular expressions. Whole-word matching, case sensitivity and path filters are available. Click for a preview, double-click to edit. **Open folder** opens the file manager.
- Expand the replacement options, check the files and review the preview before applying changes. **Tools → Restore replacement** recovers the originals.
- **Tools → Cross-references** searches calls, declarations, reads, writes, inheritance and dependencies. Also available from the editor's context menu.
- **File → Print matches** prints matches in selected files or exports a PDF.
- **Ctrl+T** opens Symbols. **Ctrl+Shift+F** focuses search. **Ctrl+Shift+E** expands or restores the editor. Use **View** to reopen a hidden panel.
- Choose **Slate**, **Linen**, **Sage** or **Warm graphite** on the toolbar. **Ctrl+Shift+L** switches between light and dark. **Preferences** controls colors, language, the external editor and reopening the last project.


## Interface

**Ardesia**

![Ardesia](modern/assets/themes/Ardesia.png)

**Lino**

![Lino](modern/assets/themes/Lino.png)

**Salvia**

![Salvia](modern/assets/themes/Salvia.png)

**Grafite-calda**

![Grafite-calda](modern/assets/themes/Grafite-calda.png)

## Limits

Text files up to 32 MiB: UTF-8, UTF-16 with BOM and Windows-1252. Searches show up to 5,000 results and report time limits; preview and printing show up to 200 lines per file. File-name searches include generated folders, exclude metadata and do not follow symbolic links. Cross-references are syntactic: duplicate names, macros, overloads and dynamic calls may produce incomplete results.

Regular expressions do not support lookaround or backreferences in the pattern. In replacements, `$1` and `${name}` refer to capture groups; `$$` inserts a dollar sign. Path filters use wildcards and `/` separators. Multi-file replacements have a journal and recovery copies, but are not a single transaction. Drafts, indexes and recovery copies are stored in the application's local data folder; open logs from **Tools**.

## Building

Requires Rust MSVC, GCC/MinGW, CMake, Ninja, Python 3 and Qt 6 for MinGW with Widgets, Test, Core5Compat and PrintSupport. The current build uses Qt 6.11.2.

```powershell
.\modern\build.ps1 -QtPrefix "C:/msys64/mingw64" -CompilerPrefix "C:/msys64/mingw64" -Package
```

Set the path to your Qt SDK; Rust, CMake, Ninja and Python must be on PATH. The build runs tests and prepares `modern/dist/CodeNavigator.exe` with its dependencies. Editor components and parsers are in `modern/third_party`. Parser sources are attached to releases.

## Copyright and licenses

© 2026 Prof. ing. Raffaele Mele — [InfoTechLab](https://infotechlab.altervista.org/). GPL-3.0-or-later; see [LICENSE](LICENSE) and [Components](modern/THIRD_PARTY.md).
