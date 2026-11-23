# 模块详细设计：表格 / 图像 / 二进制比较

本篇覆盖三类专用比较视图：

| 模块 | 核心类 | 适用场景 |
| --- | --- | --- |
| 表格比较 | `TableCompareEngine` + `TableCompareView` | CSV / TSV，按行、按单元格对比 |
| 图像比较 | `ImageCanvas` + `ImageCompareView` | PNG / JPG / BMP 等位图，并排 / 叠加 / 差值 / 热区 |
| 二进制比较 | `BinaryCompareView` | 任意二进制，十六进制双栏对比 |

三者都不依赖差异引擎的主流程，仅在结果展示层复用主题配色与导航约定。

---

## 1. 表格比较

### 1.1 数据结构

`TableCompareOptions` 描述解析与比较参数：

| 字段 | 默认值 | 说明 |
| --- | --- | --- |
| `delimiter` | `,` | 列分隔符，TSV 用 `\t` |
| `quote` | `"` | 引号字符，字段内连续两个引号表示字面引号 |
| `hasHeader` | `true` | 首行作为表头，单独比较，不参与行对齐 |
| `ignoreCase` | `false` | 单元格比较时折叠大小写 |
| `ignoreWhitespace` | `true` | 使用 `simplified()` 归一化连续空白 |
| `keyColumn` | `-1` | `>=0` 时按该列键值对齐，`-1` 表示按行序对齐 |

`TableDiffResult` 是一次比较的完整结果：`rows` 为对齐后的行序列；`leftHeader` / `rightHeader`
与 `headerDifferent` 描述表头；`leftRowCount` / `rightRowCount` / `changedRows` /
`leftOnlyRows` / `rightOnlyRows` / `changedCells` 用于摘要与状态栏。
`identical()` 要求表头相同且四类差异计数全为 0。

每个 `TableRowDiff` 保存两侧的 1 基行号（`-1` 表示该侧不存在）、`leftOnly` / `rightOnly` /
`equal` / `header` 标记，以及逐列 `TableCellDiff`（左右原文 + `different`）。
`columnCount()` 取表头与所有行的最大列数，供视图统一列宽。

### 1.2 CSV 解析状态机

`TableCompareEngine::parse` 是单遍字符状态机，状态量为 `inQuotes` / `field` / `row` /
`fieldStarted`：

- 引号内：遇到成对引号写入一个字面引号并跳过第二个；单独引号关闭引用；其余字符原样累积（允许跨行）。
- 引号外：引号开启引用；分隔符结束当前字段；`\n` 结束当前行；`\r` 直接丢弃（兼容 CRLF）；其余字符累积。
- 文本结束后，只要仍有未落盘的字段或行，就补写最后一行，保证没有尾随换行的文件也能正确解析。
- 若结束时仍处于引用状态，通过 `error` 返回"表格内容中存在未闭合的引号"，但已解析的内容仍然保留。

`load` 读取整个文件并按 UTF-8 解码后调用 `parse`；`serialize` 执行反向操作：仅在字段包含
分隔符、引号、`\n` 或 `\r` 时加引号并转义内部引号，行与行使用 `\n` 连接。

### 1.3 行对齐策略

**键列模式（`keyColumn >= 0`）**

1. 先取出表头。
2. 以 `normalizedCell(row[keyColumn])` 为键，构建右侧键到行号的哈希；重复键只保留首次出现。
3. 顺序遍历左侧行：键命中且未被消费则配对为一行，逐列比较；否则标记 `leftOnly`。
4. 遍历右侧剩余行，全部标记 `rightOnly` 追加到尾部。

该模式适合"主键稳定、行序可能变化"的导出表（如数据库导出、配置清单）。

**行序模式（`keyColumn < 0`）**

1. 把每行用 `\x01` 连接成单行键，交给 `DiffEngine::diffLines`，从而复用 Myers 算法与空白/大小写选项。
2. 对 `equal` 块逐行 `fillRow`（仍逐列比较，用于发现被忽略选项下的细微差异）。
3. 对差异块，前 `min(leftCount, rightCount)` 行两两对齐并计入 `changedRows`；多余左侧行标记
   `leftOnly`，多余右侧行标记 `rightOnly`。

