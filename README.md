# DiffScope

English ｜ [简体中文](README.zh-CN.md)

DiffScope is a cross-platform file comparison tool inspired by WinMerge and Synchronize It!.
The same C++17 / Qt 6 codebase builds and runs on Windows, Linux and macOS, providing text,
folder, table, image and binary comparison, three-way merge, patch generation/application,
comparison reports, filters, plugins and multi-language syntax highlighting.

![UI interface](assets/cffd.jpg)

## Directory layout

```
DiffScope/
├── CMakeLists.txt          # CMake build (recommended)
├── diffscope.pro           # qmake build (can be opened directly in Qt Creator)
├── README.md
├── README.zh-CN.md
├── resources/
│   ├── qwm.qrc             # resource index
│   ├── icons/app.svg       # application icon
│   ├── icons/wm/           # folder icons (WinMerge resources, GPL-2.0-or-later)
│   └── winmerge-icons/     # toolbar sprite sheet ToolbarEnabled32.png
├── src/
│   ├── main.cpp            # single-instance IPC, theme, command-line entry
│   ├── core/               # UI-independent comparison core
│   │   ├── DiffTypes.h
│   │   ├── DiffEngine.{h,cpp}
│   │   ├── TextDocument.{h,cpp}
│   │   ├── MergeEngine.{h,cpp}
│   │   ├── PatchEngine.{h,cpp}
│   │   ├── FileFilter.{h,cpp}
│   │   ├── FolderCompareEngine.{h,cpp}
│   │   ├── TableCompareEngine.{h,cpp}
│   │   ├── ReportWriter.{h,cpp}
│   │   ├── SyntaxManager.{h,cpp}
│   │   ├── Settings.{h,cpp}
│   │   ├── BackupManager.{h,cpp}
│   │   ├── ShellIntegration.{h,cpp}
│   │   ├── PluginInterface.h
│   │   ├── PluginManager.{h,cpp}
│   │   └── BuiltinPlugins.{h,cpp}
│   └── ui/                 # Qt Widgets UI layer
│       ├── Theme.{h,cpp}
│       ├── UiIcons.{h,cpp}
│       ├── OverviewBar.{h,cpp}
│       ├── SyntaxHighlighter.{h,cpp}
│       ├── DiffPane.{h,cpp}
│       ├── FileCompareView.{h,cpp}
│       ├── FolderCompareDialog.{h,cpp}
│       ├── FolderCompareView.{h,cpp}
│       ├── TableCompareView.{h,cpp}
│       ├── ImageCompareView.{h,cpp}
│       ├── BinaryCompareView.{h,cpp}
│       ├── MergeDialog.{h,cpp}
│       ├── OptionsDialog.{h,cpp}
│       └── MainWindow.{h,cpp}
└── docs/
    ├── 01-architecture.md
    ├── 02-diff-engine.md
    ├── 03-file-compare.md
    ├── 04-folder-compare.md
    ├── 05-table-image-binary.md
    ├── 06-ui-settings-plugins.md
    └── 07-build-guide.md
```

## Quick build

Prerequisites: Qt 6.2+ (Widgets, PrintSupport, Network, Concurrent), CMake 3.16+
or qmake, and a compiler with C++17 support.

```bash
cd DiffScope
cmake -S . -B build/debug -DCMAKE_BUILD_TYPE=Debug
cmake --build build/debug -j

cmake -S . -B build/release -DCMAKE_BUILD_TYPE=Release
cmake --build build/release -j
```

With qmake:

```bash
qmake diffscope.pro "CONFIG+=debug"
make -j
```

The `.pro` file writes products to `build/debug/` and `build/release/`; there is no need to
create a shadow build directory manually.

For a from-scratch Windows setup (without Visual Studio, using MSYS2 + MinGW + Qt6), Linux
dependency installation, macOS builds, windeployqt packaging and troubleshooting, see
[docs/07-build-guide.md](docs/07-build-guide.md).

## Command line

```
DiffScope [options] <left> <right>
DiffScope --merge <base> <left> <right>
DiffScope --project <project file>
```

| Option | Description |
| --- | --- |
| `--folder`, `--dir` | Compare as folders |
| `--image` | Compare as images |
| `--binary` | Hexadecimal binary comparison |
| `--table`, `--csv` | CSV/TSV table comparison |
| `--merge`, `--three-way` | Three-way merge (requires three paths) |
| `--project <file>` | Open a JSON project file |
| `--ignore-case` | Ignore case |
| `--recursive` | Compare folders recursively |
| `--filter:<rule>` | Set folder filters |
| `--new-instance` | Force a new instance |
| `--portable` | Portable mode (settings stored next to the executable) |
| `--help`, `-h` | Show help |

When no type is specified, it is inferred from the paths: two directories start a folder
comparison, two decodable images start an image comparison, two CSV/TSV files start a table
comparison, and everything else uses text comparison. A single path opens a text comparison
with an empty right side.

## UI overview

