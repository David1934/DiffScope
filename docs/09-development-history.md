# DiffScope 开发历史

> 从 QWinMerge 到 DiffScope：一次完整的 Qt 6 比较/合并工具开发历程。

| 项目 | 内容 |
| --- | --- |
| 项目名称 | DiffScope（原 QWinMerge） |
| 技术栈 | C++17、Qt 6.2+、CMake / qmake |
| 支持平台 | Windows、Linux、macOS |
| 许可证 | GPL-2.0-or-later |
| 记录区间 | 2026-11-21 至 2027-01-01 |
| 开发阶段 | 64 个请求/阶段 |
| 截图素材 | 33 张现场/参考截图（已归档到 `docs/assets/development-history/`） |

## 阅读说明

- 每个二级标题对应一次用户请求，按时间顺序排列；包含时间、请求原文/要点、截图、助手处理与结果。
- 2026-11-21 上午的项目立项请求发生在更早的会话上下文中，原始提示词未被会话记忆完整保留；该段以“要点还原”标注，其余可检索请求均按原话记录。
- 当时开发环境没有 Qt 6 工具链，所有阶段均以静态检查为主，文档中不会把“未编译”写成“编译通过”。
- 截图为开发过程中的原始现场图，已按时间命名归档；点击图片可查看原图。
- 第 44~58 阶段记录了 2026-12-25 至 2026-12-27 的后续开发会话，请求原文与助手回复按对话顺序整理；请求附带的截图已同步归档。
- 第 59 阶段记录了 2026-12-28 新增的 PDF 文档（.pdf）文本内容比较支持。
- 第 60 阶段记录了 2027-01-01 对文本比较视图的改进：比较完成时的结果提示/首差异定位，以及手动编辑后保持当前比较位置。
- 第 61 阶段记录了 2027-01-01 修复从文件比较视图返回文件夹比较视图时高亮行位置不一致的问题。
- 第 62 阶段记录了 2027-01-01 对文件夹比较视图高亮行恢复的加固：修复多级子目录（src/ui 等）中的行返回后高亮偏移的问题。
- 第 63 阶段记录了 2027-01-01 对文本比较视图右侧差异分布条的改造：改为粗细随差异大小变化的只读彩色横线，当前差异用不同颜色标识。
- 第 64 阶段记录了 2027-01-01 在文本比较视图最右侧竖条中新增黄色视口位置条：高度按当前可见行数占文件总行数的比例计算，随滚动与窗口大小实时更新。

## 目录

