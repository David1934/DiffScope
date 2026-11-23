# 模块详细设计：主窗口 / 设置 / 插件

本篇描述应用外壳与横向能力：主窗口与视图调度、设置系统、选项对话框、主题、
三路合并对话框、插件框架、命令行、项目文件与单实例机制。

---

## 1. 主窗口 MainWindow

### 1.1 界面结构

`MainWindow` 继承 `QMainWindow`，中央部件为 `QMdiArea`，使用标签式显示
（`TabbedView`），每个比较任务是一个 `QMdiSubWindow`，子窗口内放置具体视图：

| 视图 | 触发方式 | 子窗口标题 |
| --- | --- | --- |
| `FileCompareView` | 比较文件、单文件、拖放 | 两侧文件名 |
| `FolderCompareView` | 比较文件夹、`--folder` | 两侧目录名 |
| `ImageCompareView` | `--image` 或图像扩展名 | 两侧文件名 |
| `BinaryCompareView` | `--binary` 或二进制探测 | 两侧文件名 |
| `TableCompareView` | `--table` / `.csv` / `.tsv` | 两侧文件名 |
| `FileCompareView`（网页） | 文件 → 比较网页 | 两个 URL |

`addView` 负责 `m_mdi->addSubWindow`、设置 `WA_DeleteOnClose`、`show` 与标题；
`connectView` 统一连接各视图的 `statusMessage` 到状态栏，并连接
`FolderCompareView::openRequested` 到 `onOpenRequested`，实现从文件夹结果双击打开文件比较。

状态栏左侧是临时消息，右侧两个常驻 `QLabel` 显示当前比较对的左右路径，
`updatePathLabels` 在切换标签时刷新。

### 1.2 菜单与快捷键

| 菜单 | 主要项 |
| --- | --- |
| 文件 | 比较文件 `Ctrl+O`、比较文件夹、比较图像、二进制比较、表格比较、比较网页、三路合并、三路文件夹比较、打开项目 `Ctrl+Shift+O`、保存项目 `Ctrl+Shift+P`、最近比较、生成补丁、应用补丁、保存 `Ctrl+S`、另存比较结果、导出文件夹报告、打印 `Ctrl+P`、退出 `Ctrl+Q` |
| 编辑 | 查找 `Ctrl+F`、查找下一个 `F3`、下一个差异 `F7`、上一个差异 `Shift+F7`、复制左侧到右侧 `Alt+Right`、复制右侧到左侧 `Alt+Left`、书签 `F2` / `Ctrl+F2` / `Shift+F2`、外部编辑器 `Ctrl+E` |
| 视图 | 选项 `Ctrl+,`、主题（浅色 / 深色 / 跟随系统）、资源管理器右键菜单安装/移除 |
| 窗口 | 层叠、平铺、关闭当前标签 `Ctrl+W`、关闭所有标签 |
| 帮助 | 关于 DiffScope、关于 Qt |

主工具栏为纯图标（`Qt::ToolButtonIconOnly`，24px），图标取自 WinMerge 官方
`ToolbarEnabled32.png` 精灵图，由 `UiIcons` 按 32px 单元裁切并生成 24/32px
及禁用态；比较文件夹使用单独的文件夹图标。按钮顺序为：比较文件、比较文件夹、
保存、首个/上一个/下一个/末个差异、左→右复制、右→左复制、刷新、选项，
每项均带 toolTip 与 statusTip。
"最近比较"菜单由 `rebuildRecentMenu` 动态构建，数据来自 `History/RecentPairs`。

### 1.3 打开与分发

- `dispatchPaths` 根据扩展名决定视图：图像扩展名走图像比较，`.csv` / `.tsv`
  走表格比较，其余走文本比较；目录则由调用方显式走文件夹比较。