- **Main window**: tabbed MDI with menus, toolbar and status bar, recent comparisons, project
  files and drag-and-drop. The main toolbar is icon-only, using the official WinMerge
  `ToolbarEnabled32.png` sprite sheet.
- **UI language**: English (default) / Simplified Chinese / Traditional Chinese, powered by
  Qt Linguist (`.ts` → `.qm`).
- **Text comparison**: synchronized scrolling, line numbers, whole-line and intra-line
  difference highlighting, syntax highlighting, find, F7/Shift+F7 difference navigation,
  two-way block copy, save; line filters (`le:` regex), substitution filters, bookmarks
  (F2 family), right-side overview pane, external editor, auto-reload, Myers/Patience/
  Histogram/None algorithms, moved-block detection.
- **Folder comparison**: background-thread comparison, tree results, status coloring,
  copy/delete synchronization (optional recycle bin), 7 comparison methods,
  stop-on-first-difference, time tolerance, rename detection, result filtering,
  double-click to open file comparison, export Text/CSV/HTML/XML reports.
- **Table comparison**: CSV/TSV parsing with configurable delimiter, quote, header and key
  columns; synchronized selection of both tables; colored differing cells.
- **Image comparison**: side-by-side, overlay, difference and heat-map modes with zoom;
  optional OCR text extraction (tesseract).
- **Binary comparison**: dual-pane hex view, colored difference lines, difference navigation;
  configurable bytes per line, offset radix and big-endian words.
- **Three-way merge**: base/left/right three panes, conflict list resolved item by item,
  live preview and save-as.
- **Three-way folder comparison**: left/middle/right three-pane layout, with conflicts and
  one-sided differences classified.
- **Web page comparison**: enter two URLs, download the HTML sources and compare them as text.
- **Other**: configurable diff colors, backup strategies (.bak/timestamp/global directory),
  Windows Explorer context-menu integration, Esc close policy.

## Feature correspondence with WinMerge

| Capability | WinMerge | DiffScope | Notes |
| --- | --- | --- | --- |
| Text line comparison | ✅ | ✅ | Myers / Patience / Histogram / None |
| Intra-line word/character diff | ✅ | ✅ | `DiffEngine::diffWords` |
| Ignore case/whitespace/blank lines/EOL/numbers/comments | ✅ | ✅ | Options and command line |
| Moved-block detection | ✅ | ✅ | Content-signature pairing, separate coloring |
| Syntax highlighting | ✅ | ✅ | 18 languages/configurations |
| Three-way merge | ✅ | ✅ | Conflicts chosen one by one |
| Folder comparison (recursive/filter) | ✅ | ✅ | 7 methods, parallel, rename detection |
| Folder copy/delete sync | ✅ | ✅ | Recursive copy, optional recycle bin |
| Comparison reports | ✅ | ✅ | Text/CSV/HTML/XML |
| Backup (.bak/timestamp/global directory) | ✅ | ✅ | Configured separately for files and folders |
| Configurable diff colors | ✅ | ✅ | 12 color items |
| Patch generation/application | ✅ | ✅ | Unified/Normal, `.orig` backup |
| CSV/TSV table comparison | ✅ | ✅ | Configurable delimiter/quote/header/key columns |
| Image comparison | ✅ | ✅ | Side-by-side/overlay/difference/heat map, optional OCR |
| Binary (hex) comparison | ✅ | ✅ | Difference navigation; bytes/radix/big-endian configurable |
| File filters | ✅ | ✅ | `f:` / `d:` / `!` syntax |
| Plugins (line preprocessing) | ✅ | ✅ | Qt plugins + 4 built-in plugins |
| Command line/single instance/project files | ✅ | ✅ | JSON project files |
| Themes | Partial | ✅ | Light/Dark/Follow system |
| UI languages | ✅ | ✅ | English (default)/Simplified Chinese/Traditional Chinese |
| Archive (compare inside archives) | ✅ | ❌ | Not implemented by design |
| Windows shell integration | ✅ | Partial | HKCU context menu, without TSVN |
| Web page comparison | ✅ | Partial | Downloads HTML sources, compares as text |
| Web diff plugins/autocomplete | ✅ | ❌ | Depends on WinMerge's proprietary plugin system |

## Documentation

1. [Architecture and high-level design](docs/01-architecture.md)
2. [Diff engine detailed design](docs/02-diff-engine.md)
3. [Text comparison view detailed design](docs/03-file-compare.md)
4. [Folder comparison detailed design](docs/04-folder-compare.md)
5. [Table / image / binary comparison detailed design](docs/05-table-image-binary.md)
6. [Main window, settings and plugins detailed design](docs/06-ui-settings-plugins.md)
7. [Windows / Linux / macOS build guide](docs/07-build-guide.md)
8. [Feature differences from WinMerge and parity roadmap](docs/08-winmerge-parity.md)
9. [Full development history (Markdown)](docs/09-development-history.md) ｜ [Word version](docs/09-development-history.docx)

## License

GPL-2.0-or-later.
