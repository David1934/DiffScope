# 04 文件夹比较详细设计

涉及文件：`core/FileFilter.*`、`core/FolderCompareEngine.*`、
`core/ReportWriter.*`、`ui/FolderCompareView.*`。

## 1. 文件过滤器（FileFilter）

### 1.1 语法

与 WinMerge 保持一致的规则前缀：

| 写法 | 含义 |
| --- | --- |
| `f:*.cpp` | 只比较匹配的文件；存在任意 `f:` 包含规则时，其余文件被排除 |
| `f:!*.obj` | 排除匹配的文件 |
| `d:build` | 只进入匹配目录；存在任意 `d:` 包含规则时，其余目录不进入 |
| `d:!.git` | 跳过匹配目录 |
| `f:\!literal.txt` | 反斜杠转义，按字面量匹配 |

规则可用换行或分号分隔。通配符 `*`、`?` 转换为 `QRegularExpression`；
默认不区分大小写，可由 `caseSensitive` 打开。

### 1.2 匹配逻辑

- `isFileAllowed(fileName, relativePath)`：
  - 先应用文件排除规则；
  - 若存在文件包含规则，必须命中至少一条；
  - 无文件规则时放行；
- `isDirectoryAllowed(dirName, relativePath)`：
  - 先应用目录排除规则；
  - 若存在目录包含规则，必须命中；
  - 根目录（空相对路径）不参与匹配。

路径统一使用 `/` 分隔，便于跨平台。

## 2. FolderCompareEngine

### 2.1 选项

```cpp
enum class CompareMethod {
    Fast,           // 大小 +（可选）时间，必要时比内容
    SizeOnly,       // 仅大小
    Content,        // 按字节内容
    ContentText,    // 按文本行
    TimeOnly,       // 仅修改时间
    TimeAndSize,    // 时间 + 大小
    Existence       // 仅检查是否存在
};

// 文件匹配方案（对应对话框 Match files 下拉框）。
enum class MatchScope {
    Both,       // 仅两侧都存在的文件（缺省）
    LeftSide,   // 仅左侧独有的文件
    RightSide,  // 仅右侧独有的文件
    All         // 两侧全部文件
};

struct FolderCompareOptions {
    bool recursive = true;
    bool includeHidden = false;
    bool followLinks = false;
    bool compareTimestamps = true;
    CompareMethod method = CompareMethod::Fast;
    FileFilter filter;
    QStringList excludedDirectories;
    MatchScope matchScope = MatchScope::Both;
    DiffEngine::Options textOptions;

    // 补充选项（Settings::FolderExtraOptions）
    bool stopAfterFirstDiff = false;
    int timestampToleranceSec = 2;
    bool ignoreReparsePoints = true;
    int bigFileThresholdMB = 4;
    int threadCount = 0;      // 0 = 自动，1 = 单线程
    bool detectRenames = false;
};
```

### 2.2 遍历

`collectPaths(root, relativePath, options, out, aborted)` 递归收集相对路径：

- 使用 `QDir::entryInfoList`，按选项过滤隐藏项与符号链接；
- 目录本身也加入集合，保证 UI 能展示“仅左侧存在的目录”；
- `excludedDirectories` 中的目录名直接跳过；
- 每处理一项检查 `aborted`，支持协作取消。

两侧集合的并集排序后逐项比较，生成 `FolderCompareItem`：

```cpp
struct FolderCompareItem {
    QString relativePath, leftPath, middlePath, rightPath;
    bool isDirectory;
    DiffType type;
    qint64 leftSize, rightSize, middleSize;
    QDateTime leftTime, rightTime, middleTime;
};
```

### 2.3 单文件比较

`compareFiles(left, right, options)`：