- `openFileCompare` 允许单侧为空（单文件浏览），标题与状态栏相应地只显示已存在的一侧。
- “比较文件夹”先弹出 `FolderCompareDialog`（左右目录、包含子目录、按名称排除目录），
  确认后写入 `Folder/Recursive` 与 `Folder/ExcludedDirectories`；
  `openFolderCompare` 读取 `Folder/Recursive`、`Folder/IncludeHidden`、`Folder/Method`、
  `Folder/IgnoreCase`、`Folder/Filter`、`Folder/ExcludedDirectories`、
  `Folder/ShowSameFiles` 构造成
  `FolderCompareOptions`，再交给视图。
- `saveActive` / `saveActiveAs` 只对 `FileCompareView` 生效；
  `saveActiveSide` 依据当前焦点判断保存左或右。
- `exportReport` 对当前 `FolderCompareView` 调用 `exportReport`；
  `printActive` 把文本视图内容装入 `QTextDocument`，经 `QPrinter` 打印。
- 拖放：`dragEnterEvent` 接受 URL；`dropEvent` 取前两个本地路径交给 `dispatchPaths`，
  单个路径则打开单侧比较。

### 1.4 关闭与持久化

`closeEvent` 遍历所有子窗口，若存在 `FileCompareView::isModified()` 且
`General/ConfirmExit` 为真，则弹出确认框；用户取消时 `event->ignore()`。
随后 `writeSettings` 保存窗口几何与状态（`Window/Geometry`、`Window/State`），
并 `Settings::sync()` 落盘。

`readSettings` 在构造时恢复几何与状态。

---

## 2. 命令行

`handleCommandLine` 解析参数（不含程序名），未知 `-` 开头参数被忽略以保持兼容。

| 参数 | 含义 |
| --- | --- |
| `--folder` / `--dir` | 按文件夹比较 |
| `--image` | 按图像比较 |
| `--binary` | 十六进制比较 |
| `--table` / `--csv` | 表格比较 |
| `--merge` / `--three-way` | 三路合并，需要三个路径 |
| `--project <文件>` | 打开 JSON 项目 |
| `--ignore-case` | 写入 `General/IgnoreCase=true` |
| `--recursive` | 写入 `Folder/Recursive=true` |
| `--filter:<规则>` | 写入 `Folder/Filter` |
| `--new-instance` | 跳过单实例转发（`main.cpp` 处理） |
| `--portable` | 便携模式（`main.cpp` 处理） |
| `--help` / `-h` | 打印用法并退出（`main.cpp` 处理） |

分发优先级：`--project` > 三路合并 > 两个位置参数（按标志选择视图）> 单个位置参数
（单侧文件比较）。`--help` 与单实例判断在 `main.cpp` 中先于窗口创建完成。

---

## 3. 项目文件

项目文件是 UTF-8 JSON 对象，字段如下：

```json
{
  "version": 1,
  "mode": "file | folder | image | binary | table",
  "left": "/path/to/left",
  "right": "/path/to/right"
}
```

`saveProjectFile` 从当前活动视图反推 `mode` 与两侧路径，使用 `QSaveFile` 原子写入，
成功后加入 `History/RecentProjects`。`openProjectFile` 校验 JSON 对象与
`QJsonParseError`，再按 `mode` 打开对应视图；未知 `mode` 回退为文件比较。

---

## 4. 单实例机制

`main.cpp` 中的流程：

1. 解析 `--portable` 后立即调用 `Settings::setPortableMode`，确保后续读取的是便携配置。
2. 读取 `Appearance/Theme` 并 `Theme::apply`。
3. 若 `General/SingleInstance` 为真且未指定 `--new-instance`：
   - 先尝试 `QLocalSocket` 连接 `DiffScope.SingleInstance`；成功后把参数用 `\n` 连接发送，
     等待写入完成即退出。
   - 连接失败则创建 `QLocalServer`，先 `removeServer` 清理残留，再 `listen`；
     监听失败只降级为多实例，不影响主功能。