行序模式适合日志、清单等顺序敏感的文本表格；即使两行内容部分相同，也会按块内位置配对，
从而让视图左右行号尽量连续。

### 1.4 单元格比较与统计

`normalizedCell` 先按需 `simplified()`，再按需 `toCaseFolded()`；`makeCell` 只在归一化后
不同时置 `different`。`fillRow` 用两行最大列数补齐缺失列为空串，避免列数不一致时越界。
`headersDiffer` 使用同一归一化规则逐列比较表头。

计数规则：`changedRows` 只统计左右都存在但存在差异单元格的行；`changedCells` 统计所有
`different` 的单元格；`leftOnlyRows` / `rightOnlyRows` 统计单侧行。

### 1.5 视图层 TableCompareView

结构为顶部摘要 `QLabel` + `QSplitter` 内两个 `QTableWidget`。

- `openFiles` 读取两侧文本，`loadTexts` 支持直接传入内存文本（供文件夹比较或测试使用）。
- `refresh` 调用 `TableCompareEngine::compareText`，`populateTables` 按 `m_result.rows` 填充：
  行号列为 `leftRow` / `rightRow`（`-1` 显示为空），列名为表头或 `列 N`；
  差异单元格使用主题感知的差异底色，`leftOnly` / `rightOnly` 整行使用单侧底色。
- `syncCurrentCell` 在任一侧 `currentCellChanged` 时同步另一侧的当前单元格，`m_syncing`
  守卫防止信号回环；仅同步行列，不强制滚动，避免用户操作被打断。
- `setOptions` 更新选项后立即 `refresh`。
- 视图顶部提供分隔符 `QLineEdit`、引号 `QLineEdit`、表头 `QCheckBox`、键列
  `QSpinBox`；`applyOptionsFromControls` 写回 `Settings`（`Table/*`）并刷新，
  与选项对话框“表格与二进制”页共享同一份配置。

---

## 2. 图像比较

### 2.1 载入与画布

`ImageCompareView::openFiles` 使用 `QImageReader` 读取两侧文件，任一失败通过 `error`
返回；成功后调用 `ImageCanvas::setImages`。画布使用深灰背景（`#303030`）并设置
`Expanding` 尺寸策略，保证缩放时始终填满可用区域。

### 2.2 四种显示模式

`ImageCanvas::Mode`：

| 模式 | 绘制方式 |
| --- | --- |
| `SideBySide` | 区域左右各半，保持宽高比居中绘制，并标注"左侧/右侧" |
| `Overlay` | 两图叠加，右图以半透明方式覆盖，便于观察整体偏移 |
| `Difference` | 绘制预处理生成的灰度差值图 |
| `Hotspot` | 绘制二值热区图：差异像素为红色，其余为背景色 |

`scaledFit` 使用 `Qt::KeepAspectRatio` + `SmoothTransformation` 适配目标矩形，再按中心点
计算绘制原点，从而在任何窗口尺寸下保持等比且居中。

### 2.3 差值图与差异比例

`rebuildDifference` 是唯一的逐像素计算入口：

1. 两图统一转为 `Format_ARGB32`，取宽高交集（`min(width)` / `min(height)`），交集为空则清空结果。
2. 逐像素计算 R/G/B 三通道绝对差，取 `maxDelta`。
3. 差值图灰度值取 `clamp(maxDelta * 2, 0, 255)`，放大细微差异以便肉眼识别。
4. 热区图：`maxDelta > 8` 判为差异像素，涂红 `(255,60,40)` 并累加计数；否则涂背景色。
5. `m_differenceRatio = different / total`，供状态栏显示差异像素占比。

阈值 8 用于过滤压缩噪声与抗锯齿带来的微小误差；差值图乘 2 是为了让 4 级左右的差异也可见。

### 2.3.1 OCR 文本提取

`ImageCompareView::extractText()` 在 `Image/OcrEnabled` 打开时可用：