| 模式 | 判定 |
| --- | --- |
| `Fast` | 大小相同且（`compareTimestamps` 关闭或时间在容差内）→ Same；否则读内容确认 |
| `SizeOnly` | 仅比较大小 |
| `Content` | 读内容；自动识别二进制/文本 |
| `ContentText` | 强制按文本行比较，使用 `DiffEngine::lineEquals` |
| `TimeOnly` | 仅比较修改时间（容差 `timestampToleranceSec`） |
| `TimeAndSize` | 时间与大小都相同才算 Same |
| `Existence` | 只检查两侧是否存在，存在即 Same |

时间比较统一走 `timesEqual()`，允许 `timestampToleranceSec` 秒误差（FAT/exFAT
常见 2 秒粒度）。超过 `bigFileThresholdMB` 的文件在文本模式下回退为字节比较。

启用“忽略大小写/空白/空行/EOL/末尾换行/注释”等文本忽略项后，大小不同也
不再直接判不同：`Fast`/`Content` 会继续读取内容并按文本行确认，因此仅末尾
换行不同、CRLF↔LF 等差异会被判为 `Same`，从而被“仅显示差异”过滤掉。

类型判定顺序：任一侧缺失 → `LeftOnly`/`RightOnly`；内容相同 → `Same`；
否则 → `Different`。目录在两路比较中为 `Same`（仅两侧都存在时）。

### 2.4 三路比较

`compare3(left, middle, right, options, aborted)`：

- 收集三个路径集合的并集；
- 单侧存在 → `LeftOnly` / `MiddleOnly` / `RightOnly`；
- 三侧都存在且为文件：
  - 读取文本（或按内容比较）；
  - 调用 `MergeEngine::classify(base=middle, left, right)` 得到
    `Same / Different / Conflict`；
- 任一侧为目录时按目录规则标记。

引擎不创建线程；UI 通过 `QtConcurrent` 调用。

## 3. FolderCompareView

### 3.0 比较文件夹对话框

`FolderCompareDialog` 在点击“比较文件夹”时弹出，包含：

- 左侧/右侧文件夹输入框与“浏览...”按钮（选择后立即校验目录存在）；
- “包含子目录”复选框；
- “匹配文件”下拉框：`Both`（两侧都有，缺省）/ `Only Left`（仅左侧独有）/
  `Only Right`（仅右侧独有）/ `All`（两侧全部）；不含任何保留文件的
  空目录会被剪枝；
- “排除目录”列表：输入目录名（如 `.git`、`node_modules`）后点“添加”，
  支持用逗号/分号一次输入多个；可多选删除。

点击“比较”后，递归开关、匹配范围与排除列表分别写入设置
`Folder/Recursive`、`Folder/MatchScope`（0/1/2/3）与
`Folder/ExcludedDirectories`，随后交给
`FolderCompareView` 使用。排除项按目录名匹配（不区分大小写），
作用于两侧目录树的任意层级。每次成功发起比较还会把左右目录写入
`Folder/LastLeft`、`Folder/LastRight`，下次打开对话框时自动回填
上一次的文件夹、递归开关、匹配范围与排除列表。

### 3.1 界面

- 顶部工具条（纯图标）：刷新/停止（同一个按钮：空闲显示刷新图标，扫描中显示旋转圆环+停止方块，点击即停止）、复制到右侧、复制到左侧、删除左侧、删除右侧，
  右侧带结果过滤下拉框（全部/仅差异/仅左侧/仅右侧/仅相同）；
- 进度条（目录扫描阶段显示不确定进度，进入逐项比较后显示确定进度）；
- 比较计数标签：扫描中在工具条行尾实时显示“已比较 N 个文件”（不含目录），
  比较结束后隐藏，由摘要标签给出最终汇总；
- 摘要标签：总项数、相同、不同、单侧、冲突；
- 树形表格：名称、状态、左大小、右大小、方向、左修改时间、右修改时间；
  三路模式没有方向列，改为追加中间大小/时间两列。

### 3.2 异步比较

