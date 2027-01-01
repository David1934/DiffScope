# 03 文本比较视图详细设计

涉及文件：`ui/DiffPane.*`、`ui/SyntaxHighlighter.*`、`ui/FileCompareView.*`。

## 1. 组件关系

```
FileCompareView (QWidget)
├── QSplitter (Horizontal)
│   ├── DiffPane  (left)
│   └── DiffPane  (right)
└── 使用 core/DiffEngine + TextDocument
```

- `FileCompareView` 持有左右两侧的行模型（`QStringList`）和 `TextDocument`
  （编码、EOL、路径、修改标记）。
- `DiffPane` 是只读编辑器，只负责显示、行号、差异底色与滚动位置；
  不参与 diff 计算。
- `SyntaxHighlighter` 挂在每个 `DiffPane` 的 `QTextDocument` 上。

## 2. DiffPane

### 2.1 行号区

行号区是一个内部 `QWidget`（`LineNumberArea`），绘制委托回 `DiffPane`：

- `updateLineNumberAreaWidth()`：根据最大行号位数计算宽度，调用
  `setViewportMargins()`；
- `updateLineNumberArea()`：在 `updateRequest` 时跟随滚动或局部刷新；
- 绘制时使用 `firstVisibleBlock()` 与 `blockBoundingGeometry()`，
  只绘制可见范围内的行号。

行号按“显示行 → 真实行号”映射绘制（`setDisplayLines()` 保存映射）：
filler 占位行的真实行号为 -1，不绘制行号；无映射时退回显示行号。

关闭行号时，行号区隐藏并把左边距设为 0。

### 2.2 显示行模型（WinMerge 风格对齐）

差异块在显示上占 `max(leftCount, rightCount)` 行。较短一侧补空白
**filler 行**，保证两侧后续内容始终处于同一视觉行：

```
显示行  左侧                右侧
  10    common line        common line
  11    (filler)           #if defined(...)
  12    (filler)           pointCloudPending = false;
  13    (filler)           #endif
  14    next common line   next common line
```

filler 行使用 `Theme::color("diffFiller")` 作为整行底色，并在行号栏留空。
`FileCompareView` 维护 `m_leftDisplayLines/m_rightDisplayLines`、
`m_leftDisplayNumbers/m_rightDisplayNumbers`（-1 表示 filler）以及每个块的
显示起始行 `m_blockDisplayStart`；高亮、导航、滚动同步、行过滤、书签与
概览条全部使用显示行坐标，原始行模型仅用于读写文件与复制合并。

### 2.3 差异着色

`DiffPane` 支持两类高亮，统一合并到 `QTextEdit::ExtraSelection` 列表：

1. **整行高亮**：`DiffLineHighlight{startLine, lineCount, background}`，
   使用 `QTextFormat::FullWidthSelection` 让底色铺满整行；
2. **行内高亮**：`addInlineHighlight(line, spans, color)`，按 `WordSpan`
   把光标移动到对应偏移并选中，使用背景色。

`rebuildExtraSelections()` 每次重建完整列表，避免增量维护带来的状态错乱。
行内高亮先加入，整行高亮后加入；`FullWidthSelection` 只影响背景，不覆盖文字。

**当前差异块高亮**：`FileCompareView` 用 `m_currentDiffIndex` 记录当前差异块
（光标不在差异块内时为 -1）。该块在两侧都用更醒目的
`Theme::color("diffCurrent")` 绘制，其余差异块保持常规的增/删/改底色，filler
行始终为灰色。打开文件时 `m_currentDiffIndex` 为 -1，因此不会出现“第 1 行像
差异”的假高亮；点击差异块、`Next/Previous Difference` 导航都会更新它。

### 2.4 滚动同步

两侧显示行数已经对齐（filler 补齐），因此 `FileCompareView` 直接同步垂直
滚动条数值：

```cpp
connect(m_leftPane->verticalScrollBar(), &QScrollBar::valueChanged, this,
        [this](int value) {
            if (m_syncing) return;
            m_syncing = true;
            m_rightPane->verticalScrollBar()->setValue(value);
            m_syncing = false;
        });
```

`m_syncing` 打断回环。导航/恢复位置时使用 `scrollToLine()`：

```cpp
const int top = static_cast<int>(blockBoundingGeometry(block).top());
verticalScrollBar()->setValue(qBound(0, top, maximum()));
```

`blockBoundingGeometry()` 返回文档坐标，不能叠加 `contentOffset()`
（那是当前滚动偏移，叠加后每次同步都会累积漂移）。行数不同时目标会自然
夹紧到末尾；这是与 WinMerge 相近的行为。

