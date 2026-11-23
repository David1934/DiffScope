# 08 与 WinMerge 的功能差异（2.16.x 对照）

对照基准：WinMerge 2.16.60 官方手册（manual.winmerge.org）与源码
`Src/` 中的选项实现。本文只记录“有/无/部分实现”，不涉及存档比较
（Archive Support，按项目需求不实现）。

状态说明：
- 已有：DiffScope 当前已实现，且行为接近。
- 部分：有对应能力，但缺选项细项或算法差异。
- 缺失：尚无对应功能。

## 0. 本轮补齐状态（2026-11）

下文 P0 / P1 / P2 清单已全部落到代码，具体对应：

| 项目 | 实现位置 |
| --- | --- |
| 忽略数字/注释（C++/HTML/#/;）、忽略缺失行尾、忽略代码页 | `DiffEngine::Options` + `normalizeLine` / `stripComments` |
| diff 算法选择（Myers / Patience / Histogram / None） | `DiffEngine::Algorithm` + `anchorMatches` / `pairwiseBlocks` |
| 移动块检测 | `DiffEngine::markMovedBlocks`，`DiffBlock::moved/movedGroup`，`FileCompareView` 着色 |
| 文件夹 7 种比较方法、首差异即停、时间容差、重解析点、大小阈值、线程数、重命名检测 | `FolderCompareEngine` + `FolderExtraOptions` |
| 备份策略（.bak / 时间戳 / 全局目录 / 文件与文件夹分开） | `BackupManager`、`FileCompareView::backupBeforeSave`、`FolderCompareView` |
| 可配置颜色（12 项） | `Theme::color/defaultColor/colorEntries` + `Settings::color` |
| 行过滤器（`le:` 正则）、替换过滤器、书签、位置窗格、外部编辑器、自动重载、Esc 策略 | `FileCompareView`、`DiffPane`、`OverviewBar`、`MainWindow::keyPressEvent` |
| 表格分隔符/引号/表头/键列 | `TableCompareView` + `TableCompareOptions` |
| 二进制每行字节数/偏移进制/大端字 | `BinaryCompareView` + `Settings::binary*` |
| 图像 OCR | `ImageCompareView::extractText`（外部 tesseract） |
| 网页比较 | `MainWindow::compareWebpages`（下载 HTML 源后进入文本比较） |
| 回收站删除 | `FolderCompareView`（`QFile::moveToTrash`，受设置开关控制） |
| Windows 资源管理器右键菜单 | `ShellIntegration`（HKCU，无需管理员） |
| 工具栏图标 | `UiIcons` 裁切 WinMerge `ToolbarEnabled32.png`，主工具栏纯图标 |

仍未实现：Archive（按项目要求不实现）、mlang/WIC 等平台专有解码、
WinMerge 专有网页 diff 插件与自动补全。

## 1. 结论摘要

P0（影响日常使用，建议优先补）：
1. Compare 页缺“忽略数字、忽略注释、忽略缺失行尾、忽略代码页”与
   diff 算法选择（minimal/patience/histogram/none）、移动块检测。
2. 文件夹比较缺“首差异即停、时间容差、忽略重解析点、按大小阈值切换
   快速/二进制、线程数、重命名/移动检测”。
3. 备份策略只有“保存前 .bak”，缺独立目录、时间戳后缀、文件/文件夹
   分开配置。
4. 颜色细项不可配：目前只有亮/暗主题，缺删除/新增/修改/行内差异、
   语法、空白、边距、文件夹结果色的独立设置。

P1（提升效率）：
- 行过滤器（`le:` 显示过滤条）、替换过滤器、书签/同步点、位置窗格、
  外部编辑器、自动重载、Esc 关闭策略。
- 表格比较的自定义分隔符/引号字符；二进制比较的每行字节数、偏移进制、
  字节序；图像 OCR。

P2（平台集成，跨平台可延后）：
- Shell 集成、codepage 页（mlang）、网页比较、WIC 解码、回收站删除。

## 2. Options 逐页对照

### 2.1 General（常规）