4. 服务端在 `newConnection` 中取出连接，连接 `readyRead` 处理参数，并在
   `bytesAvailable() > 0` 时立即处理一次，避免数据已到达但信号已错过的竞态；
   处理后 `raise()` + `activateWindow()` 把已有窗口带到前台。

参数使用换行分隔而非命令行转义，避免路径中的空格与引号问题。

---

## 5. 设置系统 Settings

### 5.1 存储

`Settings` 为单例，后端是 `QSettings::IniFormat`：

- 普通模式：由 `QApplication` 的组织名/应用名决定系统配置目录。
- 便携模式：INI 写在可执行文件同级目录，适合 U 盘携带。
- `settingsPath()` 暴露实际路径；`sync()` 强制落盘；`value/setValue/remove/contains`
  提供通用键值访问。

### 5.2 键布局

| 分组 | 键 | 说明 |
| --- | --- | --- |
| General | `IgnoreCase` / `Whitespace` / `IgnoreBlankLines` / `IgnoreEol` / `WordLevel` / `CharLevel` / `MaxEditDistance` / `TimeBudgetMs` | 映射到 `DiffEngine::Options` |
| General | `IgnoreNumbers` / `IgnoreComments` / `CommentStyle` / `IgnoreMissingEol` / `IgnoreCodepage` / `Algorithm` / `DetectMovedBlocks` | 比较算法与忽略规则 |
| General | `SingleInstance` / `ConfirmExit` / `BackupFiles` / `CloseWithEsc` / `PluginDirectory` | 应用行为 |
| General | `FirstDiffOnOpen` / `AutoReload` / `PreserveTimestamps` / `EscPolicy` | 行为细项 |
| System | `ExternalEditor` / `DeleteToTrash` | 外部编辑器与删除策略 |
| Compare | `ReplaceFilters` | 比较前应用的替换正则 |
| General | `Language` | `en` / `zh_CN` / `zh_TW`，默认 `en` |
| Editor | `FontFamily` / `FontSize` / `WordWrap` / `ShowLineNumbers` / `HighlightSyntax` / `ShowWhitespace` / `TabWidth` / `TabUseSpaces` / `AutoIndent` / `HighlightCurrentLine` | 映射到 `EditorOptions` |
| Folder | `Recursive` / `IncludeHidden` / `Method` / `IgnoreCase` / `Filter` | 文件夹比较默认值 |
| Folder | `StopAfterFirstDiff` / `TimestampTolerance` / `IgnoreReparsePoints` / `BigFileThresholdMB` / `ThreadCount` / `DetectRenames` / `IncludeUniqueSubdirs` | 文件夹补充选项（`FolderExtraOptions`） |
| Backup | `Enabled` / `ForFileCompare` / `ForFolderCompare` / `UseGlobalDirectory` / `GlobalDirectory` / `UseTimestamp` / `TimestampFormat` | 映射到 `BackupOptions` |
| Binary | `BytesPerRow` / `OffsetRadix` / `BigEndianWords` | 二进制视图 |
| Table | `Delimiter` / `Quote` / `HasHeader` / `KeyColumn` | 表格视图 |
| Image | `OcrEnabled` | 图像 OCR（调用外部 tesseract） |
| Appearance | `Theme` | `light` / `dark` / `system` |
| Appearance/Colors | 12 个颜色键（`diffAdded`、`diffRemoved`、`diffModified`、`inlineDiff`、`moved`、`whitespace`、`margin`、`folder*`） | 用户覆盖的差异颜色 |
| History | `RecentPairs`（扁平字符串列表，左右成对）、`Recent/Projects` | 历史记录 |
| Window | `Geometry` / `State` | 窗口布局 |
| Plugins | `<名称>/enabled`、`IgnoreRegexp/pattern`、`IgnoreColumns/columns` | 插件开关与配置 |

`diffOptions()` / `setDiffOptions()` 与 `editorOptions()` / `setEditorOptions()`
负责结构体与 INI 键之间的双向映射，是 UI 与引擎之间唯一的配置桥梁。

