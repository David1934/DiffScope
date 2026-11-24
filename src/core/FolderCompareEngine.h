// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "DiffEngine.h"
#include "FileFilter.h"

#include <QDateTime>
#include <QString>
#include <QVector>

#include <functional>

namespace qwm {

enum class CompareMethod {
    Fast,          // 大小 + 修改时间
    SizeOnly,      // 仅大小
    Content,       // 按内容（自动识别二进制/文本）
    ContentText,   // 强制按文本比较
    TimeOnly,      // 仅修改时间
    TimeAndSize,   // 修改时间 + 大小
    Existence      // 仅存在性
};

// 文件匹配方案：Both = 两侧都存在的文件；LeftSide = 仅左侧独有的文件；
// RightSide = 仅右侧独有的文件；All = 两侧全部文件。
// 目录条目始终按其在两侧的存在情况参与过滤，空目录最后统一剪枝。
enum class MatchScope {
    Both,
    LeftSide,
    RightSide,
    All
};

struct FolderCompareOptions {
    bool recursive = true;
    bool includeHidden = false;
    bool followLinks = false;
    bool compareTimestamps = true;
    CompareMethod method = CompareMethod::Fast;
    MatchScope matchScope = MatchScope::Both;
    FileFilter filter;
    QStringList excludedDirectories;
    DiffEngine::Options textOptions;

    // WinMerge Compare>Folder 细项。
    bool stopAfterFirstDiff = false;
    int timestampToleranceSec = 2;
    bool ignoreReparsePoints = true;
    int bigFileThresholdMB = 4;
    int threadCount = 0;                 // 0 = 自动，1 = 单线程
    bool detectRenames = false;
};

struct FolderCompareItem {
    QString relativePath;
    QString leftPath;
    QString middlePath;
    QString rightPath;
    bool isDirectory = false;
    DiffType type = DiffType::None;
    qint64 leftSize = -1;
    qint64 rightSize = -1;
    qint64 middleSize = -1;
    QDateTime leftTime;
    QDateTime rightTime;
    QDateTime middleTime;

    // 重命名检测：非空表示该条目与另一侧的同名条目配对。
    QString renamedFrom;
};

// 进度回调：scanned/total 为已定稿条目数与总条目数；
// 收到 (0, 0) 表示仍在扫描目录、总量未知，UI 可显示忙碌动画。
using FolderProgressCallback = std::function<void(int scanned, int total)>;

// 增量批次回调：每定稿一批条目即投递一次，供 UI 增量刷新树状列表。
using FolderBatchCallback =
    std::function<void(const QVector<FolderCompareItem>& batch)>;

// 文件夹比较引擎（同步执行，UI 可放入工作线程）。
class FolderCompareEngine
{
public:
    static QVector<FolderCompareItem> compare(const QString& leftDir,
                                              const QString& rightDir,
                                              const FolderCompareOptions& options,
                                              bool* aborted = nullptr,
                                              FolderProgressCallback progress = {},
                                              FolderBatchCallback batchReady = {});

    static QVector<FolderCompareItem> compare3(const QString& leftDir,
                                               const QString& middleDir,
                                               const QString& rightDir,
                                               const FolderCompareOptions& options,
                                               bool* aborted = nullptr,
                                               FolderProgressCallback progress = {},
                                               FolderBatchCallback batchReady = {});

    // 单文件/目录比较，供文本视图与文件夹视图共用。
    static DiffType compareFiles(const QString& leftPath,
                                 const QString& rightPath,
                                 const FolderCompareOptions& options);

    static DiffType compareFiles3(const QString& leftPath,
                                  const QString& middlePath,
                                  const QString& rightPath,
                                  const FolderCompareOptions& options);

    // 按内容读取两个文本文件并返回是否相同（用于文件夹视图“按内容比较”）。
    static bool textFilesEqual(const QString& leftPath,
                               const QString& rightPath,
                               const DiffEngine::Options& options);
};

} // namespace qwm