| WinMerge 项 | DiffScope | 建议 |
|---|---|---|
| 首差异自动滚动 / 行内首差异 | 缺失 | 增加两个勾选项，`FileCompareView` 打开后滚动 |
| Esc 关闭窗口的 4 种策略 | 已有简化版（Esc 关闭标签） | 增加“仅当前窗格/仅比较窗口/全部”选择 |
| 打开对话框路径校验 | 部分（`exists` 判断） | 校验左侧/右侧目录与文件类型组合 |
| 单实例 3 种模式 | 部分（开关 + 强制新实例命令行） | 增加“总是新实例/复用/询问” |
| 关闭多个窗口时确认 | 部分（退出确认） | 对批量关闭标签复用确认逻辑 |
| 保留文件时间戳 | 缺失 | 保存时保留 `lastModified` |
| 启动/比较后显示选择框 | 缺失 | 低优先级 |
| 自动补全（禁用/文件系统/MRU） | 缺失 | 用 `QCompleter` + 最近列表 |
| 自动重载（禁用/激活时/立即） | 缺失 | `QFileSystemWatcher` + 提示 |
| 界面语言 | 已有（English/简体/繁體） | 本次新增 |

### 2.2 Compare（比较）

| WinMerge 项 | DiffScope | 建议 |
|---|---|---|
| 空白：比较 / 忽略变化 / 全部忽略 | 已有（忽略空白数量/全部空白/行首尾） | 补“空白有意义”显式档位 |
| 忽略空行 / 大小写 / 行尾符 | 已有 | — |
| 忽略数字 | 缺失 | `DiffEngine` 预处理替换数字为占位符 |
| 忽略缺失末尾 EOL | 缺失 | 比较前统一补/去末尾换行标记 |
| 忽略代码页差异 | 缺失 | 统一转 UTF-8 后再比较 |
| 忽略注释（C/C++/HTML 等） | 部分（插件 Ignore Comments） | 提升为内置选项并覆盖常见语言 |
| 移动块检测 | 缺失 | Myers 后处理：相同块跨位置匹配 |
| 相似行对齐（patience 等） | 缺失 | 增加算法枚举与 patience 实现 |
| diff 算法选择 | 缺失（固定 Myers） | 暴露算法与最大编辑距离 |
| 缩进启发 | 缺失 | 低优先级 |
| Compare>Folder：7 种方法 | 部分（4 种） | 补“仅时间/时间+大小/存在性/二进制” |
| 首差异即停 | 缺失 | `FolderCompareEngine` 增加提前返回 |
| 时间容差 <3 秒 | 缺失 | 比较时间时取整/容差 |
| 含唯一子目录内容、展开子目录 | 缺失 | 增加选项与递归策略 |
| 忽略重解析点/符号链接 | 缺失 | 目录遍历时判断符号链接 |
| 超 MB 自动转快速/二进制 | 缺失 | 按文件大小阈值切换算法 |
| 线程数 | 缺失（`QtConcurrent` 默认） | 暴露 `QThreadPool` 上限 |
| 附加比较条件（`allequal(Date)`） | 缺失 | 表达式解析成本高，P2 |
| 重命名/移动检测（Name/Size/MD5） | 缺失 | 文件夹结果后处理，P1 |
| Compare>Table：分隔符/引号/引号内换行 | 部分（引擎已支持自定义分隔符/引号/键列，UI 未暴露） | 在 Options 或视图工具栏增加配置 |
| Compare>Binary：每行字节/偏移进制/字节序/字符集 | 部分（固定 16 字节、十六进制） | 增加视图选项 |
| Compare>Image：文件夹内启用图像比较、OCR、WIC | 部分（图像视图已有） | OCR 依赖外部库，P2 |
| Compare>Webpage | 缺失 | 建议不做（依赖浏览器引擎） |

### 2.3 Editor（编辑器）

| WinMerge 项 | DiffScope | 建议 |
|---|---|---|
| 语法高亮开关 | 已有 | — |
| 保留原始 EOL / 混合 EOL | 部分（保存沿用检测到的 EOL） | 增加“保留/统一 CRLF/LF”选择 |
| Tab 宽度 1–64 | 已有 | 检查范围限制 |
| 插入 Tab 还是空格 | 已有 | — |
| 自动重扫（可延迟） | 缺失 | 配合自动重载 |
| 复制粒度（差异块/行内/行/字符） | 部分（整块/选区） | 增加粒度选项 |
| 字符级/词级行内高亮 | 已有 | — |
| 独立三路合并结果窗格 | 已有（合并结果文本） | 可改为独立可编辑窗格 |