---

## 6. 选项对话框 OptionsDialog

八个标签页，构建后 `loadFromSettings` 填充控件，`accept` 时 `saveToSettings` 再调用基类：

| 标签 | 控件 | 写入位置 |
| --- | --- | --- |
| 常规 | 单实例、退出确认、Esc 关闭策略、首差异滚动、自动重载、保留时间戳、回收站删除、主题、界面语言、外部编辑器、替换过滤器 | `General/*`、`Appearance/Theme` |
| 比较 | 忽略大小写、空白模式、忽略空行/行尾/缺失末尾 EOL/数字/注释、注释风格、词/字符级、算法（Myers/Patience/Histogram/None）、最大编辑距离、移动块检测 | `General/*` |
| 编辑器 | 字体、字号、自动换行、行号、语法高亮、显示空白、自动缩进、当前行、Tab 宽度/空格、文件编码（`File/Encoding`） | `Editor/*`、`File/Encoding` |
| 文件夹 | 递归、隐藏文件、忽略大小写、7 种比较方法、过滤器、首差异即停、忽略重解析点、重命名检测、时间容差、文本比较阈值、线程数 | `Folder/*` |
| 备份 | 启用、文件/文件夹分别开关、全局备份目录、时间戳后缀与格式 | `Backup/*` |
| 颜色 | 12 个颜色按钮 + 恢复默认 | `Appearance/Colors/*` |
| 表格与二进制 | 分隔符、引号、表头、键列；每行字节数、偏移进制、大端字；OCR 开关 | `Table/*`、`Binary/*`、`Image/*` |
| 插件 | 插件列表与启用勾选 | `Plugins/<名称>/enabled` |

插件列表来自 `PluginManager::instance().plugins()`，勾选状态经 `setEnabled` 写入，
`PluginManager` 内部同步 `Settings`。

---

## 6.1 国际化（i18n）

- 源字符串统一使用英文并包在 `tr()` / `QObject::tr()` /
  `QCoreApplication::translate("main", ...)` 中；`trReport()` 是报表模块的
  翻译入口（上下文 `ReportWriter`）。
- 语言选择保存在 `General/Language`，由 `LanguageManager::currentLanguage()`
  读取；`applyLanguage()` 在 `main.cpp` 中于创建主窗口之前调用。
- 翻译文件：`translations/diffscope_zh_CN.ts`、`diffscope_zh_TW.ts`；
  构建时由 lrelease 生成 `.qm` 并嵌入 `:/i18n`。英文为源语言，无需 `.qm`。
- 切换语言后提示“重启后生效”，因为界面在构造时一次性创建，未实现
  逐控件 `retranslateUi`。

---

## 7. 主题 Theme

`Theme::apply(app, mode)` 设置 `Fusion` 风格，并根据模式选择浅色或深色调色板：

- `Light`：浅灰背景、深色文字、蓝色高亮。
- `Dark`：深灰背景、浅色文字、较亮的选中色。
- `System`：读取系统调色板窗口色的亮度，亮度低于阈值按深色处理。

调色板之外附加一份 QSS，统一 `QToolBar`、`QStatusBar`、`QSplitter`、`QTabBar`
等控件的外观。`Theme::modeName` / `modeFromString` 提供与设置字符串的互转，
`currentMode()` 记录当前模式，供新建视图选择差异底色（基于调色板亮度判断深浅）。

差异与文件夹结果颜色通过 `Theme::color(key)` 读取：优先返回
`Appearance/Colors/<key>` 的用户覆盖值，否则使用 `defaultColor(key)`
（按亮/暗模式给出默认色）。`colorEntries()` 返回 12 个可配置项，
供选项对话框“颜色”页生成按钮；`Settings::resetColors()` 清除全部覆盖。

---

## 8. 三路合并对话框 MergeDialog

