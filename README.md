# DiffScope

DiffScope 是 [WinMerge](https://github.com/WinMerge/winmerge) 的跨平台 Qt 重实现。
同一套 C++17 / Qt 6 源码可在 Windows、Linux、macOS 上编译运行，提供文本、文件夹、
表格、图像和二进制比较，三路合并，补丁生成/应用，比较报告，过滤器、插件与
多语言语法高亮。

> 本仓库按需求不实现 WinMerge 的 **Archive 支持**（7z/zip/tar 等压缩包内比较）。
> 其余核心比较能力均已移植或提供等价实现，详见下方“功能矩阵”。

## 目录结构

```
DiffScope/
├── CMakeLists.txt          # CMake 构建（推荐）
├── diffscope.pro           # qmake 构建（Qt Creator 可直接打开）
├── README.md
├── resources/
│   ├── qwm.qrc             # 资源索引
│   ├── icons/app.svg       # 应用图标
│   ├── icons/wm/           # 文件夹图标（WinMerge 资源，GPL-2.0-or-later）
│   └── winmerge-icons/     # 工具栏精灵图 ToolbarEnabled32.png
├── src/
│   ├── main.cpp            # 单实例通讯、主题、命令行入口
│   ├── core/               # 与 UI 无关的比较内核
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
│   └── ui/                 # Qt Widgets 界面层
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

## 快速构建

前置条件：Qt 6.2+（Widgets、PrintSupport、Network、Concurrent）、CMake 3.16+
或 qmake、支持 C++17 的编译器。

```bash
cd DiffScope
cmake -S . -B build/debug -DCMAKE_BUILD_TYPE=Debug
cmake --build build/debug -j

cmake -S . -B build/release -DCMAKE_BUILD_TYPE=Release
cmake --build build/release -j
```

qmake：

```bash
qmake diffscope.pro "CONFIG+=debug"
make -j
```

产物由 `.pro` 统一输出到 `build/debug/` 与 `build/release/`，无需手动创建影子目录。

Windows 从零安装（不使用 Visual Studio，使用 MSYS2 + MinGW + Qt6）、Linux 依赖安装、
macOS 构建、windeployqt 打包与常见问题见
[docs/07-build-guide.md](docs/07-build-guide.md)。

## 命令行

```
DiffScope [选项] <左侧> <右侧>
DiffScope --merge <base> <左侧> <右侧>
DiffScope --project <项目文件>
```

| 选项 | 说明 |
| --- | --- |
| `--folder`, `--dir` | 按文件夹比较 |
| `--image` | 按图像比较 |
| `--binary` | 十六进制二进制比较 |
| `--table`, `--csv` | CSV/TSV 表格比较 |
| `--merge`, `--three-way` | 三路合并（需要三个路径） |
| `--project <文件>` | 打开 JSON 项目文件 |
| `--ignore-case` | 忽略大小写 |
| `--recursive` | 文件夹递归比较 |
| `--filter:<规则>` | 设置文件夹过滤器 |
| `--new-instance` | 强制启动新实例 |
| `--portable` | 便携模式（配置写入程序目录） |
| `--help`, `-h` | 显示帮助 |

未指定类型时按路径自动判定：两个目录进入文件夹比较，两个可解码图像进入图像比较，
两个 CSV/TSV 进入表格比较，其余进入文本比较；只给一个路径时以空右侧打开文本比较。

## 界面速览

- **主窗口**：标签式 MDI，菜单/工具栏/状态栏，最近比较、项目文件、拖放打开。
  主工具栏为纯图标，图标取自 WinMerge 官方 `ToolbarEnabled32.png` 精灵图。
- **界面语言**：英文（默认）/ 简体中文 / 繁體中文，基于 Qt Linguist（`.ts` → `.qm`）。
- **文本比较**：左右同步滚动、行号、整行/行内差异高亮、语法高亮、查找、
  F7/Shift+F7 差异导航、按差异块双向复制、保存；行过滤器（`le:` 正则）、
  替换过滤器、书签（F2 系列）、右侧位置窗格、外部编辑器、自动重载、
  Myers/Patience/Histogram/None 四种算法、移动块检测。
- **文件夹比较**：后台线程比较，树形结果，状态着色，复制/删除同步（可选回收站），
  7 种比较方法、首差异即停、时间容差、重命名检测、结果过滤，
  双击进入文件比较，导出 Text/CSV/HTML/XML 报告。
- **表格比较**：CSV/TSV 解析，可配置分隔符/引号/表头/键列，左右表格同步选择，差异单元格着色。
- **图像比较**：并排/叠加/差值/热区四种模式，缩放；可选 OCR 文本提取（tesseract）。
- **二进制比较**：双栏十六进制，差异行着色，差异导航；可配置每行字节数、偏移进制与大端字。
- **三路合并**：base/left/right 三栏，冲突列表逐项解决，实时预览与另存。
- **三路文件夹比较**：左/中/右三栏结构，冲突与单侧差异分类展示。
- **网页比较**：输入两个 URL，下载 HTML 源后进入文本比较。
- **其他**：可配置差异颜色、备份策略（.bak/时间戳/全局目录）、
  Windows 资源管理器右键菜单集成、Esc 关闭策略。

## 与 WinMerge 的功能对应

| 能力 | WinMerge | DiffScope | 说明 |
| --- | --- | --- | --- |
| 文本行比较 | ✅ | ✅ | Myers / Patience / Histogram / None |
| 行内词/字符级差异 | ✅ | ✅ | `DiffEngine::diffWords` |
| 忽略大小写/空白/空行/EOL/数字/注释 | ✅ | ✅ | 选项与命令行 |
| 移动块检测 | ✅ | ✅ | 内容签名配对，独立着色 |
| 语法高亮 | ✅ | ✅ | 18 种语言/配置 |
| 三路合并 | ✅ | ✅ | 冲突逐项选择 |
| 文件夹比较（递归/过滤） | ✅ | ✅ | 7 种比较方法、并行、重命名检测 |
| 文件夹复制/删除同步 | ✅ | ✅ | 递归复制，可移入回收站 |
| 比较报表 | ✅ | ✅ | Text/CSV/HTML/XML |
| 备份（.bak/时间戳/全局目录） | ✅ | ✅ | 文件与文件夹分开配置 |
| 可配置差异颜色 | ✅ | ✅ | 12 个颜色项 |
| 补丁生成/应用 | ✅ | ✅ | Unified/Normal，`.orig` 备份 |
| CSV/TSV 表格比较 | ✅ | ✅ | 分隔符/引号/表头/键列可配置 |
| 图像比较 | ✅ | ✅ | 并排/叠加/差值/热区，可选 OCR |
| 二进制（十六进制）比较 | ✅ | ✅ | 差异行导航，字节数/进制/大端可配置 |
| 文件过滤器 | ✅ | ✅ | `f:` / `d:` / `!` 语法 |
| 插件（行预处理） | ✅ | ✅ | Qt 插件 + 4 个内置插件 |
| 命令行/单实例/项目文件 | ✅ | ✅ | JSON 项目文件 |
| 主题 | 部分 | ✅ | 浅色/深色/跟随系统 |
| 界面语言 | ✅ | ✅ | English（默认）/简体中文/繁體中文 |
| Archive（压缩包内比较） | ✅ | ❌ | 按需求不实现 |
| Windows 外壳集成 | ✅ | 部分 | HKCU 右键菜单，不含 TSVN |
| 网页比较 | ✅ | 部分 | 下载 HTML 源后按文本比较 |
| 网页 diff 插件/自动补全 | ✅ | ❌ | 依赖 WinMerge 专有插件体系 |

## 文档索引

1. [总体架构与概要设计](docs/01-architecture.md)
2. [比较内核详细设计](docs/02-diff-engine.md)
3. [文本比较视图详细设计](docs/03-file-compare.md)
4. [文件夹比较详细设计](docs/04-folder-compare.md)
5. [表格 / 图像 / 二进制比较详细设计](docs/05-table-image-binary.md)
6. [主窗口、设置与插件详细设计](docs/06-ui-settings-plugins.md)
7. [Windows / Linux / macOS 构建指南](docs/07-build-guide.md)
8. [与 WinMerge 的功能差异与补齐路线](docs/08-winmerge-parity.md)
9. [完整开发历史（Markdown）](docs/09-development-history.md) ｜ [Word 版](docs/09-development-history.docx)

## 许可证

GPL-2.0-or-later，与上游 WinMerge 保持一致。