### 2.5 设置项

`setEditorOptions(EditorOptions)` 应用字体、字号、换行、Tab 宽度、行号与
语法高亮开关。字体使用 `QFont::TypeWriter` 提示并开启等宽，保证两栏对齐。

## 3. SyntaxHighlighter

### 3.1 工作方式

`SyntaxHighlighter` 继承 `QSyntaxHighlighter`，每行调用：

```cpp
auto spans = SyntaxManager::tokenizeLine(text, m_language, state);
```

`SyntaxState` 保存跨行状态（块注释、多行字符串）。高亮器维护
`QVector<SyntaxState> m_states`，按块号缓存“进入该行之前”的状态。

### 3.2 样式表

`SyntaxStyle` 共 10 种：正文、注释、字符串、关键字、类型、数字、预处理、
运算符、标签、属性。`rebuildFormats()` 建立 `QTextCharFormat` 数组，
`applySpan()` 只对非空格式调用 `setFormat()`。

### 3.3 缓存失效

连接到 `QTextDocument::contentsChange`：当某行发生变化时，截断该行之后的
状态缓存，让后续行在重新高亮时重新推导。该策略对普通编辑足够，且避免了
每次按键全文件重算。

### 3.4 语言选择

`FileCompareView` 在打开文件时调用 `DiffPane::setLanguageForFile(path)`，
内部由 `SyntaxManager::languageForFile()` 按扩展名映射到 18 种语言之一；
无法识别时使用 `PlainText`，高亮器直接返回。

## 4. FileCompareView

### 4.1 打开与初始化

`openFiles(left, right, error)`：

1. `TextDocument::load` 两侧文件；任一失败返回错误；
2. 任一为二进制 → 报错并建议使用二进制比较；
3. 取 `plainLines()` 作为行模型，重置修改标记；
4. 为两侧设置语法语言；
5. `updatePanesFromModel(true)` 填充文本；
6. `refresh()` 计算块、着色并发出状态消息。

`openSingleFile(path, leftSide, error)` 用于只打开一个文件：加载后把对应一侧标记为
真实文件（保留完整路径与编码），另一侧保持空文档；编辑后可直接“保存”回原文件。

`setTexts(leftText, rightText, names)` 用于无磁盘场景（测试、内存数据、
未来嵌入比较）。该模式下 `m_leftIsFile/m_rightIsFile` 为 false，
保存时必须走“另存为”。

### 4.2 差异计算与着色

`updateHighlights()`：

1. `diffInputLines(side)`：调用 `PluginManager::applyPlugins` 得到参与比较的行
   （插件不得改变行数）；原始行仍用于显示与保存；
2. `DiffEngine::diffLines(leftInput, rightInput, m_options)`；
3. `rebuildDisplayModel()`：按 `max(leftCount, rightCount)` 生成显示行并补齐
   filler，同时记录每个块的显示起始行；
4. `applyDisplayModel()`：显示内容变化时调用 `DiffPane::setDisplayLines()`
   刷新文本与行号映射（保留滚动位置与光标）；
5. 遍历非 equal 块（使用显示坐标）：
   - 左侧 `LeftOnly` → 删除色；`isChange` → 修改色；短边补 filler 色；
   - 右侧 `RightOnly` → 新增色；`isChange` → 修改色；短边补 filler 色；
6. 对 1:1 修改块且 `wordLevel` 开启时：
   - `DiffEngine::diffWords(...)`；
   - 把左右 `WordSpan` 以显示行号传给两个 `DiffPane` 做行内高亮；
7. 应用整行高亮。

颜色通过 `Theme::color(key)` 获取：优先使用选项“颜色”页的用户覆盖值，
否则按亮/暗模式取默认色（新增/删除/修改/行内/移动块/空白）。移动块
（`DiffBlock::moved`）使用独立颜色，便于与普通差异区分。

### 4.3 导航

- `goToNextDiff` / `goToPreviousDiff`：顺序查找下一个/上一个差异块，**不循环**；
  已在最后一个（或第一个）时只发出提示：“Already at the last/first difference.”；
- `goToFirstDiff` / `goToLastDiff`：首/末差异；
- `navigateToBlock(index)`：
  - 记录当前索引；
  - 若差异块**已完整显示**在当前视口内，则不滚动，只切换高亮；
  - 否则两侧 `scrollToLine` 到“块的显示起始行 − 5”，即在上方保留 5 行
    上下文（`kDiffContextLines`），方便对照；
  - 把左侧光标定位到块的显示起始行，并更新当前差异块高亮；
  - 发出“差异 i / n（左侧第 x 行）”状态消息（x 为真实行号）。