1. `QStandardPaths::findExecutable("tesseract")` 定位外部程序，缺失则提示安装；
2. 对两侧图像分别执行 `tesseract <image> stdout`，捕获标准输出；
3. 用 `DiffEngine::diffLines` 统计差异行数；
4. 在 `QDialog` 中左右并列 `QPlainTextEdit` 展示识别文本，并显示差异统计。

OCR 不在主比较流程内，仅用于辅助核对图片中的文字。

### 2.4 缩放与交互

- 画布支持滚轮缩放：每次按固定步进调整，范围 `0.1 ~ 8.0`，变化后发 `zoomChanged`。
- `ImageCompareView` 顶部提供模式下拉框、缩放滑块（10%–400%）与重置按钮；
  滑块与画布通过 `zoomChanged` + `QSignalBlocker` 双向同步，避免递归触发。
- `updateStatus` 汇总两图尺寸、当前模式、缩放百分比与差异像素比例，通过 `statusMessage`
  发给主窗口状态栏。

---

## 3. 二进制比较

### 3.1 十六进制行格式

`BinaryCompareView` 默认每行 16 字节，可在 8/16/24/32/48/64 之间切换
（`Binary/BytesPerRow`），`hexLine` 生成如下格式：

```
00000000  4D 5A 90 00 03 00 00 00  04 00 00 00 FF FF 00 00  |MZ..............|
```

- 偏移量：默认 8 位大写十六进制零填充，可切换为十进制（`Binary/OffsetRadix`）。
- 十六进制区：每字节两位大写十六进制加一个空格；超过 8 字节时在中点额外插入一个空格分组。
- 超出数据长度的位置用两个空格占位，保持列对齐。
- ASCII 区：可打印字符（`0x20 ~ 0x7E`）原样显示，其余显示 `.`，并用 `|...|` 包裹。
- `Binary/BigEndianWords` 开启且每行字节数为偶数时，按 16 位字交换相邻字节显示，
  偏移保持不变。

### 3.2 差异判定与统计

- `rowsDiffer`：逐字节比较同一偏移的每行字节数个位置；任一侧"有无"不一致或字节不同即视为差异行。
- `countDifferentBytes`：按两侧最大长度逐字节比较，任一侧缺失或值不同都计入差异字节数，
  用于状态栏展示。
- `populate` 按 `max(size)/bytesPerRow` 向上取整生成行集，左右文本框内容一致，保证行号一一对应。
- `m_diffRows` 记录差异行索引；`updateHighlights` 通过 `QTextEdit::ExtraSelection` 给差异行
  加整行底色，当前导航行使用更醒目的强调色。

### 3.3 导航与滚动同步

- `goToNextDiff` / `goToPreviousDiff` 在 `m_diffRows` 上移动 `m_currentRow`，调用 `navigate`
  将两侧光标定位到对应行并 `centerCursor()`。
- 两侧 `verticalScrollBar()->valueChanged` 相互联动，`m_syncing` 守卫避免回环；
  由于行内容一一对应，直接同步滚动值即可保持对齐。
- `refresh` 重新读取两侧文件并重建行集、差异行与高亮。

---

## 4. 边界与复杂度

| 项目 | 复杂度 / 限制 | 说明 |
| --- | --- | --- |
| CSV 解析 | O(n)，n 为字符数 | 单遍状态机，支持跨行字段 |
| 表格对齐（行序） | O(ND)，复用 Myers | 受 `DiffEngine::Options` 的编辑距离与时间预算约束 |
| 表格对齐（键列） | O(rows) 期望 | 哈希查找，重复键保留首个 |
| 图像差值 | O(w×h) | 宽高取交集；大图首次切换模式时有一次性计算成本 |
| 十六进制构建 | O(bytes) | 每行格式化 8–64 字节，超长文件建议先确认再打开 |

约定：

- 表格比较不做类型推断，所有单元格按字符串处理；数值排序/统计不属于本模块职责。
- 图像比较不做像素级"忽略区域"配置；如需忽略边缘噪声，可通过调整热区阈值实现。
- 二进制比较只读展示，不提供编辑与保存；需要修改请使用外部十六进制编辑器。
