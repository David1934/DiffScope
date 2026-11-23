# 01 总体架构与概要设计

## 1. 目标与范围

DiffScope 的目标是用一套 Qt 6 / C++17 源码，在 Windows、Linux、macOS 上提供与
WinMerge 接近的文件比较体验。设计约束如下：

- **跨平台**：不直接调用 Win32 API；文件遍历、编码、路径、单实例、主题均使用 Qt。
- **内核与界面分离**：`src/core` 不依赖任何 Widgets 类，可被命令行工具或测试复用。
- **同步内核 + 异步外壳**：比较算法本身是同步、无状态、可重入的；耗时目录遍历由
  `QtConcurrent` 放入线程池，UI 通过 `QFutureWatcher` 接收结果。
- **不做 Archive**：压缩包内比较按需求排除。
- **可增量维护**：模块边界清晰，新增比较类型只需增加 Engine + View。

## 2. 分层结构

```
+---------------------------------------------------------------+
|                         src/ui (Qt Widgets)                   |
|  MainWindow  FileCompareView  FolderCompareView  Table/Image/  |
|  BinaryCompareView  MergeDialog  OptionsDialog  Theme          |
+-------------------------------+-------------------------------+
                                | 直接调用静态 Engine API
+-------------------------------+-------------------------------+
|                         src/core (Qt Core)                    |
|  DiffEngine  TextDocument  MergeEngine  PatchEngine            |
|  FolderCompareEngine  TableCompareEngine  ReportWriter         |
|  FileFilter  SyntaxManager  Settings  PluginManager            |
+---------------------------------------------------------------+
                                |
+-------------------------------+-------------------------------+
|                     Qt6 Core / Gui / Widgets                  |
|           PrintSupport / Network / Concurrent                 |
+---------------------------------------------------------------+
```

`core` 只使用 QtCore（`QString`、`QFile`、`QRegularExpression`、`QSettings` 等），
不使用 Widgets；`ui` 负责所有窗口、绘制、用户交互与线程调度。

## 3. 模块职责

| 模块 | 文件 | 职责 |
| --- | --- | --- |
| 基础类型 | `core/DiffTypes.h` | `DiffType`、`TextLine`、`DiffBlock`、`WordSpan`、`DiffStats` 等 |
| 行/词比较 | `core/DiffEngine.*` | Myers 行级 diff、行内词/字符 diff、空白规范化、块导航 |
| 文本模型 | `core/TextDocument.*` | 读取/原子保存、编码与 BOM 检测、EOL 统计、二进制判定 |
| 三路合并 | `core/MergeEngine.*` | base/left/right 对齐、冲突识别、按选择输出 |
| 补丁 | `core/PatchEngine.*` | Unified/Normal 补丁生成、解析、带 fuzz 的应用 |
| 过滤器 | `core/FileFilter.*` | WinMerge 风格 `f:` / `d:` / `!` 规则 |
| 文件夹比较 | `core/FolderCompareEngine.*` | 递归遍历、2/3 路比较、内容/文本模式 |
| 表格比较 | `core/TableCompareEngine.*` | CSV/TSV 解析、行列对齐、单元格差异 |
| 报表 | `core/ReportWriter.*` | Text/CSV/HTML/XML 输出 |
| 语法 | `core/SyntaxManager.*` | 扩展名到语言、逐行词法片段 |
| 配置 | `core/Settings.*` | INI 后端、便携模式、比较/编辑器/文件夹/插件配置 |
| 语言 | `core/LanguageManager.*` | 语言代码、翻译器安装、`:/i18n` 下的 `.qm` 加载 |
| 插件 | `core/PluginInterface.h`、`PluginManager.*`、`BuiltinPlugins.*` | 行预处理插件加载与启用 |
| 主题 | `ui/Theme.*` | Fusion 风格、浅/深色板、样式表 |
| 文本窗格 | `ui/DiffPane.*`、`ui/SyntaxHighlighter.*` | 行号、差异底色、行内高亮、语法着色 |
| 文本比较视图 | `ui/FileCompareView.*` | 双栏同步、导航、复制合并、保存、查找 |
| 文件夹视图 | `ui/FolderCompareView.*` | 异步比较、树形结果、同步操作、报表 |
| 其他视图 | `ui/TableCompareView.*`、`ImageCompareView.*`、`BinaryCompareView.*` | 表格/图像/十六进制比较 |
| 合并对话框 | `ui/MergeDialog.*` | 冲突逐项解决、预览、另存 |
| 选项 | `ui/OptionsDialog.*` | 六类设置页 |
| 主窗口 | `ui/MainWindow.*` | MDI、菜单、CLI、MRU、项目、单实例入口、打印 |