```cpp
m_watcher->setFuture(QtConcurrent::run([=]() {
    return threeWay
        ? FolderCompareEngine::compare3(left, middle, right, options, aborted,
                                        progressCb, batchCb)
        : FolderCompareEngine::compare(left, right, options, aborted,
                                       progressCb, batchCb);
}));
```

- `m_aborted` 是普通 `bool`，作为协作取消标志传给引擎；
- 停止按钮置位标志，等待当前遍历结束后返回部分结果；
- 析构时置位并 `waitForFinished()`，避免线程访问已销毁对象；
- 引擎通过两个 `std::function` 回调上报：
  `progress(scanned, total)` 更新进度条（`(0,0)` 表示目录扫描阶段），
  `batchReady(batch)` 每定稿 100 个条目投递一批；
- 回调在工作线程触发，视图用 `QMetaObject::invokeMethod(..., QueuedConnection)`
  抛回 UI 线程增量追加树节点，无需等全部比较完才看到内容；
- 每轮比较递增 `m_compareRunId`，过期回调按代际编号丢弃；
- `finished` 槽读取 `watcher->result()` 并全量重建树（补全 `UserRole`
  下标、应用结果过滤），增量节点仅用于扫描过程中的即时展示。

### 3.3 树构建

引擎输出扁平列表；视图按 `/` 拆分相对路径：

1. `ensureDirectoryChain(relativePath)` 递归创建父目录节点并缓存到
   `QHash<QString, QTreeWidgetItem*>`；
2. 目录项填充自身节点；文件项挂在父节点下；
3. 节点 `Qt::UserRole` 保存 `m_items` 下标，占位目录节点为 `-1`；
4. 构建期间关闭排序，完成后恢复并按名称升序，并调用 `expandAll()` 展开全部目录；
5. 按 `DiffType` 给状态与大小列设置背景色（`Theme::color`，支持用户覆盖）。

标签标题显示两侧完整路径（`D:\a ↔ D:\b`），标签栏使用
`Qt::ElideLeft`，空间不足时从前面省略为“...”。默认只显示差异
（View → Show Same Files 默认关闭，取 `Folder/ShowSameFiles`）；
勾选后过滤切换为“全部”，并同步保存设置。

### 3.4 同步操作

| 操作 | 细节 |
| --- | --- |
| 复制到右侧 | 源为左侧文件；目标为 `rightRoot/relativePath`；覆盖前删除目标 |
| 复制到左侧 | 对称 |
| 删除左侧/右侧 | 默认 `QFile::moveToTrash`（可关），删除前按备份设置备份；目录 `QDir::removeRecursively()`；删除前确认 |
| 刷新/停止 | 空闲时重新执行目录比较；扫描中点击则停止 |

递归复制 `copyDirectoryContents()` 处理嵌套目录与隐藏文件；
目标目录已存在时按内容合并，而不是整体替换。

### 3.4.1 方向列与同步菜单

双目录模式下，“方向”列（`kSyncColumn = 4`）用图标表示缺省的更新方向：
左 → 右为蓝色箭头，右 → 左为橙色箭头，删除状态为红色叉形，
已同步（两侧内容一致）为绿色等号。

| 情况 | 缺省方向 |
| --- | --- |
| 仅左侧存在 | 左 → 右 |
| 仅右侧存在 | 右 → 左 |
| 两侧修改时间不同 | 较新 → 较旧 |
| 时间相同（或无效）且大小不同 | 较大 → 较小 |
| 相同文件 / 大小时间都相同 | 无图标（无需处理） |

在方向图标上右键弹出同步菜单：

- **Reverse**：反转复制方向并立即刷新图标；若当前处于删除状态，
  则清除手动设置、恢复缺省方向；
- **Delete**：把该条目标记为删除，图标变为红色叉形；
- **Do it now!**：执行当前方向对应的动作——复制（自动创建目标父目录）
  或删除两侧同名文件（删除前确认，并按备份/回收站设置处理）。

用户的手动调整保存在 `QHash<QString, SyncDirection> m_syncOverrides`
（按相对路径），`refresh()` 后仍然有效；重新选择文件夹对时清空。