### 2.4 Colors（颜色）

WinMerge 把颜色分为：差异（删除/新增/修改/行内）、语法、文本
（普通/空白/选中/边距）、标记、文件夹结果、明暗方案保存。

DiffScope：只有亮/暗两套主题色（`Theme`），无逐项配置、无方案保存。

建议：把 `Theme` 改为“方案 + 可覆盖的分项颜色”，至少暴露差异色、
文件夹结果色、空白字符色三类；方案保存为 JSON。

### 2.5 Backup Files（备份）

| WinMerge 项 | DiffScope | 建议 |
|---|---|---|
| 文件/文件夹比较分别启用 | 部分（统一开关） | 分开两个设置键 |
| 备份到原目录 / 全局目录 | 部分（仅原目录） | 增加全局备份目录 |
| 追加 `.bak` / 时间戳 | 部分（仅 `.bak`） | 增加时间戳格式选择 |

### 2.6 System / Project / Codepage / Shell Integration

- System：回收站删除、外部编辑器（`$file`/`$linenum`）、用户数据目录、
  过滤器目录、临时目录 —— 均缺失。外部编辑器与用户数据目录性价比高。
- Project：WinMerge 可把“过滤器/递归/插件/比较选项/隐藏项”写入项目并
  选择哪些项随项目加载。DiffScope 项目仅保存路径与视图类型，建议扩展
  为完整比较配置快照。
- Codepage：默认代码页、按扩展名检测、mlang 检测 —— 缺失。跨平台可用
  `QStringDecoder` + uchardet 替代 mlang，P2。
- Shell Integration：Windows 右键菜单与 Compare As —— 缺失，P2。
- Message Boxes：重置已抑制提示 —— 缺失，低成本，可随 P1 补。

## 3. 非 Options 功能对照（摘要）

已有：文本/文件夹/表格/图像/二进制比较、三路合并、补丁生成与应用、
文件过滤器（`f:`/`d:`/`!`）、插件（忽略注释/空白/正则/列）、报告
（Text/CSV/HTML/XML）、语法高亮（18 种语言）、单实例、拖放、命令行、
打印、主题、最近比较、项目文件（基础）。

缺失或明显简化：
- 行过滤器与“显示过滤条”（`le:` 语法）、替换过滤器；
- 书签、同步点、位置窗格；
- 文件夹“仅显示差异/仅一侧”交互筛选（当前只有状态列）；
- 外部编辑器、自动重载、文件时间戳保留；
- 表格自定义分隔符、二进制视图细项；
- 图像 OCR、网页比较；
- 存档比较（按需求不实现）；
- Shell 集成。

## 4. 建议路线图

第一阶段（体验补齐，改动集中）：
1. Compare：忽略数字/注释/缺失末尾 EOL、算法选择、移动块检测。
2. 文件夹：首差异即停、时间容差、按大小切换、线程数。
3. 备份：全局目录 + 时间戳 + 文件/文件夹分开。
4. 颜色：差异/文件夹结果/空白三类可配置。

第二阶段（效率）：
5. 行过滤器与显示过滤条、替换过滤器。
6. 书签/同步点、位置窗格、自动重载与外部编辑器。
7. 表格/二进制视图细项。

第三阶段（平台集成）：
8. Codepage 检测、回收站、Shell 集成、OCR、网页比较。

## 5. 说明

- WinMerge 的 Archive Support 与 Webpage 比较依赖 Windows 专有组件，
  跨平台实现成本高，建议保持“不实现/后置”。
- 本对照依据官方手册页面名称与源码选项页整理；个别选项（Colors>System、
  Editor>Syntax）手册未明确列出，标为“未能验证”。
- 补齐上述 P0 项预计会改动 `DiffEngine`、`FolderCompareEngine`、
  `OptionsDialog`、`Settings` 与文件夹/文本视图，建议分批提交并逐项
  补充单元测试。