导航期间同样用 `m_syncing` 抑制滚动同步回环。

### 4.4 复制/合并

| 操作 | 行为 |
| --- | --- |
| `copyLeftToRight` | 光标所在左侧差异块整体替换右侧对应块 |
| `copyRightToLeft` | 对称 |
| `copyLeftSelectionToRight` | 左侧选中行替换右侧当前差异块；无块时插入到右侧光标行 |
| `copyRightSelectionToLeft` | 对称 |

实现要点：

- 光标显示行通过 `blockIndexForDisplayLine()` 映射到块，再由块的原始
  `leftStart/rightStart` 读写真实行；filler 行不参与复制；
- `replaceRange()` 先删除目标区间再插入，保持行模型一致；
- 编辑后 `applyEdit(side)`：更新对应 `TextDocument`、置修改标记、
  重建两侧显示并重新 diff；
- `modifiedChanged` 通知主窗口刷新标题星号。

### 4.5 保存

- `saveLeft/saveRight`：仅当该侧来自真实文件时可用；
- `saveLeftAs/saveRightAs`：写入指定路径，更新路径与“来自文件”标记；
- 保存前调用 `setPlainLines()` 把 UI 行模型同步回 `TextDocument`；
- 编码与 EOL 由 `TextDocument` 保留；
- 保存前按 `BackupOptions` 调用 `BackupManager::backupFile`（`.bak` 或时间戳
  后缀、可镜像到全局目录），保留原文件时间戳由设置控制；
- 失败通过 `QString* error` 返回，由主窗口弹窗。

### 4.6 查找

`find()` 弹出 `QInputDialog`；`findNext()` 在当前聚焦窗格中查找：

1. 从当前光标向后查找；
2. 未找到则把光标移到文档开头再试一次（环绕）；
3. 仍未找到则状态栏提示“未找到”。

查找使用 `QPlainTextEdit::find()`，区分大小写行为由 Qt 默认（当前实现
不区分大小写选项，后续可在选项中扩展）。

### 4.7 打印

主窗口的打印动作把左侧文本、分隔标题、右侧文本组装为 `QTextDocument`，
通过 `QPrintDialog` 选择打印机后输出。当前打印不包含差异底色，仅文本内容。

### 4.8 辅助功能

| 功能 | 实现 |
| --- | --- |
| 行过滤器 | 顶部 `QLineEdit`；`le:` 前缀按正则，否则按子串；按显示行成对调用 `QTextBlock::setVisible`，filler 行跟随对侧可见性，保持左右对齐 |
| 替换过滤器 | 比较前对输入行依次应用 `General/ReplaceFilters` 中的正则替换，只影响比较、不改原文 |
| 书签 | `QSet<int>` 保存真实行号；绘制与跳转时映射到显示行；F2 切换、Ctrl+F2 下一个、Shift+F2 上一个；`DiffPane` 在行号栏绘制标记 |
| 位置窗格 | `OverviewBar` 在文本比较视图最右侧用粗细随差异块大小变化的彩色横线显示每个差异块，当前差异块使用另一种颜色，并用黄色半透明背景条标出当前视口在全文中的位置（高度按可见行数占文件总行数的比例计算）；仅用于显示，不响应鼠标点击 |
| 外部编辑器 | `Ctrl+E`，把 `ExternalEditor` 中的 `$file` / `$linenum` 替换后启动；Windows 经 `cmd /c` |
| 自动重载 | `QFileSystemWatcher` 监视两侧文件；外部修改且 `AutoReload` 开启时重新加载 |
| 比较结果 | 比较完成后由 `showComparisonResult()` 处理：有差异时跳到第一个差异块，无差异时弹出“内容相同”对话框 |
| 编辑后定位 | 手动编辑触发 `refreshAfterEdit(leftSide)`：按编辑侧真实行号重新映射光标与顶部行，保持当前比较位置不跳回文件开头 |

## 5. 边界与约定

- 文本视图为只读，编辑只能通过“复制差异块/选区”进行，避免两侧行号漂移；
- 插件只影响比较输入，不影响显示/保存的原始行；
- 非常大的文件（数十万行）首次 diff 可能触发 `timeBudgetMs` 降级，
  此时差异块数量会减少，属于预期行为；
- 二进制文件必须走二进制视图，文本视图会拒绝打开。