**拷贝动作不自动刷新**：复制（Do it now! 的复制方向，或右键菜单
Copy to Left/Right，或工具条复制按钮）成功后不触发整树重新比较，
而是把该条目加入运行期集合 `QSet<QString> m_syncedPaths`，方向列图标
直接换成绿色等号（`SyncDirection::Equal`，悬浮提示“已同步”），
等号状态下 Reverse 与 Do it now! 均禁用，Delete 仍可用。
删除动作（Delete both sides / Delete Left / Delete Right）仍会刷新比较，
因为条目存在性已变化。`m_syncedPaths` 仅在当前比较结果内有效，
任何一次重新比较（startCompare）都会清空，以磁盘实际内容为准。

### 3.4.2 并行、分批投递与重命名

- `FolderCompareEngine::compare` 先顺序建立条目（单侧模式下按 `matchScope`
  跳过对侧独有项并剪枝空目录），再收集待比较下标的 `pending`；
- `pending` 按每块 100 项分块：`stopAfterFirstDiff` 时块内顺序比较并在首个
  差异处中断；`threadCount != 1` 且块内多于 1 项时用
  `QtConcurrent::blockingMap` 并行计算，条目顺序不变，工作线程通过
  `items.data()` 写入以避免 `QVector` detach 竞争；
- 每个分块 `blockingMap` 结束（所有工作线程汇合）后才触发回调，保证回调期间
  `QVector` 不会被并发改写；目录与单侧条目在构建阶段即先投递一批；
- `detectRenames` 开启时，对 `LeftOnly`/`RightOnly` 文件按大小 + 前 1MB SHA1
  配对，命中后改为 `Same` 并写 `renamedFrom`，状态列显示 “Renamed: 原名”。

### 3.5 打开文件比较

双击文件行发出：

```cpp
openRequested(leftPath, rightPath);
```

主窗口 `onOpenRequested` 调用 `dispatchPaths`：

- 两侧都是目录 → 新文件夹比较标签；
- 两侧都是可解码图像 → 图像比较；
- 其余 → 文本比较；若一侧缺失则以空内容打开单侧比较。

### 3.6 导出报告

`exportReport(format, path, error)` 把 `FolderCompareItem` 转换为
`CompareItemInfo`，交给 `ReportWriter::save`：

- `ReportOptions` 填入左右/中间根目录、标题与包含规则；
- 支持 Text、CSV、HTML、XML 四种格式；
- 主窗口负责选择格式与路径。

## 4. 报表（ReportWriter）

### 4.1 结构

```cpp
struct CompareItemInfo {
    QString relativePath;
    DiffType type;
    qint64 leftSize, rightSize;
    QDateTime leftTime, rightTime;
    bool isDirectory;
};
```

### 4.2 四种格式

| 格式 | 输出 |
| --- | --- |
| Text | 标题、根目录、逐项对齐的纯文本表格 |
| CSV | 逗号分隔，字段加引号转义，UTF-8 |
| HTML | 自包含样式表，状态着色，适合浏览器查看/打印 |
| XML | `<report><item .../></report>`，便于二次处理 |

`ReportOptions` 可选择包含哪些状态（默认排除相同项）、日期格式与标题。

### 4.3 使用建议

- 大型目录（数万项）生成 HTML 时注意浏览器渲染成本；
- XML/CSV 更适合自动化流水线；
- 报告中相对路径始终使用 `/`，与平台无关。

## 5. 性能与边界

- 默认使用 `Fast` 模式，仅在大小或时间不同时才读取内容，减少 I/O；
- `Content` 模式对大文件会完整读取，建议配合过滤器；
- 目录遍历为单线程；对网络盘/机械盘可将 `searchWindow` 与
  `maxEditDistance` 调低以缩短单文件耗时；
- 取消是协作式的：当前文件比较完成后才生效，不会强行中断 I/O。