- [1. 项目立项：用 Qt 6 重写 WinMerge](#s1)
- [2. Qt 版本、模块与许可证咨询](#s2)
- [3. GCC 编译错误：嵌套 Options 默认成员初始化](#s3)
- [4. SyntaxManager 的 Qt 6.12 错误与 narrowing 警告](#s4)
- [5. TextDocument 的 QString::utf16() 兼容问题](#s5)
- [6. MainWindow 的 QPushButton 类型不完整](#s6)
- [7. SyntaxHighlighter 的 lambda 捕获错误](#s7)
- [8. 多语言支持完成与 WinMerge Options 差距报告](#s8)
- [9. 补齐 P0/P1/P2 并将工具栏图标化](#s9)
- [10. setFileTime 编译错误与 lrelease 路径警告](#s10)
- [11. FileCompareView 的 setFileTime 与 Gb18030 分支](#s11)
- [12. 新增 Compare Folders 选择对话框](#s12)
- [13. FolderCompareDialog 链接错误](#s13)
- [14. 编码选择、完整路径、显示相同文件与目录展开](#s14)
- [15. 隐藏相同文件时目录层级丢失](#s15)
- [16. Compare Folders 对话框记忆上次选择](#s16)
- [17. Refresh 与 Stop 合并为复合按钮](#s17)
- [18. 翻译文件非法 obsolete 元素导致 lrelease 失败](#s18)
- [19. 文件比较对齐重构：显示行与 filler](#s19)
- [20. 文件比较仍不正确：共享行 ID 与滚动漂移](#s20)
- [21. Myers、Patience、Histogram 三种 diff 算法异同](#s21)
- [22. 当前差异高亮与 Next/Previous 不绕回](#s22)
- [23. 首行误显示差异与跳转后首行底色异常](#s23)
- [24. 同屏导航不滚动，跨屏保留 5 行上下文](#s24)
- [25. 文件夹比较新增同步方向列与右键菜单](#s25)
- [26. 单侧文件的菜单可用性调整](#s26)
- [27. 左右方向箭头使用不同颜色](#s27)
- [28. 项目命名建议](#s28)
- [29. Deck 后缀的替代方案](#s29)
- [30. 项目正式更名为 DiffScope](#s30)
- [31. 整理完整开发历史文档](#s31)
- [32. 四项体验改进：增量显示、匹配范围、箭头修复与任务栏图标](#s32)
- [33. 匹配方案调整为 Both/Only Left/Only Right/All（缺省 Both）](#s33)
- [34. EOL 忽略失效排查：BOM 检测的 NUL 截断 bug](#s34)
- [35. 同步拷贝后不再自动刷新，方向列改为等号](#s35)
- [36. 工具条状态文字显示不全：可省略标签与进度条可见性](#s36)
- [37. File 菜单与工具栏新增 Compare Text（临时文本比较）](#s37)
- [38. 行内字符级差异高亮：多行块、颜色加强与覆盖顺序修复](#s38)
- [39. 文件夹选择改为带历史的下拉框](#s39)
- [40. Compare Files 改为与 Compare Folders 同风格的选择对话框](#s40)
- [41. Samba 映射盘拷贝失败：覆盖写入替代删除重建](#s41)
- [42. 关闭子视图后回到打开前的视图](#s42)
- [43. About 对话框重新设计，并统一产物名称为 DiffScope](#s43)
- [44. 新增 WinMerge 风格的 Copy to Left/Right and Advance](#s44)
- [45. 约束：仅修改代码，不执行构建](#s45)
- [46. 文件比较视图支持手动编辑并在退出时提示保存](#s46)
- [47. 修复文件夹比较双击打开文件后左侧为空](#s47)
- [48. 文件拖放比较](#s48)
- [49. 拖入单个文件按落点覆盖左/右输入框](#s49)
- [50. 文件夹拖放比较](#s50)
- [51. Word/Excel（OOXML）文字提取比较](#s51)
- [52. 旧版二进制 .doc/.xls 文字提取比较](#s52)
- [53. 增加 .ppt/.pptx 文档比较支持](#s53)
- [54. 修复 OfficeTextExtractor 的 -Warray-bounds 编译告警](#s54)
- [55. 文件比较视图路径栏与双击图标重开 Compare Files](#s55)
- [56. 版本号升级到 v1.1.0](#s56)
- [57. 版本号改由构建系统自动注入](#s57)
- [58. 将本轮对话请求与回复归档到开发历史文档](#s58)
- [59. PDF 文档文本内容比较支持](#s59)
- [60. 文本比较视图结果提示与编辑后保持位置](#s60)
- [61. 文件夹比较视图返回时保持当前高亮行](#s61)
- [62. 文件夹比较视图多级目录高亮行恢复加固](#s62)
- [63. 文本比较视图右侧差异分布条改造为只读彩色横线](#s63)
- [64. 文本比较视图右侧分布条添加黄色视口位置条](#s64)

---

<a id="s1"></a>

## 1. 项目立项：用 Qt 6 重写 WinMerge

**时间**：2026-11-21 上午

### 用户请求

*要点还原（原始立项文本未保存在会话记忆中）*

> 用 Qt 6 从零实现一个类似 WinMerge 的跨平台比较与合并工具。
>
> 需要覆盖文本比较与合并、文件夹比较、二进制比较、表格比较、图片比较、三方比较、补丁生成与应用、插件机制、设置持久化、多语言与文档。
>
> 交付完整源码、CMake 与 qmake 两套构建配置，以及 Windows/Linux/macOS 构建说明。

### 助手处理

- 建立 `src/core` 与 `src/ui` 分层架构，完成 61 个源文件、资源与文档。
- 核心层实现 DiffEngine、MergeEngine、FolderCompareEngine、PatchEngine、TableCompareEngine、SyntaxManager、TextDocument、PluginManager、BackupManager、Settings 等模块。
- 界面层实现 MainWindow、FileCompareView、FolderCompareView、BinaryCompareView、TableCompareView、ImageCompareView、DiffPane、OptionsDialog 等窗口与控件。
- 同时提供 CMakeLists.txt 与 qwinmerge.pro，Debug/Release 分目录输出，并编写三平台构建文档。
- 进行多轮静态自检，修复目录树 isDirectory 调用、单文件保存路径、功能入口缺失、大小写设置持久化等问题。

> **结果**：61 个文件全部交付，工程结构、构建配置与文档齐备；本机缺少 Qt 6 工具链，未执行实际编译。

---

<a id="s2"></a>

## 2. Qt 版本、模块与许可证咨询

**时间**：2026-11-21 11:46

### 用户请求

*请求要点（会话记忆整理）*

> 当前项目是否必须使用 Qt 6.2+？是不是不支持 Qt 5？
>
> 项目用到了哪些 Qt 模块？项目自身的 GPL-2.0-or-later 与 Qt 许可如何兼容？

### 助手处理

- 确认 CMakeLists.txt 硬编码 Qt 6.2，Qt 5 会在配置阶段直接失败。
- 全项目仅发现一处 Qt 6 专属写法：DiffPane.cpp 中把 `QVector<QTextEdit::ExtraSelection>` 直接赋给 `QList`；其余代码接近 Qt 5.15 可移植状态。
- 所用模块全部来自 qtbase：Core、Gui、Widgets、PrintSupport、Network、Concurrent，仅可选依赖 QtSvg 显示应用图标，未使用 GPL 专属模块。
- 项目为 GPL-2.0-or-later；动态链接 LGPLv3 的 Qt 即可满足合规要求，与 Qt 6 的 GPLv3 兼容。

> **结果**：明确了最低 Qt 版本、模块清单与许可边界；如需 Qt 5.15 双兼容，可再做少量适配。

---

<a id="s3"></a>

## 3. GCC 编译错误：嵌套 Options 默认成员初始化

**时间**：2026-11-21 17:56

### 用户请求

*原始请求（含截图）*

> 修复截图中的 GCC 编译错误：MergeEngine.h 中嵌套 Options 的默认成员初始化器在类定义结束前被实例化。

### 截图

<p align="center">
  <img src="assets/development-history/20261121-175449.png" alt="Qt Creator Issues 面板：MergeEngine.h 中嵌套 Options 默认成员初始化触发 GCC 错误" width="900" style="max-width:100%;height:auto;">
</p>
<p align="center"><em>图 1：Qt Creator Issues 面板：MergeEngine.h 中嵌套 Options 默认成员初始化触发 GCC 错误</em></p>

### 助手处理

- 根因：GCC 不允许在类定义尚未闭合时实例化嵌套类型的默认成员初始化器 `= Options()`。
- 为 MergeEngine 增加 `defaultOptions()`，为 PatchEngine 增加 `defaultOptions()` 与 `defaultApplyOptions()`，用函数内静态对象返回默认选项引用。
- 全量扫描 src 目录，确认其余 Options 均为命名空间级完整类型，不受该限制影响。

> **结果**：声明与实现配对完成，清理旧构建产物后即可重新编译。

---

<a id="s4"></a>

## 4. SyntaxManager 的 Qt 6.12 错误与 narrowing 警告

**时间**：2026-11-21 18:04

### 用户请求

*原始请求（含截图）*

> 修复截图中的 Qt 6.12 编译错误和 narrowing 警告（SyntaxManager.cpp）。

### 截图

<p align="center">
  <img src="assets/development-history/20261121-180339.png" alt="Issues 面板：QSet&lt;QString&gt;::contains 传入了 CaseSensitivity 参数，并伴随 qsizetype→int 的 narrowing 警告" width="900" style="max-width:100%;height:auto;">
</p>
<p align="center"><em>图 2：Issues 面板：QSet&lt;QString&gt;::contains 传入了 CaseSensitivity 参数，并伴随 qsizetype→int 的 narrowing 警告</em></p>

### 助手处理

- 第 547 行 `QSet<QString>::contains()` 不接受大小写敏感参数，移除多余的 `cs` 实参及未使用的局部变量。
- 语言类型集合在构造时已通过 `toSet(..., true)` 统一转为小写，查询时也做了小写化，无需再传大小写参数。
- 第 402、415、465 行的 span 长度计算对 `qsizetype` 结果显式 `static_cast<int>()`。
- 全项目检索确认不存在其他 `QSet::contains` 带 CaseSensitivity 的写法。

> **结果**：编译错误与 3 处 narrowing 警告全部清除。

---

<a id="s5"></a>

## 5. TextDocument 的 QString::utf16() 兼容问题

**时间**：2026-11-21 18:21

### 用户请求

*原始请求（含截图）*

> 修复 TextDocument.cpp 第 107 行的编译错误：`const ushort*` 无法转换为 `const QChar*`。

### 截图

<p align="center">
  <img src="assets/development-history/20261121-182105.png" alt="Issues 面板：TextDocument.cpp:107 的 ushort* 到 QChar* 转换错误" width="900" style="max-width:100%;height:auto;">
</p>
<p align="center"><em>图 3：Issues 面板：TextDocument.cpp:107 的 ushort* 到 QChar* 转换错误</em></p>

### 助手处理

- Qt 6 中 `QString::utf16()` 返回底层 UTF-16 指针，不能隐式转换为 `QChar*`。
- 将指针声明改为 `const auto*`，字符读取改为 `static_cast<ushort>(src[i])`。
- 全项目扫描 utf16()、QTextCodec、QRegExp、QDesktopWidget 等常见 Qt 5→6 不兼容点，未发现其他问题。

> **结果**：TextDocument.cpp 编译错误修复，项目可继续构建。

---

<a id="s6"></a>

## 6. MainWindow 的 QPushButton 类型不完整

**时间**：2026-11-21 18:24

### 用户请求

*原始请求（含截图）*

> 修复 MainWindow.cpp 第 739–740 行 `QPushButton*` 无法转换为 `QAbstractButton*` 的编译错误。

### 截图

<p align="center">
  <img src="assets/development-history/20261121-182435.png" alt="Issues 面板：MainWindow.cpp:739/740 的 QPushButton* 到 QAbstractButton* 转换错误" width="900" style="max-width:100%;height:auto;">
</p>
<p align="center"><em>图 4：Issues 面板：MainWindow.cpp:739/740 的 QPushButton* 到 QAbstractButton* 转换错误</em></p>

### 助手处理

- 根因：只包含了 `<QAbstractButton>`，`QPushButton` 仍是不完整类型，无法完成向上转换。
- 在 MainWindow.cpp 中补充 `#include <QPushButton>`。
- 遍历 src 目录，确认没有其他 addButton/QAbstractButton 相关的同类隐患。

> **结果**：MainWindow 编译错误修复。

---

<a id="s7"></a>

## 7. SyntaxHighlighter 的 lambda 捕获错误

**时间**：2026-11-21 18:28

### 用户请求

*原始请求（含截图）*

> 修复 SyntaxHighlighter.cpp 第 25 行 `'document' is not captured` 编译错误。

### 截图

<p align="center">
  <img src="assets/development-history/20261121-182742.png" alt="Issues 面板：SyntaxHighlighter.cpp:25 的 document 未被捕获错误" width="900" style="max-width:100%;height:auto;">
</p>
<p align="center"><em>图 5：Issues 面板：SyntaxHighlighter.cpp:25 的 document 未被捕获错误</em></p>

### 助手处理

- 根因：构造函数参数名为 `document`，在 lambda 内无限定的名称查找优先命中该参数，导致编译器认为它未被捕获。
- 将 lambda 内的调用改为显式 `this->document()`。
- 检查其他 `document()->` 调用点，均位于普通成员函数或通过成员指针访问，不存在同类问题。

> **结果**：SyntaxHighlighter 编译错误修复。

---

<a id="s8"></a>

## 8. 多语言支持完成与 WinMerge Options 差距报告

**时间**：2026-11-21 19:02

### 用户请求

*用户原话*

> 继续

### 助手处理

- 按 Qt 规范实现多语言：新增 LanguageManager，默认 English、简体中文、繁体中文三种语言。
- 翻译文件从资源或可执行文件同级 translations 目录加载，同时自动加载 Qt 自带翻译；语言选择持久化。
- Options 对话框增加语言下拉框，全部用户可见字符串接入 tr()；CMake/qmake 自动调用 lrelease 并嵌入 .qm。
- 对照 WinMerge 2.16.60 逐项梳理 Options 功能，输出功能对等性报告并划分 P0/P1/P2。
- 报告指出 P0 缺口集中在比较规则、文件夹比较、备份策略、颜色自定义四大模块。

> **结果**：三语言支持可用；功能差距报告完成，等待确认后进入第一阶段补齐。

---

<a id="s9"></a>

## 9. 补齐 P0/P1/P2 并将工具栏图标化

**时间**：2026-11-21 19:38

### 用户请求

*用户原话*

> 1. P0,P1,P2全部补齐, 2. toolbar区域用图标, 不要用文字, 建议直接用WinMerge里的图标资源.

### 助手处理

- 补齐比较规则：忽略空白、大小写、换行符差异、编码差异等选项，并接入比较引擎。
- 补齐文件夹比较过滤、排除目录、备份策略、颜色分项配置等 P0/P1/P2 项。
- 工具栏全部改为图标，使用 WinMerge 工具栏精灵图 `toolbar32.png`，通过 UiIcons 索引取用，移除文字标签。
- 新增 BackupManager、ShellIntegration、OverviewBar、UiIcons 四个模块，并同步 CMake/qmake。
- 静态整理：移除重复的 Esc 复选框、未使用的 `m_backupFiles`，清理失效翻译条目；两份 .ts 各保留 492 条有效消息并通过 XML 校验。

> **结果**：Options 面板与 WinMerge 2.16.60 基本对齐，工具栏完成图标化，构建配置一致。

---

<a id="s10"></a>

## 10. setFileTime 编译错误与 lrelease 路径警告

**时间**：2026-11-21 20:31

### 用户请求

*原始请求（含截图）*

> 修复截图中的编译错误，以及 lrelease 找不到 translations/qwinmerge_zh_CN.ts 的构建警告。

### 截图

<p align="center">
  <img src="assets/development-history/20261121-203100.png" alt="Issues 面板：lrelease 找不到翻译源文件，同时 BackupManager.cpp 的 setFileTime 调用缺少参数" width="900" style="max-width:100%;height:auto;">
</p>
<p align="center"><em>图 6：Issues 面板：lrelease 找不到翻译源文件，同时 BackupManager.cpp 的 setFileTime 调用缺少参数</em></p>

### 助手处理

- Qt 6.12 的 `QFile::setFileTime` 只接受双参数形式；BackupManager.cpp 第 99 行补上 `QFileDevice::FileModificationTime`。
- lrelease 在构建目录执行，相对路径无法定位翻译源文件；qmake 改用 `$$PWD`，CMake 改用 `${CMAKE_CURRENT_SOURCE_DIR}` 绝对路径。
- 提示在 Qt Creator 中重新执行 qmake 后构建。

> **结果**：翻译警告消失，BackupManager 编译错误修复。

---

<a id="s11"></a>

## 11. FileCompareView 的 setFileTime 与 Gb18030 分支

**时间**：2026-11-21 20:35

### 用户请求

*原始请求（含截图）*

> 修复截图中的两处 `QFile::setFileTime` 错误，以及 TextDocument 中 Gb18030 未处理的 switch 警告。

### 截图

<p align="center">
  <img src="assets/development-history/20261121-203507.png" alt="Issues 面板：TextDocument.cpp 的 Gb18030 未处理警告，以及 FileCompareView.cpp 两处 setFileTime 错误" width="900" style="max-width:100%;height:auto;">
</p>
<p align="center"><em>图 7：Issues 面板：TextDocument.cpp 的 Gb18030 未处理警告，以及 FileCompareView.cpp 两处 setFileTime 错误</em></p>

### 助手处理

- FileCompareView.cpp 第 610、637 行的 setFileTime 调用补上第二个参数 `QFileDevice::FileModificationTime`。
- TextDocument.cpp 的编码 switch 增加 `Gb18030` 分支；该编码不需要剥离 BOM。
- 全仓库复查，确认已无单参数 setFileTime 调用。

> **结果**：两类 Qt 6.12 兼容问题修复，可重新构建。

---

<a id="s12"></a>

## 12. 新增 Compare Folders 选择对话框

**时间**：2026-11-21 20:56

### 用户请求

*用户原话*

> 当compare folders时, 显示如提示的对话框, 以便选择两个文件夹, 同时提供是否包含子目录的选项, 再提供排除某个名字相关目录的选项 ,比如排除.git目录, 排除选项由用户输入(可参考Synchronize It软件的对话框),

### 截图

<p align="center">
  <img src="assets/development-history/20261121-204937.png" alt="参考：WinMerge 主窗口，已填入第一个文件/文件夹路径" width="900" style="max-width:100%;height:auto;">
</p>
<p align="center"><em>图 8：参考：WinMerge 主窗口，已填入第一个文件/文件夹路径</em></p>

<p align="center">
  <img src="assets/development-history/20261121-205029.png" alt="参考：WinMerge 的 Options 下拉菜单，列出空白、空行、大小写等忽略选项" width="900" style="max-width:100%;height:auto;">
</p>
<p align="center"><em>图 9：参考：WinMerge 的 Options 下拉菜单，列出空白、空行、大小写等忽略选项</em></p>

<p align="center">
  <img src="assets/development-history/20261121-205130.png" alt="参考：WinMerge 文件夹选择对话框，勾选 Include subfolders，.git 目录被标记排除" width="440" style="max-width:100%;height:auto;">
</p>
<p align="center"><em>图 10：参考：WinMerge 文件夹选择对话框，勾选 Include subfolders，.git 目录被标记排除</em></p>

### 助手处理

- 新增 FolderCompareDialog：左右文件夹输入框与 Browse 按钮、Include subdirectories 复选框、可添加/移除的排除目录列表、Compare/Cancel 按钮。
- MainWindow::pickAndCompareFolders 改为先弹出该对话框，再把配置传入比较流程。
- Settings 新增 `ExcludedDirectories` 持久化项；FolderCompareView 将排除列表传入 FolderCompareOptions。
- 排除规则按目录名不区分大小写匹配，可在任意目录层级生效。
- 同步更新 CMake、qmake、翻译文件、README 与相关文档。

> **结果**：文件夹比较对话框完整可用；需在 Qt Creator 中重新执行 qmake 后构建。

---

<a id="s13"></a>

## 13. FolderCompareDialog 链接错误

**时间**：2026-11-21 21:04

### 用户请求

*原始请求（含截图）*

> 构建出现 `undefined reference to qwm::FolderCompareDialog::FolderCompareDialog(QWidget*)` 等链接错误，如何解决？

### 截图

<p align="center">
  <img src="assets/development-history/20261121-210330.png" alt="Issues 面板：FolderCompareDialog 构造函数与 vtable 的 undefined reference，链接失败" width="900" style="max-width:100%;height:auto;">
</p>
<p align="center"><em>图 11：Issues 面板：FolderCompareDialog 构造函数与 vtable 的 undefined reference，链接失败</em></p>

### 助手处理

- 根因不是代码逻辑，而是旧 Makefile 未包含新增的 FolderCompareDialog.cpp。
- 确认 .pro 的 SOURCES/HEADERS 与 CMakeLists.txt 均已包含该文件。
- 给出修复步骤：Qt Creator 执行 qmake → 清理项目 → 重新构建；仍失败则删除构建目录后重新打开工程。

> **结果**：链接错误定位为构建缓存问题，按步骤操作即可恢复。

---

<a id="s14"></a>

## 14. 编码选择、完整路径、显示相同文件与目录展开

**时间**：2026-11-21 21:27

### 用户请求

*用户原话*

> 如第1张截图, 打开文件比较显示时, 显示乱码, 应该是文件编码不对, 请在options菜单中增加文件编码的选择. 如第2张图显示, a,顶部的正在比较的两个文件夹, 尽量显示完整的文件路径, 不够显示的时, 前面用部分用...显示; b. 在view菜单中增加是否显示相同的文件的选项, 缺省不显示. c. 对于目录及子目录, 请全部展开显示

### 截图

<p align="center">
  <img src="assets/development-history/20261121-211540.png" alt="文件比较窗口出现乱码，左右两侧文件名与内容均异常" width="900" style="max-width:100%;height:auto;">
</p>
<p align="center"><em>图 12：文件比较窗口出现乱码，左右两侧文件名与内容均异常</em></p>

<p align="center">
  <img src="assets/development-history/20261121-211620.png" alt="文件夹比较树视图，顶部路径与列布局被红框标注" width="900" style="max-width:100%;height:auto;">
</p>
<p align="center"><em>图 13：文件夹比较树视图，顶部路径与列布局被红框标注</em></p>

### 助手处理

- Options → Editor 新增文件编码选择，支持自动探测、UTF-8、GB18030 等，并持久化为 `File/Encoding`。
- TextDocument::load 与 FileCompareView 优先使用用户选定编码解码。
- MDI 标签显示完整左右路径，空间不足时从左侧省略为 `...`。
- View 菜单新增 Show Same Files，默认关闭，持久化 `Folder/ShowSameFiles`，并同步到所有已打开的文件夹比较窗口。
- 目录树构建完成后调用 `expandAll()`，默认展开全部层级。

> **结果**：乱码、路径显示、相同文件过滤与目录展开四项需求全部实现；翻译与文档同步。

---

<a id="s15"></a>

## 15. 隐藏相同文件时目录层级丢失

**时间**：2026-11-21 21:51

### 用户请求

*用户原话*

> 如截图一, 当显示相同文件时, 比较的文件夹显示是正常的, 但是当不显示相同文件时, 文件夹及层级显示不正常, 如截图二所示, 请修复.

### 截图

<p align="center">
  <img src="assets/development-history/20261121-214829.png" alt="显示相同文件时的文件夹比较树，目录与文件层级完整" width="900" style="max-width:100%;height:auto;">
</p>
<p align="center"><em>图 14：显示相同文件时的文件夹比较树，目录与文件层级完整</em></p>

<p align="center">
  <img src="assets/development-history/20261121-214856.png" alt="Show: Differences 过滤后仅剩两行文件，目录层级丢失" width="900" style="max-width:100%;height:auto;">
</p>
<p align="center"><em>图 15：Show: Differences 过滤后仅剩两行文件，目录层级丢失</em></p>

### 助手处理

- 定位到 `FolderCompareView::applyResultFilter`：目录节点直接按自身 DiffType（通常为 Same）判断，导致整棵目录被隐藏。
- 改为区分节点类型：文件节点必须自身匹配过滤条件；目录节点自身匹配或任意后代匹配即保留。
- 保留原有展开状态，过滤切换后层级恢复正常。

> **结果**：仅显示差异时目录层级完整，文件显隐符合预期。

---

<a id="s16"></a>

## 16. Compare Folders 对话框记忆上次选择

**时间**：2026-11-21 22:06

### 用户请求

*用户原话*

> 如截图所示, 当选择过比较文件夹之后, 再次打开比较文件夹对话框, 应自动包含最后一次的文件夹及选项

### 截图

<p align="center">
  <img src="assets/development-history/20261121-220428.png" alt="Compare Folders 对话框，左右文件夹输入框被红框圈出，排除目录列表含 .git" width="900" style="max-width:100%;height:auto;">
</p>
<p align="center"><em>图 16：Compare Folders 对话框，左右文件夹输入框被红框圈出，排除目录列表含 .git</em></p>

### 助手处理

- 所有发起文件夹比较的入口在 MainWindow 中统一写入 `Folder/LastLeft`、`Folder/LastRight`。
- FolderCompareDialog::loadFromSettings 在打开时回填左右路径、Include subdirectories 状态与排除目录列表。

> **结果**：再次打开对话框会自动带出上一次的文件夹与选项。

---

<a id="s17"></a>

## 17. Refresh 与 Stop 合并为复合按钮

**时间**：2026-11-22 06:34

### 用户请求

*用户原话*

> 如图, 请将截图中框起来的refresh和stop按钮合为一个, 当比较已完成时, 显示"refresh"图标, 点击它将开始重新扫描比较, 当开始和正在扫描比较时, 显示一个正在进行且可停止图标(中间实心小正方形表示可stop, 外围是顺时针旋转的环表示正在扫描比较的状态.

### 截图

<p align="center">
  <img src="assets/development-history/20261122-062809.png" alt="文件夹比较工具栏左侧两个按钮被红框圈出，即待合并的 Refresh 与 Stop" width="793" style="max-width:100%;height:auto;">
</p>
<p align="center"><em>图 17：文件夹比较工具栏左侧两个按钮被红框圈出，即待合并的 Refresh 与 Stop</em></p>

### 助手处理

- 将两个按钮合并为一个复合按钮：空闲显示 Refresh 图标，点击重新扫描。
- 扫描中显示顺时针旋转圆环 + 中央实心方块，80 ms 定时器驱动旋转；点击调用已有 `abort()` 中断比较。
- onFinished 回调自动恢复 Refresh 图标；tooltip/statusTip 在 Refresh 与 Stop comparison 之间切换。
- 移除独立 Stop 按钮及其信号连接，其余复制、删除按钮位置不变；翻译与文档同步。

> **结果**：单按钮完成刷新/停止两种状态，带旋转动画与动态提示。

---

<a id="s18"></a>

## 18. 翻译文件非法 obsolete 元素导致 lrelease 失败

**时间**：2026-11-22 06:41

### 用户请求

*原始请求（含截图）*

> 修复截图中的 lrelease 报错：翻译文件包含非法元素，导致 qm 文件生成失败。

### 截图

<p align="center">
  <img src="assets/development-history/20261122-064108.png" alt="Issues 面板：release/qwinmerge_zh_CN.qm 构建失败（Makefile.Release:244）" width="394" style="max-width:100%;height:auto;">
</p>
<p align="center"><em>图 18：Issues 面板：release/qwinmerge_zh_CN.qm 构建失败（Makefile.Release:244）</em></p>

### 助手处理

- 根因：.ts 中错误地使用了 `<type>obsolete</type>` 子元素；Qt 要求写成 `<message type="obsolete">` 属性。
- 删除 zh_CN 与 zh_TW 中已失效的 Stop 翻译条目。
- 重新校验 XML；两份文件各包含 514 条消息，无残留非法标签。

> **结果**：lrelease 可正常生成翻译资源。

---

<a id="s19"></a>

## 19. 文件比较对齐重构：显示行与 filler

**时间**：2026-11-22 07:21

### 用户请求

*用户原话*

> 现在开始检查文件内部比较显示, 如截图1所示, 当前的实现没有将真正有差异的地方显示出来, 而将本来没差异的地方显示出来了. 作为对比, 截图2是WinMerge本身对同一对文件进行比较的显示(这才是对的), 请仔细阅读WinMerge的文件内容比较的部分功能实现, 将这些功能平移过来.

### 截图

<p align="center">
  <img src="assets/development-history/20261122-070917.png" alt="QWinMerge 并排比较 FrameProcessThread.cpp，红框标出左侧条件编译块，绿框标出右侧上限校验块" width="900" style="max-width:100%;height:auto;">
</p>
<p align="center"><em>图 19：QWinMerge 并排比较 FrameProcessThread.cpp，红框标出左侧条件编译块，绿框标出右侧上限校验块</em></p>

<p align="center">
  <img src="assets/development-history/20261122-070942.png" alt="同一文件的比较视图，右侧新增块以黄橙底色高亮，左侧对应位置为灰色空白" width="900" style="max-width:100%;height:auto;">
</p>
<p align="center"><em>图 20：同一文件的比较视图，右侧新增块以黄橙底色高亮，左侧对应位置为灰色空白</em></p>

### 助手处理

- 引入“显示行”模型：每个差异块占用 `max(左侧行数, 右侧行数)` 个显示行，较短一侧自动补 filler 空白行。
- DiffPane 新增 `setDisplayLines` 与 `realLineNumber`，filler 行不显示行号。
- FileCompareView 新增 `rebuildDisplayModel`，把高亮、导航、复制、过滤、书签、外部编辑器、概览条等全部迁移到显示坐标。
- Theme 新增 `diffFiller` 配色；补充翻译并更新文档。

> **结果**：两侧内容按差异块对齐，相同行保持同一视觉行，差异高亮落在真实差异行；本机未编译。

---

<a id="s20"></a>

## 20. 文件比较仍不正确：共享行 ID 与滚动漂移

**时间**：2026-11-22 07:42

### 用户请求

*用户原话*

> 文件比较显示还是不对哦, 可以直接将WinMerge这个功能完整移植过来吗?

### 截图

<p align="center">
  <img src="assets/development-history/20261122-072919.png" alt="QWinMerge 比较视图：左侧顶部出现大片灰色缺失区，多处差异行底色异常" width="900" style="max-width:100%;height:auto;">
</p>
<p align="center"><em>图 21：QWinMerge 比较视图：左侧顶部出现大片灰色缺失区，多处差异行底色异常</em></p>

<p align="center">
  <img src="assets/development-history/20261122-075126.png" alt="真实 WinMerge 对同一文件的比较效果，作为正确对齐的参照" width="900" style="max-width:100%;height:auto;">
</p>
<p align="center"><em>图 22：真实 WinMerge 对同一文件的比较效果，作为正确对齐的参照</em></p>

### 助手处理

- 修复 DiffEngine：左右两侧原各自维护“行文本→ID”映射，导致不同行被分配相同 ID、差异被吞；改为 `canonicalIds` 左右共用同一张映射表。
- 修复 DiffPane::scrollToLine：不再叠加 `contentOffset()`，改用 `blockBoundingGeometry(block).top()` 并对范围夹紧。
- 滚动同步改为直接同步两侧滚动条 value，消除累积漂移。
- 用截图中的真实文件验证，匹配行与差异块结果与 Python difflib 的 LCS 结果一致。
- 更新 02-diff-engine.md 与 03-file-compare.md。

> **结果**：差异判定与滚动同步修复，核心行为与 WinMerge 对齐；需重新构建验证。

---

<a id="s21"></a>

## 21. Myers、Patience、Histogram 三种 diff 算法异同

**时间**：2026-11-22 07:45

### 用户请求

*用户原话*

> Myers/Patience/Histogram算法的异同?

### 助手处理

- 三者都是行级 diff，最终输出单调递增的匹配点序列，后续可复用同一套差异块与显示逻辑；所有行唯一时结果基本一致。
- Myers：编辑图贪心走对角线，严格保证最短编辑脚本，复杂度 O(ND)，是 GNU diff 与 Git 的默认算法；重复行多时容易产生错位对齐。
- Patience：递归选取两侧都唯一的行作为锚点，不保证最短编辑距离，但可读性更好；无唯一行时会退化，需要回退 Myers。
- Histogram：类似 Patience，但选取出现频次最低的公共行，不要求唯一，重复行场景更稳定，被 `git diff --histogram` 与 JGit 使用。
- 项目中 Myers 对应 `DiffEngine::myers()`（带编辑距离与时间预算保护），Patience/Histogram 共用 `DiffEngine::anchorMatches()`，无锚点区间回退 Myers。

> **结果**：给出了三种算法的对比、项目内对应实现与选型建议。

---

<a id="s22"></a>

## 22. 当前差异高亮与 Next/Previous 不绕回

**时间**：2026-11-22 08:00

### 用户请求

*用户原话*

> 1. 如截图所示, WinMerge的当前差异行的背景色是不同的, 作为highlight当前位置的作用, 请参考实现. 2. 当点击Previous Difference按钮回到第1个差异点, 点击Next Difference按钮到达最后一个差异点时, 应该不要绕回, 可无动作, 或者弹出对话框进行提示.

### 助手处理

- DiffPane 增加独立图层的当前行高亮 `setCurrentLine()`，左右两侧按对齐行同步。
- 拆分 `updateHighlightSelections()` 的差异块区间，避免当前行底色与普通差异高亮互相覆盖。
- 颜色设置新增 Current line 亮/暗两套默认值。
- Next/Previous 到达首尾时停止跳转并在状态栏提示；BinaryCompareView 同步修改。
- 清理废弃的 `firstVisibleLineChanged` 信号与 `onScrollValueChanged`，补充翻译与文档。

> **结果**：当前差异可辨识，导航不再绕回。

---

<a id="s23"></a>

## 23. 首行误显示差异与跳转后首行底色异常

**时间**：2026-11-22 08:14

### 用户请求

*用户原话*

> 显示效果还是不太对哦. 1.  刚打开一对文件内容比较显示时, 第1行总是貌似显示差异了,如截图1所示. 2. 当我用Next Difference按钮来到下一个差异块时, 其中第1行(如截图2的第12行)显示了不同的背景色

### 截图

<p align="center">
  <img src="assets/development-history/20261122-080837.png" alt="打开文件后左侧红底差异块、右侧灰色缺失块，首行显示异常" width="900" style="max-width:100%;height:auto;">
</p>
<p align="center"><em>图 23：打开文件后左侧红底差异块、右侧灰色缺失块，首行显示异常</em></p>

<p align="center">
  <img src="assets/development-history/20261122-080914.png" alt="局部放大：左侧 12–14 行整块高亮，右侧对应为灰色 filler 行" width="900" style="max-width:100%;height:auto;">
</p>
<p align="center"><em>图 24：局部放大：左侧 12–14 行整块高亮，右侧对应为灰色 filler 行</em></p>

### 助手处理

- 根因：单行当前行高亮机制在打开文件时默认命中第 1 行，跳转后又会叠加在差异块首行上。
- 移除 `DiffPane::setCurrentLine`、`m_currentDisplayLine` 与 Theme 的 `currentLine` 配置。
- 改为 `m_currentDiffIndex` 对整个当前差异块着色，使用 `Theme::color("diffCurrent")`（亮色 `#ffc98f`，暗色 `#6b4a28`）；filler 保持灰色。
- 初始化时 `m_currentDiffIndex = -1`；followCursor 在光标进入/离开差异块时更新或清除高亮。
- 颜色项由 Current line 改名为 Current difference，补充中英文翻译并更新文档。

> **结果**：首行误高亮与跳转后首行异色问题消除，当前差异块整体高亮。

---

<a id="s24"></a>

## 24. 同屏导航不滚动，跨屏保留 5 行上下文

**时间**：2026-11-22 08:24

### 用户请求

*用户原话*

> 前面的问题已解决, 改善建议: 1. 当下一个差异仍在当前屏可显示范围时, 按Next Differrence不将文件内容上滚, 而是保持不动, 只去改变高亮颜色块. 2. 当下一个差异不在当前屏显示范围需要刷新显示屏的内容时, 不要将差异的开始作为当前屏的第1行, 而是将前5行做为当前屏的第一行, 以便用户有更好的参照来分辨当前的差异点.

### 助手处理

- DiffPane 新增 `isLineVisible(int)`，用 `blockBoundingGeometry` 结合 `contentOffset` 精确判断整块是否完整可见。
- FileCompareView 新增常量 `kDiffContextLines = 5`。
- `navigateToBlock()`：目标块完整可见时不滚动，只切换高亮；需要滚动时定位到 `差异起始行 - 5`。
- Next/Previous/First/Last 与概览条点击共用同一套滚动逻辑；更新文档。

> **结果**：同屏导航视图稳定，跨屏导航保留 5 行参照上下文。

---

<a id="s25"></a>

## 25. 文件夹比较新增同步方向列与右键菜单

**时间**：2026-11-22 08:44

### 用户请求

*用户原话*

> 在文件夹比较视图, 参照截图1的红色框起来的列, 在截图2的红色框处增加一列, 用于表示缺省的文件更新方向, 从文件修改时间更新的一端指向更旧的一端, 当两边的修改时间完全相同时, 从文件尺寸更大的一端指向较小的一端. 然后在中间这个图标上鼠标右键菜单, 弹出如图三的对话框, 其中reverse表示将操作方向反转, 相应的图标要刷新, delete表示准备删除两侧的同名文件, 这时图标变为叉形图标, 当用户再次选择Do it now选项时去执行文件拷贝或删除动作.

### 截图

<p align="center">
  <img src="assets/development-history/20261122-083243.png" alt="参考：Synchronize It! 3.4 双栏窗口，红框圈出中间的绿色方向箭头列" width="900" style="max-width:100%;height:auto;">
</p>
<p align="center"><em>图 25：参考：Synchronize It! 3.4 双栏窗口，红框圈出中间的绿色方向箭头列</em></p>

<p align="center">
  <img src="assets/development-history/20261122-083333.png" alt="QWinMerge 文件夹比较视图，红框标出左右尺寸列之间待新增的方向列位置" width="900" style="max-width:100%;height:auto;">
</p>
<p align="center"><em>图 26：QWinMerge 文件夹比较视图，红框标出左右尺寸列之间待新增的方向列位置</em></p>

<p align="center">
  <img src="assets/development-history/20261122-083735.png" alt="参考：Synchronize It! 的方向图标右键菜单，含 Reverse、Delete、Do it now!" width="900" style="max-width:100%;height:auto;">
</p>
<p align="center"><em>图 27：参考：Synchronize It! 的方向图标右键菜单，含 Reverse、Delete、Do it now!</em></p>

### 助手处理

- 双目录模式由 6 列改为 7 列，`kSyncColumn = 4`，Direction 位于 Right Size 与 Left Modified 之间；三目录模式保持 8 列不变。
- 缺省方向规则：目录不显示；仅左侧存在为左→右；仅右侧存在为右→左；两侧都存在时按修改时间“新→旧”，时间完全相同则按尺寸“大→小”，仍相同则不显示。
- 新增 `syncDirectionIcon()` 绘制方向箭头与删除叉形，并在单元格设置对应 tooltip。
- 右键菜单提供 `Reverse`、`Delete`、`Do it now!`；手动方向存入 `m_syncOverrides`（按 relativePath），刷新后保留、重新选择目录对时清空。
- `executeSyncAction()` 负责拷贝（自动创建目标父目录、按备份设置备份）与删除（确认框、备份、按设置移入回收站），成功后刷新比较。
- 补充 zh_CN/zh_TW 翻译并更新 04-folder-compare.md。

> **结果**：方向列、默认规则、右键菜单与执行动作全部实现；本机无 Qt 工具链，未编译验证。

---

<a id="s26"></a>

## 26. 单侧文件的菜单可用性调整

**时间**：2026-11-22 08:49

### 用户请求

*用户原话*

> 当只有一侧存在某个文件时, Delete选项应可用, Reverse选项应不可用

### 助手处理

- 调整 `showSyncMenu`：单侧存在文件时 Delete 可用（标记后图标变叉），Reverse 禁用。
- 仅当两侧都存在时，Reverse 才会按当前方向启用。
- `Do it now!` 行为不变：单侧文件选择删除时只删除存在的一侧。

> **结果**：菜单可用性符合单侧/双侧文件的差异语义。

---

<a id="s27"></a>

## 27. 左右方向箭头使用不同颜色

**时间**：2026-11-22 08:55

### 用户请求

*用户原话*

> 左向箭头和右向箭头使用不同的颜色, 以便更好的辨识度

### 助手处理

- 左→右箭头改为蓝色 `#1f6fd1`，右→左箭头改为橙色 `#d97a1a`。
- 删除状态保持红色叉形不变；文档中的方向列说明同步更新。

> **结果**：两个方向在视觉上可直接区分。

---

<a id="s28"></a>

## 28. 项目命名建议

**时间**：2026-11-22 09:00

### 用户请求

*用户原话*

> 项目名称感觉不太好, 请提供一些更好名称的建议?

### 助手处理

- 指出现名 QWinMerge 的问题：Q 前缀过时、Win 暗示仅支持 Windows、易与 WinMerge 商标混淆。
- 给出短品牌词候选：Twofold、Duet、Janus、Bifold；功能直白型候选：DiffDeck、MergeDeck、TwinSync、SideDiff。
- 推荐 Twofold，并梳理改名影响面：CMake/qmake、可执行文件、QSettings、翻译、文档、图标；命名空间 qwm 可保留。

> **结果**：形成候选清单与推荐方案，等待用户决定。

---

<a id="s29"></a>

## 29. Deck 后缀的替代方案

**时间**：2026-11-22 09:02

### 用户请求

*用户原话*

> MergeDeck, DiffDeck中的Deck还可以换成其他单词么?

### 助手处理

- 检查/观察类：Scope（DiffScope/MergeScope）、Lens、Prism；Scope 与比较工具语义最贴合。
- 工具/工作台类：Bench、Forge、Studio、Craft；Forge 偏开发者，Studio 偏成套工具。
- 直白描述类：Panes、View、Desk；View 太通用、Desk 与 Deck 太接近，不建议。
- 建议首选 DiffScope / MergeScope。

> **结果**：用户选定 DiffScope。

---

<a id="s30"></a>

## 30. 项目正式更名为 DiffScope

**时间**：2026-11-22 09:06

### 用户请求

*用户原话*

> 就选DiffScope吧, 请将更新项目及其文档

### 助手处理

- 批量替换全部文本文件中的 QWinMerge/qwinmerge 命名，覆盖源码头注释、构建脚本、README、8 篇文档、命令行用法与关于对话框。
- CMake 项目名改为 DiffScope，可执行目标与产物改为 diffscope/DiffScope.app；qmake 工程改名为 `diffscope.pro`，TARGET 同步。
- 翻译文件改名为 `diffscope_zh_CN.ts`、`diffscope_zh_TW.ts`，LanguageManager 与构建脚本的加载路径同步更新，XML 校验通过。
- 组织名/应用名、单实例标识、便携配置文件名改为 DiffScope/DiffScope.SingleInstance/diffscope.ini。
- 新目录 DiffScope 包含完整 80 个文件；旧 QWinMerge 目录因部分文件被编辑器占用，暂留副本待手动删除。
- 未添加旧配置迁移逻辑，旧 `qwinmerge.ini` 不会被新程序自动读取。

> **结果**：项目完成全量改名，新目录内无旧名称残留；本机无 Qt 工具链，未编译验证。

---

<a id="s31"></a>

## 31. 整理完整开发历史文档

**时间**：2026-11-22 09:13

### 用户请求

*用户原话*

> 请帮我整理本工程的完整开发历史成markdown和doc文件, 从最初的请求开始, 包括我请求的内容(文字和图片)及你的回复, 每次请求作为一个段落,注意格式的美观及图片的显示清晰度

### 助手处理

- 按时间顺序整理 31 个开发阶段，每段包含时间、用户请求、截图、助手处理与结果。
- 从工作区截图中筛选出本项目的 27 张图片，按时间命名后归档到 `docs/assets/development-history/`。
- 同时生成 Markdown 与 Word（.docx）两种版本；图片在 Markdown 中自适应宽度，在 Word 中按页面宽度嵌入并附编号图注。

> **结果**：开发历史文档生成完成：Markdown 与 Word 版本内容一致。

---

<a id="s32"></a>

## 32. 四项体验改进：增量显示、匹配范围、箭头修复与任务栏图标

**时间**：2026-11-23

### 用户请求

*用户原话*

> 四点改进建议: 1. 当进行目录比较时, 可能需要较长时间, 建议比较一些文件和目录就显示出来, 不然用户感觉不到进展, 同时在toolbar所在行的后面显示文字信息"已比较XXX个文件"; 2. 在选择比较文件夹的对话框中, 添加需要比较的文件的匹配方案: All/Only Left/Only Right; 3. 在文件比较视图里, toolbar里的左箭头/右箭头图标(用将当前差异点推向对方)的功能貌似没起作用? 4. 打开DiffScope后, 在Windows底部显示的图标貌似是未知应用程序的图标?

### 助手处理

**（1）文件夹比较增量显示与进度文字**

- `FolderCompareEngine` 新增 `FolderProgressCallback` 与 `FolderBatchCallback` 两个 `std::function` 回调：目录扫描阶段上报 `(0, 0)` 表示总量未知，之后每定稿 100 个条目投递一批。
- 多线程分支由整体 `blockingMap` 改为按块（每块 100 项）`blockingMap`：块内并行、块结束所有工作线程汇合后才触发回调，保证回调期间 `QVector` 不会被并发改写；`stopAfterFirstDiff` 与单线程模式保持顺序语义。
- `FolderCompareView` 通过 `QMetaObject::invokeMethod(..., QueuedConnection)` 把批次抛回 UI 线程增量追加树节点，无需等全部比较完成；工具栏行尾新增“已比较 N 个文件”标签（仅计文件、不含目录），扫描结束自动隐藏，由原摘要标签给出最终汇总。
- 新增 `m_compareRunId` 代际编号，重新比较时丢弃上一轮残留的跨线程回调；`onFinished` 仍全量重建树以补全 `UserRole` 下标与结果过滤；进度条在扫描阶段显示忙碌动画，进入逐项比较后切换为确定进度。

**（2）Compare Folders 对话框匹配方案**

- 对话框新增 Match files 下拉框：`All` / `Only Left` / `Only Right`，带悬浮提示；选择持久化到 `Folder/MatchScope`（0/1/2），重新打开对话框时自动回填。
- 引擎新增 `MatchScope` 枚举与 `scopeKeepsItem()` 过滤：单侧模式直接跳过对侧独有条目，公共文件三种模式下都参与比较；`pruneEmptyDirectories()` 剪枝不含任何保留文件的空目录；三目录模式不受影响。

**（3）文件比较左右箭头“没反应”修复**

- 根因：打开文件时 `m_currentDiffIndex = -1`，光标通常停在相同行，旧逻辑只在状态栏给出一条易被忽略的提示，表现为按钮失效。
- 新增 `targetDiffBlock()` 三级回退：光标所在差异块 → 当前差异块 → 第一个差异块（对齐 WinMerge 的 Current Difference 语义）；复制前先 `navigateToBlock()` 定位到目标块，用户可直接看到差异高亮消失；仅当完全没有差异时才提示。

**（4）Windows 任务栏图标**

- 本机无 SVG 光栅化工具链，改用 Pillow 按 `app.svg` 设计以 4 倍超采样程序化绘制，生成含 16/24/32/48/64/128/256 七种尺寸的 `resources/icons/app.ico`；生成脚本 `resources/generate_app_icon.py` 保留在仓库中可复现。
- 新增 `resources/diffscope.rc` 嵌入图标，CMake 用 `target_sources`、qmake 用 `RC_FILE` 分别接入；`qwm.qrc` 增加 app.ico 条目。
- `main.cpp` 启动时调用 `SetCurrentProcessExplicitAppUserModelID(L"DiffScope.DiffScope")`，窗口图标优先使用多尺寸 ICO、ICO 插件不可用时回退 SVG，任务栏与资源管理器均可显示正确图标。

**收尾**

- zh_CN/zh_TW 翻译各新增/替换 5 条文案（“已比较 N 个文件”“匹配文件：”“仅左侧/仅右侧”等），XML 校验通过，两份文件各 533 条消息。
- `docs/04-folder-compare.md` 同步补充匹配范围、分批回调与增量刷新机制。

> **结果**：四项改进全部落地，声明/定义配对、调用点、线程安全与列索引均通过静态复核；本机无 Qt 工具链，未编译验证，需在 Qt 6.2+ 环境中构建回归。

---

<a id="s33"></a>

## 33. 匹配方案调整为 Both/Only Left/Only Right/All（缺省 Both）

**时间**：2026-11-24

### 用户请求

*请求要点（会话记忆整理）*

> 文件夹比较的文件匹配方案改为 Both / Only Left / Only Right / All 四个选项，缺省选 Both（只比较两侧都存在的文件）。

### 助手处理

- `MatchScope` 枚举调整为 `Both / LeftSide / RightSide / All` 四值，`FolderCompareOptions::matchScope` 缺省值由 `All` 改为 `Both`，与下拉框索引 0 对齐。
- FolderCompareDialog 的 Match files 下拉框改为 `Both`、`Only Left`、`Only Right`、`All` 四项，回填用 `qBound(0, ..., 3)` 防止索引越界；设置项 `Folder/MatchScope` 沿用 0–3 索引持久化。
- `scopeKeepsItem()` 按新语义过滤：Both 仅保留两侧共有条目，LeftSide/RightSide 仅保留对应单侧条目，All 全部保留；公共文件在任何模式下都参与比较，空目录仍由 `pruneEmptyDirectories()` 统一剪枝；三目录模式不受影响。
- zh_CN/zh_TW 翻译同步更新，两份 .ts 各 534 条消息，XML 校验通过；`docs/04-folder-compare.md` 同步新语义。

> **结果**：匹配方案四选一、缺省 Both；静态复核 compare3 三目录路径与剪枝逻辑无回归，本机无 Qt 工具链，未编译验证。

---

<a id="s34"></a>

## 34. EOL 忽略失效排查：BOM 检测的 NUL 截断 bug

**时间**：2026-11-24

### 用户请求

*请求要点（会话记忆整理）*

> 选项里的 Ignore EOL differences / Ignore missing EOL 不生效：两个只有行尾符不同的文件（如 Makefile，188 字节全 LF 对 195 字节全 CRLF）仍显示 Different。

### 助手处理

**（1）静态复核 EOL 链路——业务逻辑本身无误**

- 复核 `FolderCompareEngine::compareFiles`：开启任一忽略项时 `textMayNormalize=true`，大小不同不再直接判 Different；非二进制文件走 decode → splitLines → diffLines，差异块数为 0 即判 Same。
- 复核 `TextDocument::splitLines` 与 `DiffEngine::diffLines`：CRLF 的 `\r` 收入 TextLine.eol 而非行文本；ignoreEol 开启时 eol 不参与行 key 构造。链路逻辑正确，问题出在更上游。

**（2）插桩诊断，用运行时证据定位**

- 在 FolderCompareEngine 临时加入分阶段探针日志（选项快照、原始字节 LF/CR 计数、探测编码、解码后换行符计数、splitLines 行数、最终判定），输出到部署目录的 diffscope_cmp.log。

**（3）VM 编译事故与工程字符集加固**

- 用户在 VMware 内构建时遇到 g++ 报 `null character(s) ignored` 与 end of input。本地源码字节级核查无 NUL、无 BOM、括号平衡，判定为文件在拷贝/保存环节被转成 UTF-16；改用 zip 打包或共享文件夹复制后解决。
- 工程加固：diffscope.pro 的 win32-g++ 分支与 CMakeLists.txt 的 MinGW 分支增加 `-finput-charset=UTF-8`（MSVC 分支原有 `/utf-8`），显式声明源文件输入字符集。

**（4）日志锁定根因：所有文件被误判为 UTF-32 BE**

- 真实 Makefile 的探针输出：原始字节 `LF=7 CR=0 bytes=188` 正常，但 `enc=UTF-32 BE bom=1`；解码后 `len=92 LF=0 CR=0`——换行符全部丢失；`splitLines L=1 R=1`，每个文件只剩 1 行，两个大字符串必然不同 → blocks=1 → 永远 Different。
- 此前 227 个正确显示 Same 的文件，是被更前面的字节全等判断（`leftData == rightData`）提前拦截，根本没走到编码检测。

**（5）根因：含 NUL 的 C 字符串字面量被截断**

- TextDocument.cpp 的 BOM 检测写成 `data.startsWith("\x00\x00\xFE\xFF")`。该字面量是 `const char*`，首字节即 NUL；`QByteArray::startsWith(const char*)` 按 NUL 结尾的 C 字符串解析，得到空前缀，而 `startsWith("")` 对任意数据恒为 true——于是所有文件都命中第一个分支，被误判成 UTF-32 BE 带 BOM，decodeUtf32 按 4 字节一组乱解，换行符尽数丢失。

**（6）修复：显式长度的 BOM 常量**

- 在匿名命名空间顶部定义五个带显式长度的常量，如 `const QByteArray kUtf32BeBom("\x00\x00\xFE\xFF", 4);`，替换 looksBinary、detectEncoding、decode、encode 中全部 BOM 字面量；decode 剥离 BOM 时统一改用常量的 `.size()`，杜绝 NUL 截断。
- 全树检索确认含 NUL 的 startsWith 写法仅此一处，修复后无残留。

**（7）验证与诊断代码清理**

- 本机无 Qt 工具链，用 Python 对真实 Makefile 做端到端模拟：旧逻辑复现 UTF-32 误判 → 1 行 → Different；修复后正确识别 UTF-8 → 7 行 → 0 差异块 → Same。
- 移除 FolderCompareEngine 中全部探针与临时 include，恢复整洁，EOL 业务逻辑原样保留。

**（8）一次“问题仍在”的波折：陈旧 exe**

- 用户首次重测后反馈问题仍在。新日志症状与修复前完全一致，且仍含已删除的 probe 输出；时间戳显示 exe 构建于 15:40，而修复源码落盘于 15:47——运行的是修复前的旧构建。指导用户全量重传源码、删除 build 目录干净重建并重新部署。

**收尾**

- 干净重建后重跑同一对目录：仅行尾不同的 Makefile 等文件正确显示 Same，真实内容差异（左右行数本身不同的 .c 文件）仍如实报 Different，28 个差异项下降到只剩真实差异。

> **结果**：EOL 忽略失效问题闭环。根因是 BOM 字面量 NUL 截断导致编码探测恒真，而非 EOL 比较逻辑本身；修复经 Python 模拟与用户实机构建双重验证。沉淀经验：含嵌入 NUL 的字节序列必须用 `QByteArray(ptr, length)` 显式长度构造，不能依赖 C 字符串语义。

---

<a id="s35"></a>

## 35. 同步拷贝后不再自动刷新，方向列改为等号

**时间**：2026-11-24

### 用户请求

*请求要点（会话记忆整理）*

> 文件夹比较完毕后，把文件拷贝到左边/右边会自动重新刷新比较；希望改成不自动刷新，只把中间的左/右箭头图标改成等号。

### 助手处理

- `SyncDirection` 枚举新增 `Equal`，表示用户已执行同步拷贝、两侧内容一致；新增运行期集合 `QSet<QString> m_syncedPaths`，只在当前比较结果内有效，任何一次 `startCompare()`（含手动 Refresh）都会清空，仍以磁盘实际内容为准。
- `syncDirectionIcon()` 新增等号绘制：与箭头同尺寸（16×16 逻辑坐标、2 倍缩放）的两条绿色圆角横线（`#2e7d32`），悬浮提示“已同步 / Synchronized”。
- 三个复制入口（方向列右键 Do it now!、行右键 Copy to Left/Right、工具条左右复制按钮）成功后去掉 `refresh()`，统一改为 `markItemSynchronized()`：仅把该行图标换成等号，并清除该路径残留的手动方向覆盖，不触发整树重新扫描。
- 等号状态下方向列右键菜单的 Reverse 与 Do it now! 自动禁用，Delete 仍可用；删除动作（Delete both sides / Delete Left / Delete Right）保留刷新，因为条目存在性已变化。
- zh_CN/zh_TW 翻译新增“Synchronized/已同步”，各 535 条，XML 校验通过；`docs/04-folder-compare.md` 的 3.4.1 节补充等号语义与“复制不刷新、删除才刷新”的行为说明。

> **结果**：复制后不再重新扫描整树，仅有变化的行图标变为绿色等号；顶部统计数字在手动 Refresh 前保持旧值，这是“不自动刷新”的预期取舍。静态复核三处复制入口与两处 `switch` 已覆盖全部枚举值，本机无 Qt 工具链，未编译验证。

---

<a id="s36"></a>

## 36. 工具条状态文字显示不全：可省略标签与进度条可见性

**时间**：2026-11-24

### 用户请求

*请求要点（会话记忆整理）*

> 大文件夹比较时，工具条红框位置（`Comparing...` 处）的文字显示不全。

### 助手处理

- **定位**：红框处只显示 `Comparing...`，其右侧本应出现的进度条与 `Compared N files` 均不可见。原因有二：其一，两者通过 `QToolBar::addWidget()` 加入工具条，但可见性用 `widget->setVisible()` 控制，而工具条中这类控件由 `QWidgetAction` 接管，可见性应设置在 action 上；其二，布局空间不足时 `QLabel` 不会自动省略，长文本被硬裁，相邻控件也可能被整块挤出可见区。
- **可省略标签**：新增轻量 `ElidedLabel`（`FolderCompareView.h`）。`sizeHint()` 按全文宽度计算，避免文字被省略后 sizeHint 缩小引发反复重排；`minimumSizeHint()` 宽度返回 0，空间不足时优先压缩标签而不是挤出后续控件；`resizeEvent` 中用 `QFontMetrics::elidedText` 右侧省略，并将全文写入 tooltip。
- **合并状态文本**：`m_summary` 改用 `ElidedLabel`，删除独立的 `m_compareCountLabel`，文件数并入同一标签——比较中显示 `Comparing... %1 files`，完成后显示 `N items: X same, ...` 统计，减少一个抢占工具条空间的控件。
- **进度条可见性**：改为 `m_progressAction = bar->addWidget(m_progress)`，所有 `setVisible` 调用改到 action 上，并设置最小宽度 60，避免被压缩为 0。
- zh_CN/zh_TW 翻译新增 `Comparing... %1 files`（已扫描 N 个文件 / 已掃描 N 個檔案），各 536 条，XML 校验通过。

> **结果**：比较进行中工具条显示扫描文件数、进度条正常出现；窗口较窄时长文本以省略号收尾，悬停可查看全文，不再出现整段信息消失。静态校验括号平衡、无 NUL、翻译 XML 通过；本机无 Qt 工具链，未编译验证。

---

<a id="s37"></a>

## 37. File 菜单与工具栏新增 Compare Text（临时文本比较）

**时间**：2026-11-25

### 用户请求

*请求要点（会话记忆整理）*

> 在 File 菜单和工具栏里增加 Compare Text，允许打开一对空白的可编辑区域，便于粘贴文字做临时性比较。

### 助手处理

- File 菜单在 “Compare Files...” 之后新增 **“Compare Text...”**（`Ctrl+Shift+T`）；主工具栏在比较文件按钮后新增入口，沿用 `UiIcons::NewFile` 图标，连接到新槽 `MainWindow::openTextCompare()`。
- 对话框 900×600：`QSplitter` 左右各一个可编辑 `QPlainTextEdit`，占位提示“在此粘贴或输入要比较的文本”；底部为 **Compare**（默认按钮）与 **Cancel**。
- 确认后调用 `FileCompareView::setTexts()` 在 MDI 标签页中打开只读对照视图，完整复用现有差异高亮、上下差异导航、复制块、另存等能力；标签名 “Text Compare”，路径栏显示“（文本）”。
- 未直接让 `FileCompareView` 就地编辑：其左右面板展示的是插入填充行后的显示模型，就地编辑会把填充行混入真实文本。改用“对话框收集文本 → 交给对照视图渲染”的方式，不触碰现有合并逻辑。
- zh_CN / zh_TW 各新增 8 条翻译（Compare Text... / Compare Text / Text Compare / 占位提示 / &Compare / Left text / Right text / (Text)），各 544 条，XML 校验通过。

> **结果**：菜单与工具栏入口可用，粘贴两段文本即可得到与文件比较一致的对照结果。静态校验括号平衡、无 NUL、翻译 XML 通过；本机无 Qt 工具链，未编译验证。

---

<a id="s38"></a>

## 38. 行内字符级差异高亮：多行块、颜色加强与覆盖顺序修复

**时间**：2026-11-27 至 2026-11-28

### 用户请求

*请求要点（会话记忆整理）*

> 像 WinMerge 那样，把差异行中真正不同的部分用不同颜色标出；WinMerge 的对比度偏弱，希望更明显。

### 助手处理

- **复用已有底层能力**：`DiffEngine::diffWords()` 返回左右两侧的差异片段，`DiffPane::addInlineHighlight()` 可为指定行片段上色；但原实现只在修改块恰好左右各 1 行时才调用，多行修改块没有字内高亮。
- **支持多行修改块**：改为逐行配对，左右各取 `min(leftCount, rightCount)` 行，第 i 行与第 i 行做词级比较并作用于显示行 `start + i`；多出的单侧行没有对应行可比，保留整行底色。
- **加强对比**：不再直接使用主题色，而是在主题色基础上提高饱和度（+80）、降低明度（-25），并对差异片段使用 `QFont::DemiBold` 加粗，颜色与字重双重区分。
- **首次实测无效果**：用户构建后仍只看到整行黄色。定位到 `DiffPane::rebuildExtraSelections()` 的拼接顺序——行内高亮先加入、整行背景（`FullWidthSelection`）后加入，而 `ExtraSelection` 按顺序合并格式、后者覆盖前者背景，整行底色把字内颜色全部盖掉。
- **修复顺序**：先加入整行底色，最后追加行内差异片段，使字内颜色与加粗叠加在整行底色之上。
- 补充说明：词级比较以词为单位，若同一位置每个词都不同仍会接近整行染色；需要更细粒度时可在设置中启用字符级比较。

> **结果**：多行修改块可显示字内差异，颜色比 WinMerge 更醒目且通过加粗进一步区分。首轮问题来自 `ExtraSelection` 覆盖顺序而非 diff 算法，已修复。本机无 Qt 工具链，未编译验证，由用户在 VM 中构建实测。

---

<a id="s39"></a>

## 39. 文件夹选择改为带历史的下拉框

**时间**：2026-12-12

### 用户请求

*请求要点（会话记忆整理）*

> 将文件夹选择控件改为可下拉选择历史文件夹，个数用一个宏定义。

### 助手处理

- 左右文件夹控件由 `QLineEdit` 改为可编辑 `QComboBox`：`setEditable(true)` 支持手输/粘贴，`NoInsert` 避免回车自动新增重复项，`setMaxVisibleItems()` 限制展开条数。
- 条数宏：`FOLDER_HISTORY_LIMIT 10`，定义在 `FolderCompareDialog.h`。
- `Settings` 新增 `[Folder] LeftHistory` / `RightHistory`（`QStringList`），左右独立。
- 打开对话框时回填历史（最近优先）与上次路径；点 Compare 且校验通过后，将当前路径去重、置顶、按宏裁剪。
- `Browse...` 选完目录写回当前框。

> **结果**：文件夹选择支持历史下拉与手输并存。静态校验通过；本机无 Qt 工具链，未编译验证。

---

<a id="s40"></a>

## 40. Compare Files 改为与 Compare Folders 同风格的选择对话框

**时间**：2026-12-13

### 用户请求

*请求要点（会话记忆整理）*

> 将 Compare Files 的文件选择对话框改为类似 Compare Folders 的风格，只需实现左右两行选择区。

### 助手处理

- 新增 `FileCompareDialog`：`Files` 分组内左右两行（`Left file:` / `Right file:`），每行为可编辑下拉框 + `Browse...`，底部 `Compare`（默认）/ `Cancel`。
- 条数宏：`FILE_HISTORY_LIMIT 10`；`Settings` 新增 `[File] LeftHistory` / `RightHistory`。
- 点 Compare 时校验两侧必填、路径为已存在文件，通过后写入历史。
- `MainWindow::pickAndCompareFiles()` 由“连续弹两次系统文件对话框”改为“先弹自定义对话框，确认后调用 `openFileCompare()`”。
- `diffscope.pro`、`CMakeLists.txt` 加入新源文件；zh_CN / zh_TW 新增 `FileCompareDialog` 上下文 5 条翻译（各 549 条，XML 校验通过）。

> **结果**：文件比较选择与文件夹比较风格一致，支持历史下拉。新增了源文件，构建前需重新执行 qmake/CMake。静态校验通过；未编译验证。

---

<a id="s41"></a>

## 41. Samba 映射盘拷贝失败：覆盖写入替代删除重建

**时间**：2026-12-18

### 用户请求

*请求要点（会话记忆整理）*

> 将右侧（本地）文件推到左侧 Z: 盘（Linux 共享目录映射）时拷贝失败，报错 `Cannot overwrite file: ...dtoc_stream.cpp`；Linux 侧已对目录内源文件 `chmod 777`，而其他目录比较软件可以写入。

### 助手处理

- **根因**：`copyPath()` 与 `copyDirectoryContents()` 采用“目标已存在则 `QFile::remove` 再 `QFile::copy`”。Windows 的删除走 `DeleteFileW`，在共享盘上取决于父目录删除权限、文件是否被 Linux 侧进程占用及 Samba 配置；`chmod 777` 只作用于文件，不保证目录可删。其他软件采用直接覆盖写入，走文件写权限，因此能成功。
- **修复**：新增 `copyFileOverwrite()`，优先以 `WriteOnly | Truncate` 打开目标文件并按 1 MB 分块写入，完全不删除文件；仅在打开失败时回退到“删除 + `QFile::copy`”，保持旧场景可用。
- 两个复制入口（单文件与目录递归）统一改用该函数；新增 `Cannot read file: %1` 翻译（zh_CN / zh_TW 各 1 条，各 550 条）。

> **结果**：共享盘“可写不可删”场景不再因删除失败而中断拷贝；目标文件权限与属性保持原状。静态校验（无 NUL、括号平衡、翻译 XML）通过；未编译验证。

---

<a id="s42"></a>

## 42. 关闭子视图后回到打开前的视图

**时间**：2026-12-19

### 用户请求

*请求要点（会话记忆整理）*

> 打开多个文件夹比较视图后，从最后一个打开文件比较视图，关闭该视图时应回到打开它之前的文件夹比较视图，而不是切换到第一个视图。

### 助手处理

- 所有视图统一经 `MainWindow::addView()` 创建；此前未记录打开前的激活窗口，`QMdiArea` 在子窗口关闭后按内部顺序切换，通常落到第一个标签。
- 在 `addSubWindow()` 之前用 `QPointer<QMdiSubWindow>` 记录当前激活窗口；新子窗口 `destroyed` 时，若该窗口仍存在则 `setActiveSubWindow()` 恢复。
- 使用 `QPointer` 与 `subWindowList().contains()` 双重保护，避免原窗口已关闭时的悬空指针；该行为对文件、文件夹、文本、表格比较视图统一生效。

> **结果**：形成栈式回退——A 打开 B，关闭 B 回到 A；A→B→C 依次关闭回到 B、A。静态校验（`addView` 段落括号平衡、无 NUL）通过；未编译验证。

---

<a id="s43"></a>

## 43. About 对话框重新设计，并统一产物名称为 DiffScope

**时间**：2026-12-19

### 用户请求

*请求要点（会话记忆整理）*

> Help 菜单里的 About DiffScope 对话框需要重新设计，参考附件中的经典款式；先做几套设计，确认后再改代码实现。

### 助手处理

- **先出设计稿**：在 `docs/design/about-dialog-designs.html` 提供三套自包含静态设计——A 现代卡片、B 经典双栏、C 品牌横幅，均包含 GitHub 项目主页、版本 1.0.0、Qt 版本、运行平台与 GPL-2.0-or-later 信息。
- **按反馈迭代方案 B**：用户选定以 B 为主并提出四点调整——软件名放大突出、名称下增加副标题“基于 Qt 的跨平台文件与文件夹比较工具”、右侧“项目主页”按钮改为“复制版本信息”、下方“链接”分组改为“项目主页”。设计稿更新并确认后再动代码。
- **实现**：`MainWindow::showAbout()` 由 `QMessageBox::about()` 改为 `QDialog` 经典双栏布局：
  - 左侧 72px 图标与 23px 加粗产品名，下方为副标题；
  - 依次显示 `Version 1.0.0`、`Qt <版本> · <系统> <架构>`、`(C) 2026 David Chen`；
  - 右侧竖排“确定”与“复制版本信息”；复制内容包含版本、Qt、平台、许可证与 GitHub 地址，复制后按钮短暂显示“已复制”；
  - 下方带边框“项目主页”分组，链接通过 `QLabel::setOpenExternalLinks()` 交给系统浏览器打开 `https://github.com/David1934/DiffScope`；
  - 底部为 GPL 许可证与致谢 WinMerge、Qt 的小字说明。文字颜色取自调色板，兼容深色主题。
- **产物更名**：按用户要求，编译产物统一为 `DiffScope`（含大小写）：CMake 增加 `OUTPUT_NAME "DiffScope"`，qmake 改为 `TARGET = DiffScope`；命令行用法、README 与构建指南同步更新，旧 `diffscope.exe` 不再生成。
- **移除 About Qt**：删除 Help 菜单中的该菜单项与 `qApp->aboutQt` 连接，并清理两份 `.ts` 中的对应条目。
- 翻译：zh_CN / zh_TW 各新增 9 条 About 对话框译文，并更新命令行用法 2 条，XML 校验通过。

> **结果**：About 对话框按经典双栏落地，产品名与构建产物统一为 `DiffScope`，Help 菜单只保留 About DiffScope。静态校验（括号平衡、无 NUL、翻译 XML）通过；本机无 Qt 工具链，未编译验证。因 TARGET / OUTPUT_NAME 变更，构建前需重新执行 qmake / CMake 配置，部署路径改用 `DiffScope.exe`。

---

<a id="s44"></a>

## 44. 新增 WinMerge 风格的 Copy to Left/Right and Advance

**时间**：2026-12-25 17:15

### 用户请求

*原始请求（含截图）*

> D:\Trae-CN\default\DiffScope是一个文件夹和文件比较软件, 请仔细阅读它, 然后帮我添加WinMerge里的copy to Left and Advance及copy to right and Advance功能.

### 截图

<p align="center">
  <img src="assets/development-history/20261225-171548.png" alt="WinMerge 工具栏：红框标注 Copy to Left/Right and Advance 按钮" width="900" style="max-width:100%;height:auto;">
</p>
<p align="center"><em>图 28：WinMerge 工具栏：红框标注 Copy to Left/Right and Advance 按钮</em></p>

### 助手处理

- 在 `FileCompareView` 新增 `copyLeftToRightAndAdvance()` / `copyRightToLeftAndAdvance()`：复制当前差异块到另一侧（支持整块替换/插入/删除），随后按未修改的源文档行号定位并跳转到其后的第一个差异块；已是最后一个差异或两侧内容相同时给出状态栏提示。
- `MainWindow` 的 Edit 菜单与工具栏新增 `Copy Left to Right and Advance` / `Copy Right to Left and Advance` 两个动作，分别使用 `UiIcons::LeftToRightNext` / `UiIcons::RightToLeftNext` 图标，并转发到当前文件比较视图。
- 复制后沿用 `applyEdit()` 重新计算差异与高亮；以源文档（未被修改的一侧）的行号作为跳转基准，避免复制后块索引变化导致跳转错位。

> **结果**：文件比较视图具备 WinMerge 风格的“复制并前进”操作，可连续处理多个差异块。本机无 Qt 工具链，未编译验证。

---

<a id="s45"></a>

## 45. 约束：仅修改代码，不执行构建

**时间**：2026-12-25 17:20

### 用户请求

*原始请求*

> 不需要构建, 帮我修改代码即可

### 助手处理

- 明确后续所有改动只修改源码、构建配置与文档，不调用编译工具链（本机亦无 Qt 工具链）。
- 修改方式为阅读源码后在临时目录编写 Python 补丁脚本，对项目文件做唯一匹配替换，并做括号平衡、无 NUL 等静态检查；完成后清理临时脚本。

> **结果**：该约定在后续各阶段持续遵循，文档中均如实标注“未编译验证”。

---

<a id="s46"></a>

## 46. 文件比较视图支持手动编辑并在退出时提示保存

**时间**：2026-12-25

### 用户请求

*原始请求*

> 在文件对比视图里, 目前貌似不运行用户进行手动编辑的吧, 请帮我修改代码, 运行用户手动编辑, 并在用户退出时提醒存盘(如未存盘)

### 助手处理

- 启用左右 `DiffPane` 的可编辑能力：用户直接编辑窗格后通过 `textChanged` 回写行模型（`syncEditedSide()`），重新计算差异、行号与高亮，并标记 `m_leftModified` / `m_rightModified`。
- 通过 `m_editSuppressed` 标志与 RAII `EditSuppressGuard` 抑制程序化加载、刷新与语法高亮 `rehighlight()` 引发的 `textChanged` 误回写。
- 关闭标签页、关闭子窗口或退出应用时检测未保存修改并弹出保存确认提示；`modifiedChanged` 驱动标签页与窗口标题的修改标记。

> **结果**：文件比较视图可手动编辑，并在退出/关闭未保存时提醒存盘。未编译验证。

---

<a id="s47"></a>

## 47. 修复文件夹比较双击打开文件后左侧为空

**时间**：2026-12-26

### 用户请求

*原始请求*

> 这个改动, 貌似有问题, 我对两个文件夹进行比较后, 双击其中一对有差异的文件, 打开文件比较视图后, 右边的文件内容显示了, 左边窗口却显示空, 请仔细看看是什么原因导致的?

### 助手处理

- 根因：`openFiles()` 中 `setLanguageForFile()` 触发 `QSyntaxHighlighter::rehighlight()`，进而发出 `QTextDocument::contentsChanged` / `QPlainTextEdit::textChanged`；此时 `m_syncing == false` 且窗格尚为空，`syncEditedSide(true)` 把 `m_leftLines` 覆盖为单个空行 `[""]`，导致左侧显示为空。
- 修复：新增 `m_editSuppressed` 与 RAII `EditSuppressGuard`，在 `openFiles()`、`openSingleFile()`、`setTexts()`、`applyEditorOptions()`、保存与行过滤等程序化操作期间抑制回写；并修正 `syncEditedSide()` 在 `updated == lines` 分支不再重入 `updateHighlights(true)`。

> **结果**：文件夹比较双击打开文件后左右两侧内容均正常显示。未编译验证。

---

<a id="s48"></a>

## 48. 文件拖放比较

**时间**：2026-12-27 12:03

### 用户请求

*原始请求（含截图）*

> 请帮我增加拖拉文件进入比较的功能: 1. 如截图所示, 如果compare files对话框正显示的, 鼠标拖进DiffScope的视图后, 将拖拉的文件(有可能是一个, 也可能是两个)路径显示在对话框的文件路径里即可, 不直接进行比较 2. 如果compare files对话框没显示, 且拖了两个文件, 则直接进行比较, 且将这两个文件的路径加入到已比较的文件对的历史里. 3. 如果compare files对话框没显示, 且拖了一个文件, 则主动打开compare files对话框(如果尚未打开)显示, 并将拖入的文件路径显示在compare files的左侧/右侧的文件路径里.

### 截图

<p align="center">
  <img src="assets/development-history/20261227-120317.png" alt="DiffScope 主窗口与 Compare Files 对话框" width="900" style="max-width:100%;height:auto;">
</p>
<p align="center"><em>图 29：DiffScope 主窗口与 Compare Files 对话框（文件拖放比较参考）</em></p>

### 助手处理

- `MainWindow` 通过 `qApp->installEventFilter(this)` 统一拦截本地文件 URL 的 DragEnter / DragMove / Drop；`isOwnWidget()` 排除视图内部控件，`dropSideAt(globalPos)` 计算落点区域。
- `handleDroppedPaths(paths, dropSide)` 区分文件夹与文件：Compare Files 对话框显示时仅将 1~2 个文件路径填入对话框（不直接比较）；对话框未显示且拖入 2 个文件时直接 `openFileCompare()` 并写入最近比较历史；未显示且拖入 1 个文件时打开 Compare Files 对话框并填入对应侧。
- `FileCompareDialog` 增加 `setFilePaths(paths, preferredSide)` 与落点判断，支持单个文件按落点覆盖左/右输入框；对话框改为 `QPointer<FileCompareDialog>` 非模态管理，并处理 `QDialog::finished` 接受/取消。
- Qt 5/Qt 6 坐标兼容：`#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)` 使用 `position().toPoint()`，否则使用 `pos()`。

> **结果**：文件拖放三条规则均生效：对话框显示时仅填路径，未显示时双文件直接比较并记入历史，单文件打开对话框并填入对应侧。未编译验证。

---

<a id="s49"></a>

## 49. 拖入单个文件按落点覆盖左/右输入框

**时间**：2026-12-27 12:10

### 用户请求

*原始请求*

> 对话框显示时拖入 1 个文件 → 可覆盖左侧或右侧输入框, 看最后停止拖放落入哪个区域

### 助手处理

- 记录对话框左右路径行控件 `m_leftRow` / `m_rightRow`，新增 `dropSideAt(globalPos)`：落点在左/右行控件内则取对应侧，否则按纵向距离就近判断。
- `setFilePaths()` 支持 `preferredSide`（0 左 / 1 右 / -1 自动）：单文件拖放时按落点覆盖对应输入框，双文件仍按左右填入。

> **结果**：单文件拖放可覆盖左侧或右侧输入框，落点区域判定与视觉位置一致。未编译验证。

---

<a id="s50"></a>

## 50. 文件夹拖放比较

**时间**：2026-12-27 12:30

### 用户请求

*原始请求*

> 类似地, 请帮我增加拖拉文件夹进入比较的功能: 1. 如果compare folders对话框正显示的, 鼠标拖进DiffScope的视图后, 将拖拉的文件夹(有可能是一个, 也可能是两个)路径显示在对话框的文件路径里即可, 不直接进行比较 2. 如果compare folders对话框没显示, 且拖了两个文件夹, 则直接进行文件夹比较, 且将这两个文件夹的路径加入到已比较的文件夹对的历史里. 3. 如果compare folders对话框没显示, 且拖了一个文件, 则主动打开compare folders对话框(如果尚未打开)显示, 并将拖入的文件路径显示在compare folders的左侧/右侧的文件路径里.

### 助手处理

- 复用统一的拖放事件过滤器与 `handleDroppedPaths()`，按 `QFileInfo::isDir()` / `allDirectories()` 分流到文件夹逻辑。
- Compare Folders 对话框显示时仅将 1~2 个文件夹路径填入对话框；未显示且拖入 2 个文件夹时直接 `openFolderCompare()` 并写入最近文件夹对历史；未显示且拖入 1 个文件夹时打开 Compare Folders 对话框并填入对应侧。
- `FolderCompareDialog` 增加 `setFolderPaths(paths, preferredSide)` 与 `dropSideAt()`，非模态由 `QPointer<FolderCompareDialog>` 管理。

> **结果**：文件夹拖放三条规则生效，与文件拖放行为保持一致。未编译验证。

---

<a id="s51"></a>

## 51. Word/Excel（OOXML）文字提取比较

**时间**：2026-12-27

### 用户请求

*原始请求（含截图）*

> 请参照Araxis Merge, 实现word和excel文件的比较, 如截图所示, 仅比较文字内容(用户大多数时候关心的改动), 不需要比较格式及内嵌图片部分.

### 截图

<p align="center">
  <img src="assets/development-history/20261225-161931.png" alt="参考：Araxis Merge 对比 Word 文档文字" width="900" style="max-width:100%;height:auto;">
</p>
<p align="center"><em>图 30：参考：Araxis Merge 对比 Word 文档文字内容</em></p>

<p align="center">
  <img src="assets/development-history/20261225-171902.png" alt="参考：Araxis Merge 对比 Excel 工作簿文字" width="900" style="max-width:100%;height:auto;">
</p>
<p align="center"><em>图 31：参考：Araxis Merge 对比 Excel 工作簿文字内容</em></p>

### 助手处理

- 新增 `src/core/OfficeTextExtractor.h/.cpp`，纯 QtCore 实现最小 ZIP 读取器（中央目录解析 + 自实现 RFC 1951 inflate/Huffman 解码，支持 stored/deflate）与 `QXmlStreamReader` 解析 OOXML。
- `.docx/.docm`：读取 `word/document.xml`，按段落提取 `<w:t>` 文本并处理换行/制表符，忽略格式与内嵌图片；`.xlsx/.xlsm`：读取 `sharedStrings.xml` 与各 `xl/worksheets/sheetN.xml`，支持共享字符串、内联字符串、数字/布尔/公式缓存值，按行输出并以制表符分隔单元格。
- `FileCompareView` 新增 `loadCompareDocument()`：Office 文件经 `OfficeTextExtractor::isOfficeFile()` / `extract()` 提取文字后通过 `TextDocument::loadFromText(text, 绝对路径)` 载入；`m_leftIsFile/m_rightIsFile` 设为 `false`，避免保存时覆盖原文档，并关闭该侧语法高亮。
- `reloadFromDisk()` 对 Office 文档重新提取；`CMakeLists.txt` 与 `diffscope.pro` 加入 `OfficeTextExtractor` 源文件。

> **结果**：.docx/.docm/.xlsx/.xlsm 文档仅比较提取出的文字内容，不比较格式与内嵌图片。未编译验证。

---

<a id="s52"></a>

## 52. 旧版二进制 .doc/.xls 文字提取比较

**时间**：2026-12-27

### 用户请求

*原始请求*

> 请补充支持旧版二进制 .doc/.xls 文件的文字提取比较

### 助手处理

- 在 `OfficeTextExtractor.cpp` 实现 OLE2 复合文档读取器 `CompoundFile`：解析 512/4096 字节扇区头、FAT/DIFAT/MiniFAT、目录项与 mini stream，支持读取 `WordDocument`/`1Table`/`0Table`/`Workbook`/`Book` 等流。
- `.doc`：读取 FIB 标志（加密 fEncrypted 拒绝、fWhichTblStm 选择表流），解析 CLX → Prc → Pcdt/PlcPcd 分片表，按 `ccpText` 只取正文；压缩分片按 CP1252 解码、非压缩分片按 UTF-16LE 解码；Word 6/95 回退到 `fcMin..fcMac`；清理段落/制表/域代码等控制字符。
- `.xls`：解析 BIFF8/BIFF5 记录流，支持 `SST`（含跨 `CONTINUE` 记录的字符 grbit 切换、富文本/扩展段跳过）、`BOUNDSHEET`、`LABELSST`、`LABEL`/`RSTRING`、`NUMBER`、`RK`/`MULRK`、`BOOLERR`、`FORMULA`（含后续 `STRING` 记录与布尔/错误结果）；按工作表输出 `[Sheet: 名称]` 与制表符分隔行。
- `isOfficeFile()` 与 `extract()` 增加 `doc`/`xls` 分派，与 OOXML 一致按只读文字提取处理；加密 `.doc` 给出明确错误提示。

> **结果**：旧版二进制 .doc/.xls 文件仅比较文字内容。未编译验证。

---

<a id="s53"></a>

## 53. 增加 .ppt/.pptx 文档比较支持

**时间**：2026-12-27

### 用户请求

*原始请求*

> 可以也增加.ppt/pptx文档的比较支持吗?

### 助手处理

- `.pptx`：枚举 `ppt/slides/slideN.xml` 按页码排序，解析 `<a:p>` 段落中的 `<a:t>` 文本与 `<a:br/>` 换行，表格按行输出、单元格制表符分隔；输出 `[Slide: N]` 加逐行文本。
- `.ppt`（97-2003 二进制）：复用 `CompoundFile` 读取 `PowerPoint Document` 与 `CurrentUser` 流，解析 CurrentUser 头、UserEditAtom 链与 PersistDirectoryAtom 得到持久 ID 到流偏移的映射；按 `SlideListWithText` 的 `SlidePersistAtom` 顺序取得幻灯片顺序，逐页递归遍历记录树提取 `TextCharsAtom`（UTF-16LE）与 `TextBytesAtom`（CP1252），跳过备注/母版/讲义等非正文容器。
- 持久目录不可用时回退线性扫描顶层幻灯片容器；仍失败则扫描整个流并跳过非正文容器；段落控制符（`\r`/`\x0B`）转为换行，输出 `[Slide: N]`；`isOfficeFile()` / `extract()` 增加 `ppt`/`pptx` 分派。

> **结果**：.ppt/.pptx 仅提取文字内容参与比较，行为与其它 Office 文档一致。未编译验证。

---

<a id="s54"></a>

## 54. 修复 OfficeTextExtractor 的 -Warray-bounds 编译告警

**时间**：2026-12-27 15:19

### 用户请求

*原始请求（含截图）*

> 请修复附件图片中的编译错误

### 截图

<p align="center">
  <img src="assets/development-history/20261227-151906.png" alt="Qt Creator Issues 面板：OfficeTextExtractor.cpp 第 29 行 readU16 触发 -Warray-bounds 告警" width="900" style="max-width:100%;height:auto;">
</p>
<p align="center"><em>图 32：Qt Creator Issues 面板：OfficeTextExtractor.cpp 第 29 行 readU16 触发 -Warray-bounds 告警</em></p>

### 助手处理

- 告警定位到 `readU16()` / `readU32()`：直接对 `data.constData() + offset` 做 `p[0]`/`p[1]` 下标访问；GCC 内联进 `extractXlsText()` 后将 `QByteArray::constData()` 指向的对象判定为 `const char [1]`，报 array subscript 1 outside array bounds。
- 改为先检查 `offset < 0 || offset >= data.size() || data.size() - offset < 2/4`，再通过 `data.at(offset)` 逐字节读取并组装，避免对 `constData()` 指针做下标访问。

> **结果**：消除截图中的编译告警。未编译验证。

---

<a id="s55"></a>

## 55. 文件比较视图路径栏与双击图标重开 Compare Files

**时间**：2026-12-27 15:59

### 用户请求

*原始请求（含截图）*

> 关于文件比较视图的优化: 1. 如截图所示, 绿色框的左右侧文件名, 请加上文件路径, 如果路径太长, 可考虑保留路径的前面和后面, 中间部分可适当省略, 显示为...   2. 如截图红色的图标, 如果双击它, 请打开文件比较对话框, 左右侧路径显示当面文件比较视图的左右侧完整路径, 以便用户可以以此为基础, 修改路径或选择其他文件

### 截图

<p align="center">
  <img src="assets/development-history/20261227-155859.png" alt="文件比较视图：绿色框为左右文件名区域、红色框为中间图标" width="900" style="max-width:100%;height:auto;">
</p>
<p align="center"><em>图 33：文件比较视图：绿色框为左右文件名区域、红色框为中间图标</em></p>

### 助手处理

- `FileCompareView::buildUi()` 顶部新增路径栏：左右 `QLabel`（`StyledPanel` 边框）分别显示左右完整路径；`updateHeaderPaths()` 在 `openFiles()`、`openSingleFile()`、`setTexts()`、`saveLeftAs()`、`saveRightAs()` 后刷新；`updatePathLabelElision()` 用 `Qt::ElideMiddle` 保留路径前段与文件名，并在标签 `resizeEvent` 时重算；悬停提示完整路径；单侧为空显示 `(Empty)`；Office 提取文档显示原始文件路径。
- 路径栏中间为 `QToolButton`（`UiIcons::OpenFile` 图标），通过 `eventFilter` 捕获左键双击，发出 `compareFilesRequested(leftPath, rightPath)` 信号。
- `MainWindow::connectView()` 连接该信号，调用 `showFileCompareDialog({leftPath, rightPath})` 打开 Compare Files 对话框并将当前左右完整路径填入对应输入框，便于在此基础上修改路径或重新选择文件。

> **结果**：路径栏显示完整路径并支持中间省略，双击中间图标可带当前左右路径打开 Compare Files 对话框。未编译验证。

---

<a id="s56"></a>

## 56. 版本号升级到 v1.1.0

**时间**：2026-12-27 16:15

### 用户请求

*原始请求*

> 请将软件版本号更新到v1.1.0, 需修改所有的地方, 包括.pro和CMakeLists.txt等

### 助手处理

- `CMakeLists.txt`：`project(DiffScope VERSION 1.1.0 LANGUAGES CXX)`。
- `diffscope.pro`：`DEFINES += QWM_VERSION=\\\"1.1.0\\\"`。
- `src/main.cpp`：`QApplication::setApplicationVersion(QStringLiteral("1.1.0"))`，用于“关于”对话框与复制版本信息。
- 其余检索到的 `1.0.0` 仅存在于历史文档/设计稿与插件接口 ABI 版本，不属于应用版本号，保持不变。

> **结果**：构建配置、程序版本号与关于对话框版本信息统一为 1.1.0。未编译验证。

---

<a id="s57"></a>

## 57. 版本号改由构建系统自动注入

**时间**：2026-12-27 16:30

### 用户请求

*原始请求*

> 我注意到main.cpp里有QApplication::setApplicationVersion(QStringLiteral("1.1.0"));的行, 其中1.1.0可以从.pro或者CMakeLists.txt里的相关变量自动获得吗? 这样的话, 更改版本不用修改.cpp或.h文件.

### 助手处理

- `CMakeLists.txt`：新增 `target_compile_definitions(diffscope PRIVATE "QWM_VERSION=\"${PROJECT_VERSION}\"")`，版本号来自 `project(... VERSION ...)`。
- `diffscope.pro`：新增 `VERSION = 1.1.0`，并改为 `DEFINES += QWM_VERSION=\\\"$$VERSION\\\"`，由 qmake 展开变量注入。
- `src/main.cpp`：顶部增加 `#ifndef QWM_VERSION` 回退定义（`"0.0.0"`），并将版本设置改为 `QApplication::setApplicationVersion(QStringLiteral(QWM_VERSION))`。
- 说明：CMake 与 qmake 两个构建系统彼此独立，升级版本仍需同时修改两处构建文件，但无需再改 `.cpp/.h`。

> **结果**：版本号统一由构建文件注入，后续升级只需修改 `CMakeLists.txt` 与 `diffscope.pro`。未编译验证。

---

<a id="s58"></a>

## 58. 将本轮对话请求与回复归档到开发历史文档

**时间**：2026-12-27 16:53

### 用户请求

*原始请求*

> 请将所有对话的请求和trae的回复, 逐次添加到docs/09-development-history.md 和09-development-history.docx两个开发历史记录文件, 如果请求包含截图, 也要添加进去

### 助手处理

- 在 `docs/assets/development-history/` 归档本轮对话的 6 张原始截图（WinMerge 参考、Compare Files 对话框、Araxis Merge Word/Excel 参考、编译告警、文件比较视图路径栏标注），按时间命名。
- 在 `docs/09-development-history.md` 追加第 44~58 阶段（用户请求原文、截图、助手处理与结果），同步更新头部统计（记录区间、开发阶段、截图素材）、目录与结语。
- 使用 python-docx 在 `docs/09-development-history.docx` 追加对应章节与图片，更新封面副标题、信息表与结语。

> **结果**：两份开发历史文档与本轮对话保持同步，截图已嵌入。

---

<a id="s59"></a>

## 59. PDF 文档文本内容比较支持

**时间**：2026-12-28 14:11

### 用户请求

*原始请求*

> 可以也增加.pdf文档的文本内容比较支持吗?
>
> 请看看是否可以增加.pdf文档的文本内容比较支持?
>
> Continue

### 助手处理

- `OfficeTextExtractor` 新增纯 QtCore 的 PDF 解析与文字提取实现（`extractPdfText`），不依赖任何第三方库：
- 文件结构：`%PDF-` 文件头、`startxref` 定位、经典 xref 表与 PDF 1.5+ xref 流（`/W`、`/Index`、`/Prev`、`/XRefStm` 及 PNG/TIFF 预测器）、对象流 `/Type /ObjStm`、间接 `/Length` 解析；`startxref` 损坏时按 `N G obj` 扫描重建 xref 兜底。
- 流过滤器：`FlateDecode`（zlib 头剥离 + 原始 deflate 回退）、`ASCIIHexDecode`、`ASCII85Decode`、`RunLengthDecode`、`LZWDecode`（EarlyChange）；`inflateRaw` 扩展为支持未知输出大小，并增加 512MB 解压上限保护。
- 字体与编码：`ToUnicode` CMap（codespacerange/bfchar/bfrange，含数组与递增形式）；简单字体固定 1 字节码，支持 `/Encoding` 名称或 Differences 字形名（`uniXXXX`/`uXXXXX`），未映射回退 cp1252/MacRoman/Standard；Type0 字体 2 字节码并读取 `/DescendantFonts` 的 `/W`、`/DW` 宽度。
- 内容流：`Tj`/`TJ`/`'`/`"`、`Td`/`TD`/`Tm`/`T*`/`TL`/`Tf`/`q`/`Q`/`BT`/`ET`，Form XObject `/Do` 递归（深度上限 8），跳过 `BI…ID…EI` 内联图像；按真实字体宽度计算前进宽度，按 y 变化换行、按 x 间距补空格。
- 加密 PDF（`/Encrypt`）返回明确错误 “Encrypted PDF files are not supported.”；纯扫描/图片型 PDF 无文字时提示 “No extractable text found in PDF file…”。
- `OfficeTextExtractor::isOfficeFile` 增加 `.pdf`，`extract` 增加 PDF 分支；`FileCompareView::loadCompareDocument` 通过 `isOfficeFile` 自动把 PDF 作为只读提取文本参与比较，不回写原 PDF。
- `OfficeTextExtractor.h` 同步更新类注释，`FileCompareView.cpp` 更新相关注释。
- 验证方式：本机无 Qt 工具链，未编译；先用 Python 原型（PyMuPDF 生成/对照测试）验证算法，再逐段移植为 C++，对修改后的 C++ 做括号/字符串平衡静态检查，并在本地约 79 个真实 PDF 上抽样测试（中文、表单 XObject、逐字定位、图片型、加密型）。

> **结果**：PDF 文档可作为文本内容参与文件比较（与 Word/Excel/PPT 一致），支持多页文字、压缩/对象流与中文 CMap；不支持加密 PDF，扫描图片型 PDF 会提示无可提取文本。未编译验证。

---

<a id="s60"></a>

## 60. 文本比较视图结果提示与编辑后保持位置

**时间**：2027-01-01 15:33

### 用户请求

*原始请求*

> 文本比较视图, 有几点小的改进建议: 1. 当两个文本文件比较完毕后, 如果没有差异, 显示一个对话框, 如果有差异, 将第1个差异点显示出来(目前版本的实现是显示文件的开头), 2. 在两个文本文件比较视图, 当目前位置不是文件开头, 且用户手动编辑了文件后, 目前的版本会自动刷新文件比较视图变成从显示文件开头, 这样当文件行数很多, 且差异很大时, 如果每次都自动从头来就很麻烦, 希望保持在当前差异位置继续比较,

### 助手处理

- 新增 `FileCompareView::showComparisonResult()`，在 `MainWindow` 的 `openFileCompare()`（左右路径均非空）、`openTextCompare()`、`openWebpages()` 之后调用：无差异时弹出 `QMessageBox::information` 提示 “%1 ↔ %2: file contents are identical”；有差异时调用 `goToFirstDiff()` 定位到第一个差异块。通过 `QTimer::singleShot(0, ...)` 延后到视图显示并完成布局后执行，保证首差异滚动可靠。
- 移除原 `Settings::FirstDiffOnOpen` 选项（涉及 `Settings`、`OptionsDialog` 及文档设置表格），比较完成后统一采用新行为。
- `refresh()` 不再在末尾按设置自动跳首差异；首差异定位由 `showComparisonResult()` 统一处理，刷新、切换差异选项、自动重载等场景不强制跳转。
- 修复手动编辑后视图跳回文件开头的问题：`onPaneTextChanged` 将编辑侧传入 `refreshAfterEdit(leftSide)`；刷新前记录编辑侧光标真实行（按旧显示模型与编辑后窗格文本的公共前缀/后缀及中间编辑区重新映射）、光标相对视口顶部的偏移、另一侧光标真实行；`updateHighlights()` 重建显示模型后，按真实行号映射到新显示行，恢复两侧光标与滚动位置（保持原相对偏移），再以代际标记 `m_viewAnchorGeneration` 配合 `QTimer::singleShot(0, ...)` 在下一轮事件循环校正滚动，避免 `setPlainText` 后布局未完成导致滚动失效。
- `navigateToBlock()`、`applyEdit()`、`refresh()` 递增 `m_viewAnchorGeneration` 以作废尚未执行的延迟滚动回调；“当前差异块”改按编辑侧光标所在显示行定位。
- 同步更新 `docs/03-file-compare.md` 与 `docs/06-ui-settings-plugins.md` 中的行为说明与设置项表格。
- 验证方式：本机无 Qt 工具链，未编译；对修改的 C++ 文件做括号/字符串平衡与关键字检查，并核对调用点及 `firstDiffOnOpen` 遗留引用。

> **结果**：比较完成时无差异会弹框提示、有差异自动定位到第一个差异块；手动编辑后视图保持在当前差异/光标位置继续比较，不再跳回文件开头。未编译验证。

---

<a id="s61"></a>

## 61. 文件夹比较视图返回时保持当前高亮行

**时间**：2027-01-01 16:08

### 用户请求

*原始请求*

> 如截图所示, 在文件夹比较视图, 当前选择的比较文件对是高亮的那一行, 双击打开文件比较视图, 当关闭文件比较视图回到文件夹比较视图时, 经常发现高亮行的位置跟之前不一致(比如高亮的是前面的某行)

### 助手处理

- `FolderCompareView` 新增 `showEvent()` / `hideEvent()`：隐藏（例如双击打开文件比较视图导致标签切换）前记录当前高亮行的相对路径与树控件垂直滚动位置；重新显示时延后到下一轮事件循环，在树中按相对路径找到同一行并恢复 `setCurrentItem` 高亮与滚动位置（滚动条值还原为离开前的值）。
- `onDoubleClicked()` 打开文件前同步记录被双击行的相对路径与当前滚动位置；`currentItemChanged` 在视图可见时持续更新保存的高亮行路径（恢复期间与隐藏期间忽略，避免覆盖）。
- 恢复时跳过过滤隐藏的节点；若目标行的目录父节点被折叠则先展开，保证恢复后高亮行可见。
- 验证方式：本机无 Qt 工具链，未编译；核对修改后的 `FolderCompareView.h/.cpp` 括号/字符串平衡及关键符号调用点。

> **结果**：从文件比较视图关闭并返回文件夹比较视图后，高亮行与滚动位置保持为离开前双击的那一行，不再跳到前面的其他行。未编译验证。

---

<a id="s62"></a>

## 62. 文件夹比较视图多级目录高亮行恢复加固

**时间**：2027-01-01 16:45

### 用户请求

*原始请求*

> 还是没完全对. 如截图所示, 当原来的高亮行在绿色框起来的2行时, 返回后的高亮行不变, 是对的. 但是当原来的高亮行是红色框起来的某行时, 返回后的高亮行就变了, 不再原来的位置了

### 助手处理

- 复查发现：顶层目录 `docs` 下的两行（绿色框）返回后高亮正常，而多级子目录 `src/ui` 下的两行（红色框）返回后高亮会偏移。原实现只在 `showEvent()` 中延后一次 `setCurrentItem()`，若 Qt 在标签激活、焦点恢复或布局完成后再次改动树的当前项，或在此期间触发 `currentItemChanged` 覆盖保存路径，就会把高亮改到别的行；并且 `setCurrentItem()` 后立刻写滚动条，布局未就绪时滚动值会被钳制。
- 新增 `findItemByRelativePath()` 与 `restoreSelectionNow()`：按相对路径查找目标节点，跳过隐藏节点并展开被折叠的父目录，通过 `selectionModel()->setCurrentIndex(index, ClearAndSelect | Rows)` 恢复当前高亮行，再按离开前的滚动条值恢复滚动位置（钳制到当前最大值）。
- `showEvent()` 改为先同步恢复一次，再在事件循环下一轮校正一次；新增 `m_pendingRestore` 恢复期标记：返回本视图后、用户主动操作树之前，若 `currentItemChanged` 被 Qt 激活/焦点恢复改到其他行，不覆盖保存路径并立即还原回原高亮行。
- `FolderCompareView` 重写 `eventFilter()` 并安装在 `m_tree` 及其 `viewport()` 上：用户鼠标按下、按键或滚轮操作树后结束恢复期，之后以用户的新选择为准；`onDoubleClicked()` 与 `hideEvent()` 同步清除该标记。
- 验证方式：本机无 Qt 工具链，未编译；核对修改后的 `FolderCompareView.h` / `FolderCompareView.cpp` 括号/字符串平衡及关键符号调用点。

> **结果**：从文件比较视图关闭并返回文件夹比较视图后，无论原高亮行位于顶层目录还是多级子目录，高亮行与滚动位置都会恢复到离开前的那一行；恢复期内若 Qt 再次改动当前项会被自动纠正，直到用户主动点击、按键或滚轮操作为止。未编译验证。

---

<a id="s63"></a>

## 63. 文本比较视图右侧差异分布条改造为只读彩色横线

**时间**：2027-01-01 17:06

### 用户请求

*原始请求*

> 如截图所示, 请在文本比较视图窗口的最右侧(红色框起来的区域), 显示一些粗些不同的横色的线, 用于表示当前文件有多少个差异点, 横色线的粗细根据差异的大小来定, 当前差异点所在的横线与其他差异点的横线用不同颜色表示. 这些横线只用来显示, 不用支持鼠标点击事件, 请帮我实现它

### 助手处理

- 定位现有 `OverviewBar`（文本比较视图最右侧窄条）原实现按差异块填充矩形色块并支持点击跳转；按需求改造为只读差异横线显示：`paintEvent()` 使用抗锯齿圆头 `QPen` 在窄条内绘制横向彩色线条，每条横线对应一个差异块的位置，保留按差异类型着色（仅左侧 `folderLeftOnly`、仅右侧 `folderRightOnly`、修改 `folderDifferent`、移动 `moved`）。
- 横线粗细按差异块大小决定：取该块 `max(leftCount, rightCount)` 行数，在 `2px`（最小块）到 `12px`（最大块）之间按相对最大差异块线性映射，并受控件高度约束；只有单行差异时使用最细线。
- 新增 `OverviewBar::setCurrentBlock(int)` 与 `m_currentBlock`：当前差异块对应的横线改用 `diffCurrent` 主题色并经饱和度/明度增强，且最后绘制以避免被相邻横线遮挡，从而与其他差异点横线明显区分；主题浅底色统一经 `lineColor()` 提高横线对比度（深色主题提亮，浅色主题增强饱和度并略加深）。
- 移除交互能力：删除 `lineClicked` 信号、`mousePressEvent()`、`lineAt()` 以及手型光标与点击跳转提示，并设置 `Qt::WA_TransparentForMouseEvents`，横线仅用于显示、不响应鼠标点击。
- `FileCompareView` 移除 `m_overview` 的 `lineClicked` 连接；在 `updateHighlights()` 中统一刷新 `m_overview->setBlocks(...)`，在 `updateHighlightSelections()` 中统一同步 `m_overview->setCurrentBlock(m_currentDiffIndex)`，覆盖 `refresh()`、`refreshAfterEdit()`、`applyEdit()`、`navigateToBlock()`、`followCursor` 等所有当前差异变化路径。
- 同步更新 `docs/03-file-compare.md` 中位置窗格条目的说明。
- 验证方式：本机无 Qt 工具链，未编译；检查修改后的 `OverviewBar.h`、`OverviewBar.cpp`、`FileCompareView.cpp` 括号/字符串平衡，确认 `lineClicked` / `mousePressEvent` 无残留，并核对 `setBlocks()` / `setCurrentBlock()` 调用点。

> **结果**：文本比较视图最右侧改为用粗细不同的彩色横线显示各个差异点，差异越大横线越粗，当前差异点所在横线使用不同颜色（并最后绘制避免遮挡）；横线仅用于显示，不再响应鼠标点击。未编译验证。

---

<a id="s64"></a>

## 64. 文本比较视图右侧分布条添加黄色视口位置条

**时间**：2027-01-01 17:58

### 用户请求

*原始请求*

> 上面改动中, 当前视图在整个文件中的位置不明显, 我想改一下, 在最右侧的竖条里, 添加一个黄色背景条显示, 它的高度由当前窗口显示的代码行数与当前文件总行数的比例决定, 你明白我的意思么?

### 助手处理

- 在 `OverviewBar` 新增 `setViewport(int topLine, int visibleLines)` 与 `m_viewTop` / `m_viewLines`：`paintEvent()` 在绘制差异横线之前，先用半透明黄色（`QColor(255, 214, 0, 140)`）填充当前视口背景条，差异横线绘制在黄色条之上。
- 黄色背景条高度按当前窗口可见行数占文件总行数的比例计算，顶部位置按顶部显示行占文件总行数的比例计算，并钳制在控件范围内；最小高度 `4px`，保证短视口下仍可见。
- `FileCompareView` 新增 `updateOverviewViewport()`：以左侧 `DiffPane::firstVisibleLine()` 作为顶部显示行，用 `viewport()` 高度除以字体行距得到可见行数，结合显示行总数调用 `m_overview->setViewport()`。
- 在 `buildUi()` 中为左右窗格垂直滚动条的 `valueChanged` 与 `rangeChanged` 连接刷新回调，并为左右窗格 `viewport()` 安装 `eventFilter`，在 `QEvent::Resize` 时刷新，确保滚动、行过滤或窗口缩放时黄色位置条实时同步。
- `updateHighlights()` 在刷新差异块后同步调用一次 `updateOverviewViewport()`，覆盖重新比较、打开文件与手动编辑等场景。
- 同步更新 `docs/03-file-compare.md` 中位置窗格条目的说明。
- 验证方式：本机无 Qt 工具链，未编译；检查修改后的 `OverviewBar.h`、`OverviewBar.cpp`、`FileCompareView.h`、`FileCompareView.cpp` 括号/字符串平衡，并核对 `setViewport()` / `updateOverviewViewport()` 调用点。

> **结果**：文本比较视图最右侧竖条新增黄色半透明背景条，用于表示当前窗口可见代码在全文中的位置与范围；其高度随可见行数与文件总行数的比例变化，滚动或调整窗口大小时实时更新。未编译验证。

---

## 结语

从项目立项到 v1.1.0，DiffScope 从 61 个文件的基础工程成长为包含文件夹同步方向、差异块高亮、多语言、备份、插件与完整文档的比较/合并工具，并完成了正式更名。更名后陆续补齐了增量比较、匹配范围（Both/Only Left/Only Right/All）、同步拷贝后的等号状态、差异块复制、Windows 图标、工具条状态文字省略、临时文本比较（Compare Text）、行内字符级差异高亮、文件与文件夹选择历史下拉、Samba 共享盘覆盖写入修复、MDI 子视图关闭回退、About 对话框重新设计，以及 WinMerge 风格的 Copy and Advance、文件比较视图手动编辑与未保存提示、文件与文件夹拖放比较、Office 文档（docx/docm/xlsx/xlsm/doc/xls/ppt/pptx）文字提取比较、文件比较视图路径栏与双击重开 Compare Files，并将版本号升级至 1.1.0 且改由构建系统自动注入，并新增 PDF 文档（.pdf）的纯 QtCore 文字提取比较支持，同时改进了文本比较视图的比较结果提示与编辑后位置保持，并修复了从文件比较视图返回文件夹比较视图时高亮行位置漂移的问题，随后又加固了多级子目录行的高亮恢复逻辑（恢复期自动纠正 Qt 的当前项重置，用户主动操作后才以新选择为准），并将文本比较视图最右侧的位置窗格改造为只读差异横线分布条（横线粗细随差异大小变化、当前差异使用不同颜色、不响应鼠标点击），并新增黄色视口位置条（高度按可见行数占文件总行数比例计算，随滚动与窗口大小实时更新）。多数阶段在没有 Qt 工具链的条件下完成静态验证与 Python 模拟，最终由用户在 Qt 6.2+ 环境构建并实测；后续新增改动仍应坚持统一构建与回归测试。