布局：顶部三个 `QGroupBox`（Base / Left / Right，只读文本框），中部冲突列表与
"采用左侧 / 采用右侧 / 采用两侧 / 重置"按钮，底部合并预览与保存按钮。

工作流：

1. `openFiles` / `loadTexts` 载入三方行数据，`rebuild` 调用
   `MergeEngine::merge3` 得到 `Result`。
2. `populateConflicts` 按 `result.conflicts` 生成列表项，显示冲突序号与三方行号范围；
   已解决项加前缀标记，保留当前选中项。
3. 选择冲突后，三个文本框滚动到对应区域；点击采用按钮修改 `m_choices[index]` 并
   `rebuild`，从而实时更新预览。
4. `mergedText` 返回合并结果；`unresolvedCount` 返回未解决冲突数，供保存前提示。
5. `saveResult` 使用 `QSaveFile` 原子写入；`saveResultAs` 弹出保存对话框。

"写出冲突标记"复选框对应 `MergeEngine::Options::useConflictMarkers`；
关闭时未解决区域保留左侧内容并在计数中体现，开启时写入 `<<<<<<<` / `=======` / `>>>>>>>`。

---

## 9. 插件框架

### 9.1 接口

`IFilePlugin` 是纯虚接口，由 `Q_DECLARE_INTERFACE` 导出，IID 为
`org.diffscope.IFilePlugin/1.0`：

| 方法 | 说明 |
| --- | --- |
| `name` / `description` / `version` | 元信息 |
| `isEnabled` / `setEnabled` | 开关状态，由 `PluginManager` 持久化 |
| `supportsFile(path)` | 是否适用于该文件 |
| `prepareLines(lines, path, error)` | 就地转换行内容，**必须保持行数不变** |

行数不变是硬约束：视图依靠原始行号做差异定位与保存，插件只影响"参与比较的输入"。

### 9.2 管理器

`PluginManager` 为单例：

- `loadBuiltinPlugins` 注册内置插件；`loadFromDirectory` 用 `QPluginLoader` 扫描动态库，
  校验 `qobject_cast<IFilePlugin*>`，加载器以 `shared_ptr` 持有以保证生命周期。
- `applyPlugins` 依次对启用且 `supportsFile` 通过的插件调用 `prepareLines`；
  任一插件失败时保留其已处理的结果并继续，错误通过返回值/日志暴露。
- `pluginNames` / `pluginDescriptions` / `find` / `setEnabled` 供选项对话框使用。

### 9.3 内置插件

| 名称 | 默认 | 行为 |
| --- | --- | --- |
| `IgnoreComments` | 关 | 移除 C/C++、Java、JavaScript、C# 风格的 `//` 与 `/* */` 注释内容，保留行结构 |
| `TrimLine` | 关 | 去除每行首尾空白 |
| `IgnoreRegexp` | 关 | 删除匹配 `Plugins/IgnoreRegexp/pattern` 的片段，非法正则通过 `error` 报告 |
| `IgnoreColumns` | 关 | 按 `Plugins/IgnoreColumns/columns`（如 `1-10,20-30`）把指定列替换为空格 |

### 9.4 与比较流程的集成

`FileCompareView` 在调用 `DiffEngine` 前，对左右行分别执行
`PluginManager::applyPlugins(lines, path)`，得到 `diffInputLines`；差异块与行号仍基于
原始行集合，因此插件不会造成显示或保存错位。插件错误通过状态栏消息提示，不阻断比较。

---

## 10. 报表与打印

- `FolderCompareView::exportReport` 让用户选择路径与格式，交由 `ReportWriter`
  输出 Text / CSV / HTML / XML；报表包含两侧根目录、比较选项、逐项类型与统计。
- `MainWindow::printActive` 仅对 `FileCompareView` 生效：把左右文本与差异摘要写入
  `QTextDocument`，用 `QPrinter` 的高分辨率模式打印，自动分页。
- 两者都不修改源文件，属于只读导出。