## 4. 关键数据流

### 4.1 打开一对文本文件

```
MainWindow::pickAndCompareFiles
  -> FileCompareView::openFiles
       -> TextDocument::load            读取字节、检测编码/BOM/EOL、判定二进制
       -> DiffEngine::diffLines         生成完整块序列（相等块 + 差异块）
       -> DiffPane::setTextLines        填充左右编辑器
       -> FileCompareView::updateHighlights
            -> DiffEngine::diffWords    对 1:1 修改块做行内差异
            -> DiffPane 设置整行/行内 ExtraSelection
```

### 4.2 文件夹比较

```
FolderCompareView::startCompare
  -> QtConcurrent::run(FolderCompareEngine::compare)
       -> 递归遍历 → FileFilter 过滤 → 逐项比较（Fast/SizeOnly/Content/ContentText）
  -> QFutureWatcher::finished
       -> populateTree()                 扁平结果构建目录树
       -> 状态统计 → 状态栏/摘要标签
```

### 4.3 三路合并

```
MergeDialog::openFiles
  -> MergeEngine::merge3(base, left, right, choices)
       -> base→left、base→right 两次对齐
       -> 扫描 base 坐标，合并改动区域，识别冲突
       -> 按 choices 输出：左侧 / 右侧 / 两侧 / 冲突标记
  -> 冲突列表 + 合并预览；用户选择后重新 merge3
```

## 5. 线程模型

- UI 线程：所有 Widget 操作、`DiffEngine` 的行/词比较（通常毫秒级）。
- 工作线程：只有 `FolderCompareView` 的目录比较使用 `QtConcurrent::run`。
  `FolderCompareEngine` 不触碰任何 UI 对象，通过 `bool* aborted` 协作取消。
- 线程安全：`DiffEngine` 全部为静态纯函数；`Settings` 只在 UI 线程访问；
  `PluginManager` 在 UI 线程加载/应用插件。

## 6. 错误处理约定

- `core` 的错误通过 `QString* error` 输出参数返回，返回 `bool` 或空结果。
- 文件写入使用 `QSaveFile`（`TextDocument::save`、项目文件、合并结果），
  避免中断产生半文件。
- UI 层只在用户可见操作失败时弹 `QMessageBox`；普通状态通过状态栏消息反馈。

## 7. 命名与编码约定

- 命名空间统一 `qwm`；文件名与类名一致；公共 API 使用 `static` 纯函数优先。
- 源码、注释、界面文本均为 UTF-8；MSVC 构建增加 `/utf-8`。
- 注释使用中文，说明“为什么”而不是重复代码。
- 新增源文件必须同时更新 `CMakeLists.txt` 与 `diffscope.pro` 的清单。

## 8. 构建与配置

- 两种构建系统等价：CMake 为推荐方式，qmake 便于 Qt Creator。
- Debug/Release 使用独立构建目录，互不覆盖（见 `07-build-guide.md`）。
- 配置默认写入 `QSettings` 的 INI 文件；`--portable` 时写入可执行文件同级
  `diffscope.ini`。

## 9. 扩展点

| 扩展需求 | 推荐做法 |
| --- | --- |
| 新比较类型 | 新增 `core/XxxEngine` + `ui/XxxView`，在 `MainWindow` 注册入口 |
| 新文件预处理 | 实现 `IFilePlugin` 并放入插件目录，或在 `BuiltinPlugins` 注册 |
| 新语法 | 扩展 `SyntaxManager` 的枚举、关键字表与 `tokenizeLine` |
| 新报表格式 | 扩展 `ReportFormat` 与 `ReportWriter::generate` |
| 新主题 | 扩展 `ThemeMode` 与调色板/样式表 |
