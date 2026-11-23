# 02 比较内核详细设计

本文覆盖 `DiffTypes.h`、`DiffEngine`、`TextDocument`、`MergeEngine`、`PatchEngine`
的数据结构与算法。所有类型位于命名空间 `qwm`。

## 1. 基础类型（DiffTypes.h）

### 1.1 DiffType

```cpp
enum class DiffType {
    None, Same, Different, LeftOnly, RightOnly, MiddleOnly, Conflict
};
```

用于文件夹/表格/报表的统一状态。`diffTypeName()` 返回可读名称。

### 1.2 TextLine 与 EOL

`TextLine` 保存一行正文和它自己的行尾符（`"\n"`、`"\r\n"`、`"\r"` 或空）。
保留逐行 EOL 使得：

- 比较时可按选项忽略/区分行尾差异；
- 保存时能原样写回，除非用户显式转换；
- 合并结果可沿用 base/左侧的换行风格。

`EolStyle` 与 `TextEncoding` 是文件级汇总信息，供状态栏、保存对话框使用。

### 1.3 DiffBlock 不变量

`DiffBlock` 描述对齐后的连续区域：

```cpp
struct DiffBlock {
    int leftStart, leftCount, rightStart, rightCount;
    bool equal;
    int leftEnd()  const;
    int rightEnd() const;
    bool isChange()   const; // 两侧都有行且不相等
    bool isLeftOnly() const; // 仅左侧有行
    bool isRightOnly()const; // 仅右侧有行
};
```

`DiffEngine::diffLines` 返回的块序列满足：

1. 第一块 `leftStart == 0 && rightStart == 0`；
2. 相邻块首尾相接：`block[i].leftEnd() == block[i+1].leftStart`，
   右侧同理；
3. 最后一块结束于两侧行数；
4. 未变化区域也作为 `equal = true` 的块输出。

这样 UI 可以直接用块索引做导航和着色，无需再次对齐。

### 1.4 行内差异

`WordSpan{offset,length}` 是 UTF-16 偏移；`IntralineDiff` 分别保存左右行需要
着色的片段。偏移只对“修改”行有效，插入/删除行不做行内比较。

### 1.5 统计

`DiffStats` 汇总相同行、修改行、单侧行与差异块数量。`identical()` 用于快速判断。

## 2. DiffEngine

### 2.1 选项

```cpp
enum class Algorithm { Myers, Patience, Histogram, None };
enum class CommentStyle { None, Cpp, Html, Hash, Semicolon };

struct Options {
    bool ignoreCase;
    Whitespace whitespace;      // Compare / IgnoreAll / IgnoreChangeAmount /
                                // IgnoreLeading / IgnoreTrailing
    bool ignoreBlankLines;
    bool ignoreEol;             // 默认 true
    bool ignoreNumbers;         // 数字串归一化为 0
    bool ignoreComments;        // 按 commentStyle 剥离注释
    CommentStyle commentStyle;  // Cpp / Html / Hash / Semicolon
    bool ignoreMissingEol;      // 忽略最后一行缺少 EOL
    bool ignoreCodepage;        // Unicode/编码差异不视为差异
    bool wordLevel;             // 是否计算行内差异
    bool charLevel;             // 行内按字符而不是按词
    Algorithm algorithm;        // 默认 Myers
    bool detectMovedBlocks;     // 移动块检测
    int maxEditDistance;        // 默认 2500
    int timeBudgetMs;           // 默认 8000
};
```

`normalizeLine()` 是所有比较的统一入口：

- `ignoreCase` → `toCaseFolded()`；
- `IgnoreAll` → 删除全部空白；
- `IgnoreChangeAmount` → 连续空白折叠为一个空格；
- `IgnoreLeading` / `IgnoreTrailing` → 去除行首/行尾空白；
- `ignoreNumbers` → 连续数字替换为单个 `0`；
- `ignoreEol` 在行级比较时由 `lineEquals` 忽略 `TextLine::eol`；
- `ignoreMissingEol` 在最后一行缺少 EOL 时按空 EOL 处理。

`ignoreBlankLines` 由 `markBlankBlocksEqual()` 在块生成后处理：两侧都为空白的
删除/插入块被标记为相等。

`stripComments()` 是跨行状态机，在 `keysFor()` 之前调用：Cpp 处理 `//`、`/* */`
并跳过字符串字面量；Html 处理 `<!-- -->`；Hash 处理 `#`；Semicolon 处理 `;`。

### 2.2 行级算法

`computeBlocks()` 按 `Algorithm` 分派：

| 算法 | 实现 |
| --- | --- |
| `Myers` | 对 key 序列做 Myers O(ND) 差分，受编辑距离与时间预算限制 |
| `Patience` | 取两侧各出现一次的行作为锚点，按另一侧位置求 LIS，递归处理区间 |
| `Histogram` | 选出现次数最少的公共行作为锚点递归，退化时回退 Myers |
| `None` | 逐行按位置配对，不做移位对齐 |

公共流程：

1. 对两侧每行调用 `keysFor`（剥注释 + `normalizeLine`）得到 key；
2. `canonicalIds()` 把字符串 key 映射为整数，减少比较开销；左右两侧共用
   同一张 `QHash<QString,int>`，保证相同文本在两侧得到相同 ID（否则 Myers
   会把完全不同的行误判为相等）；
3. `myers()` / `anchorMatches()` / `pairwiseBlocks()` 产生匹配；
4. 得到匹配点后 `buildBlocks()` 生成完整块序列；
5. `coalesce()` 合并相邻同类型块，保证块序列紧凑。

`detectMovedBlocks` 开启时，`markMovedBlocks()` 对左右单侧块按内容签名配对，
配对成功的签名相同、`movedGroup` 相同的块标记 `moved=true`，视图用独立颜色绘制。

### 2.3 降级策略

当编辑距离超过限制或时间预算耗尽时：

- `fallbackBlocks()` 只保留公共前缀和公共后缀，中间整体作为一个修改块；
- 这样可保证 UI 在极端输入（例如两个完全不同的数万行文件）下仍可响应；
- 结果仍然满足块序列不变量，只是差异粒度变粗。

### 2.4 行内（词/字符）差异

`diffWords(left, right, ignoreCase, ignoreWhitespace, charLevel)`：

- `charLevel == false`：按“词”切分（字母数字串、单个符号、空白段）；
- `charLevel == true`：按 UTF-16 代码单元切分；
- 先做公共前缀/后缀裁剪，再对中间区域做 LCS；
- 仅返回需要着色的片段（左右各一组），空片段表示该侧无变化。

### 2.5 导航与统计

| API | 行为 |
| --- | --- |
| `findBlock(blocks, line, leftSide)` | 返回包含该行的块；不包含时返回最近块 |
| `nextDiffBlock(blocks, current, dir)` | 循环查找下一个/上一个非 equal 块 |
| `firstDiffBlock` / `lastDiffBlock` | 首个/末个差异块 |
| `diffBlockCount` | 非 equal 块数量 |
| `diffBlocksOnly` | 过滤出差异块 |
| `statistics` | 根据块与两侧文本累计行数 |

行内比较只在 `wordLevel == true` 且块为 1:1 修改时由 UI 调用，避免无谓开销。

## 3. TextDocument

职责：把磁盘文件变成可比较的行模型，并能安全写回。

### 3.1 读取

`load(path, error)`：

1. `QFile` 读取全部字节；
2. `looksBinary(data)`：出现 NUL 或不可打印字节比例过高则判为二进制；
3. `detectEncoding(data, &hasBom)`：BOM → UTF-8/16/32；否则尝试严格 UTF-8，
   失败则回退 `Latin1`/系统编码；
4. `decode()` 得到 `QString`；
5. `splitLines(text, &eol, &mixed)` 生成 `QVector<TextLine>`，同时统计主导 EOL。

`loadFromText(text, displayName)` 用于三路合并、单侧打开等无磁盘场景。

### 3.2 保存

`save()` 使用 `QSaveFile`：

1. 依据 `m_encoding` 与 `m_hasBom` 调用 `encode()`；
2. `joinLines(m_lines, forcedEol)` 逐行写回原始 EOL；
3. `commit()` 原子替换目标文件。

`setPlainLines(QStringList)` 会重建 `TextLine` 列表（除最后一行外都带 `"\n"`），
供 UI 在复制/合并后更新模型。

### 3.3 换行与编码辅助

- `splitLines` 能识别 `\r\n`、`\n`、`\r`，并报告是否混合；
- `joinLines(lines, forcedEol)`：`forcedEol` 非空时统一使用该 EOL；
- `looksBinary` / `detectEncoding` / `decode` / `encode` 均为静态，可独立测试。

## 4. MergeEngine

### 4.1 输入输出

```cpp
struct Options {
    DiffEngine::Options diff;
    QString leftLabel, rightLabel;
    bool useConflictMarkers; // 未解决冲突是否写 <<<<<<< / ======= / >>>>>>>
    bool markersWithLabels;
};
struct Result {
    QStringList mergedLines;
    QVector<MergeHunk> hunks;
    QVector<MergeConflict> conflicts;
    int unresolvedCount;
};
```

`MergeChoice`：`Unresolved`、`UseLeft`、`UseRight`、`UseBoth`。

### 4.2 算法

1. 计算 `base→left`、`base→right` 的行级对齐，得到 base 每一行在两边的映射；
2. 以 base 坐标线性扫描：
   - 三方一致 → 输出 base 行（`MergeHunk::Equal`）；
   - 仅左侧改动 → 输出左侧（`TakeLeft`）；
   - 仅右侧改动 → 输出右侧（`TakeRight`）；
   - 两侧改动相同 → 输出任一（`SameChange`）；
   - 两侧改动不同 → 输出一个 `MergeConflict`，记录三方坐标；
3. 冲突按选择输出：
   - `UseLeft` / `UseRight` / `UseBoth`；
   - `Unresolved` 且 `useConflictMarkers == true` → 写冲突标记；
   - `Unresolved` 且无标记 → 保留左侧并增加 `unresolvedCount`。

`MergeConflict::mergedStart/mergedCount` 记录该冲突在合并结果中的范围，
`MergeHunk` 记录所有区间，供三栏视图着色与导航。

### 4.3 冲突标记

`conflictMarkerLines(left, right, options)` 生成：

```
<<<<<<< LEFT
...左侧内容...
=======
...右侧内容...
>>>>>>> RIGHT
```

标签可通过 `Options::leftLabel/rightLabel` 定制。

### 4.4 三路分类

`classify(base, left, right, diffOptions)` 返回 `DiffType`：

- 三方相同 → `Same`；
- 仅左侧改 → `LeftOnly`；
- 仅右侧改 → `RightOnly`；
- 两侧改且相同 → `Different`（内容已变化但无冲突）；
- 两侧改且不同 → `Conflict`。

供文件夹三路比较与报表使用。

## 5. PatchEngine

### 5.1 生成

`makePatch(oldLines, newLines, oldName, newName, diffOptions, options)`：

1. 用 `DiffEngine::diffLines` 得到块；
2. 以 `contextLines`（默认 3）扩展每个差异块；
3. 生成 Unified（`@@ -a,b +c,d @@`）或 Normal（`a,d c...`）文本；
4. `includeFileHeaders` 控制是否输出 `---` / `+++`。

`makePatchFromText` 是字符串便捷入口。

### 5.2 解析

`parse(patchText, error)` 支持一个或多个文件段：

- 识别 `---` / `+++` 文件名；
- 识别 `@@ -old +new @@` 或 Normal 的 `a,d c` 命令；
- 逐行归类 `Context`、`Addition`、`Deletion`。

解析失败时返回空列表并写入 `error`。

### 5.3 应用

`apply(input, patch, output, error, applyOptions)`：

- `ignoreWhitespace`：上下文匹配时规范化空白；
- `fuzz`：允许忽略首/尾若干行上下文；
- `searchWindow`：当 hunk 位置偏移时，在窗口内搜索最佳匹配；
- 失败返回 `false`，`output` 不保证完整。

`applyToFile(path, patchText, error, createBackup)` 读取文件、应用并保存，
默认生成 `.orig` 备份。

## 6. 复杂度与边界

| 场景 | 复杂度 | 备注 |
| --- | --- | --- |
| 行级 diff | 平均 O((N+M)·D)，最坏 O((N+M)·min(N,M)) | D 为编辑距离，受 `maxEditDistance` 限制 |
| 行内 diff | O(词数²)，先裁剪公共前后缀 | 只在 1:1 修改行调用 |
| 空白规范化 | O(行长) | 每行一次 |
| 三路合并 | 两次行级 diff + 线性扫描 | 冲突区域不重复比较 |
| 补丁应用 | O(hunk 数 × 搜索窗口) | 偏移容忍有限 |

大文件建议：提高 `maxEditDistance` 前先确认 UI 可接受的最长卡顿时间；
`timeBudgetMs` 到达后会自动降级而不是报错。
