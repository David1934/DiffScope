// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "FolderCompareEngine.h"
#include "MergeEngine.h"
#include "TextDocument.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QSet>
#include <QStringList>
#include <QtConcurrent/QtConcurrentMap>

#include <utility>

namespace qwm {

namespace {

QString joinPath(const QString& root, const QString& rel)
{
    if (rel.isEmpty())
        return root;
    return root + QLatin1Char('/') + rel;
}

bool hiddenByName(const QString& name)
{
    return name.startsWith(QLatin1Char('.'));
}

bool isExcludedDir(const FolderCompareOptions& options, const QString& name)
{
    for (const QString& excluded : options.excludedDirectories) {
        if (name.compare(excluded, Qt::CaseInsensitive) == 0)
            return true;
    }
    return false;
}

void collectPaths(const QString& root, const QString& relative,
                  const FolderCompareOptions& options,
                  QSet<QString>* out, bool* aborted)
{
    if (aborted && *aborted)
        return;

    QDir dir(joinPath(root, relative));
    if (!dir.exists())
        return;

    QDir::Filters filters = QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot;
    if (options.includeHidden)
        filters |= QDir::Hidden;
    if (!options.followLinks)
        filters |= QDir::NoSymLinks;

    const QFileInfoList entries = dir.entryInfoList(filters, QDir::Name | QDir::IgnoreCase);
    for (const QFileInfo& info : entries) {
        if (aborted && *aborted)
            return;

        const QString name = info.fileName();
        if (!options.includeHidden && hiddenByName(name))
            continue;
        if (options.ignoreReparsePoints && info.isSymLink())
            continue;

        const QString rel = relative.isEmpty() ? name : relative + QLatin1Char('/') + name;

        if (info.isDir()) {
            if (isExcludedDir(options, name))
                continue;
            if (!options.filter.isDirectoryAllowed(name, rel))
                continue;
            out->insert(rel);
            if (options.recursive)
                collectPaths(root, rel, options, out, aborted);
        } else {
            if (!options.filter.isFileAllowed(name, rel))
                continue;
            out->insert(rel);
        }
    }
}

QStringList sortedUnion(const QSet<QString>& left, const QSet<QString>& right)
{
    QSet<QString> all = left;
    all.unite(right);
    QStringList list = all.values();
    list.sort(Qt::CaseInsensitive);
    return list;
}

QStringList sortedUnion3(const QSet<QString>& a, const QSet<QString>& b, const QSet<QString>& c)
{
    QSet<QString> all = a;
    all.unite(b);
    all.unite(c);
    QStringList list = all.values();
    list.sort(Qt::CaseInsensitive);
    return list;
}

bool timesEqual(const QDateTime& left, const QDateTime& right, int toleranceSec)
{
    if (!left.isValid() || !right.isValid())
        return false;
    return qAbs(left.secsTo(right)) <= qMax(0, toleranceSec);
}

QString contentKey(const QString& path, qint64 size)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return QString();
    // 取前 1 MB 计算哈希，兼顾大文件与准确性。
    const QByteArray head = file.read(1024 * 1024);
    const QByteArray digest = QCryptographicHash::hash(head, QCryptographicHash::Sha1);
    return QStringLiteral("%1:%2").arg(size).arg(QString::fromLatin1(digest.toHex()));
}

// 增量回调的批次大小：每定稿这么多条目向 UI 投递一次。
constexpr int kFolderBatchSize = 100;

// 按匹配方案判断条目是否保留：
//   Both      仅两侧都存在的条目；
//   LeftSide  仅左侧独有的条目；
//   RightSide 仅右侧独有的条目；
//   All       两侧全部条目。
bool scopeKeepsItem(const FolderCompareOptions& options, bool hasLeft, bool hasRight)
{
    switch (options.matchScope) {
    case MatchScope::Both:
        return hasLeft && hasRight;
    case MatchScope::LeftSide:
        return hasLeft && !hasRight;
    case MatchScope::RightSide:
        return hasRight && !hasLeft;
    case MatchScope::All:
        break;
    }
    return true;
}

// 剪枝：移除其下不再包含任何保留文件的目录，避免单侧模式下出现空目录。
void pruneEmptyDirectories(QVector<FolderCompareItem>& items)
{
    QSet<QString> keptDirs;
    for (const FolderCompareItem& item : items) {
        if (item.isDirectory)
            continue;
        int slash = item.relativePath.lastIndexOf(QLatin1Char('/'));
        QString parent = slash < 0 ? QString() : item.relativePath.left(slash);
        while (!parent.isEmpty()) {
            if (keptDirs.contains(parent))
                break;   // 该祖先目录已登记，无需继续向上。
            keptDirs.insert(parent);
            slash = parent.lastIndexOf(QLatin1Char('/'));
            parent = slash < 0 ? QString() : parent.left(slash);
        }
    }

    QVector<FolderCompareItem> kept;
    kept.reserve(items.size());
    for (const FolderCompareItem& item : items) {
        if (!item.isDirectory || keptDirs.contains(item.relativePath))
            kept.append(item);
    }
    items = std::move(kept);
}

// 重命名检测：把内容相同、仅名字不同的左右单侧文件配对。
void detectRenames(QVector<FolderCompareItem>& items)
{
    QHash<QString, QVector<int>> rightOnlyByKey;
    for (int i = 0; i < items.size(); ++i) {
        const FolderCompareItem& item = items.at(i);
        if (item.isDirectory || item.type != DiffType::RightOnly || item.rightPath.isEmpty())
            continue;
        const QString key = contentKey(item.rightPath, item.rightSize);
        if (!key.isEmpty())
            rightOnlyByKey[key].append(i);
    }

    for (int i = 0; i < items.size(); ++i) {
        FolderCompareItem& item = items[i];
        if (item.isDirectory || item.type != DiffType::LeftOnly || item.leftPath.isEmpty())
            continue;
        const QString key = contentKey(item.leftPath, item.leftSize);
        if (key.isEmpty())
            continue;
        auto it = rightOnlyByKey.find(key);
        if (it == rightOnlyByKey.end() || it.value().isEmpty())
            continue;
        const int rightIndex = it.value().takeFirst();
        FolderCompareItem& other = items[rightIndex];
        item.type = DiffType::Same;
        item.renamedFrom = other.relativePath;
        other.type = DiffType::Same;
        other.renamedFrom = item.relativePath;
        if (it.value().isEmpty())
            rightOnlyByKey.erase(it);
    }
}

} // namespace

bool FolderCompareEngine::textFilesEqual(const QString& leftPath,
                                         const QString& rightPath,
                                         const DiffEngine::Options& options)
{
    TextDocument left;
    TextDocument right;
    if (!left.load(leftPath) || !right.load(rightPath))
        return false;
    const QVector<DiffBlock> blocks = DiffEngine::diffLines(left.lines(), right.lines(), options);
    return DiffEngine::diffBlockCount(blocks) == 0;
}

DiffType FolderCompareEngine::compareFiles(const QString& leftPath,
                                           const QString& rightPath,
                                           const FolderCompareOptions& options)
{
    const QFileInfo leftInfo(leftPath);
    const QFileInfo rightInfo(rightPath);
    const bool leftExists = leftInfo.exists();
    const bool rightExists = rightInfo.exists();

    if (!leftExists && !rightExists)
        return DiffType::None;
    if (!leftExists)
        return DiffType::RightOnly;
    if (!rightExists)
        return DiffType::LeftOnly;

    if (leftInfo.isDir() != rightInfo.isDir())
        return DiffType::Different;
    if (leftInfo.isDir())
        return DiffType::Same;

    const qint64 leftSize = leftInfo.size();
    const qint64 rightSize = rightInfo.size();
    const bool sizeEqual = (leftSize == rightSize);
    const bool timeEqual = timesEqual(leftInfo.lastModified(), rightInfo.lastModified(),
                                      options.timestampToleranceSec);

    if (options.method == CompareMethod::Existence)
        return DiffType::Same;
    if (options.method == CompareMethod::SizeOnly)
        return sizeEqual ? DiffType::Same : DiffType::Different;
    if (options.method == CompareMethod::TimeOnly)
        return timeEqual ? DiffType::Same : DiffType::Different;
    if (options.method == CompareMethod::TimeAndSize)
        return (sizeEqual && timeEqual) ? DiffType::Same : DiffType::Different;

    // 启用了任何可能改变字节量的忽略项（大小写、空白、空行、行尾符、
    // 末尾换行、注释）时，大小不同并不代表内容不同，必须继续按内容确认；
    // 否则“仅末尾换行不同”会在大小检查处被直接判为不同。
    // 仅检查大小/时间/存在性的模式不读取内容，保持原有快速行为。
    const bool readsContent = options.method == CompareMethod::Fast
        || options.method == CompareMethod::Content
        || options.method == CompareMethod::ContentText;
    const bool textMayNormalize = readsContent
        && (options.textOptions.ignoreCase
            || options.textOptions.whitespace != DiffEngine::Whitespace::Compare
            || options.textOptions.ignoreBlankLines
            || options.textOptions.ignoreEol
            || options.textOptions.ignoreMissingEol
            || options.textOptions.ignoreComments);
    if (!sizeEqual && !textMayNormalize)
        return DiffType::Different;

    if (options.method == CompareMethod::Fast) {
        if (sizeEqual && (!options.compareTimestamps || timeEqual))
            return DiffType::Same;
        // 大小或时间不同，但仍按内容确认一次，避免误报。
    }

    // 超过阈值时不做文本对齐，直接按字节判断，避免占用过多内存。
    const qint64 bigFileLimit = qint64(qMax(0, options.bigFileThresholdMB)) * 1024 * 1024;
    if ((options.method == CompareMethod::ContentText || textMayNormalize)
        && bigFileLimit > 0 && leftSize > bigFileLimit) {
        QFile leftFile(leftPath);
        QFile rightFile(rightPath);
        if (!leftFile.open(QIODevice::ReadOnly) || !rightFile.open(QIODevice::ReadOnly))
            return DiffType::Different;
        return leftFile.readAll() == rightFile.readAll() ? DiffType::Same
                                                         : DiffType::Different;
    }

    QFile leftFile(leftPath);
    QFile rightFile(rightPath);
    if (!leftFile.open(QIODevice::ReadOnly) || !rightFile.open(QIODevice::ReadOnly))
        return DiffType::Different;

    const QByteArray leftData = leftFile.readAll();
    const QByteArray rightData = rightFile.readAll();
    if (leftData == rightData)
        return DiffType::Same;

    const bool binary = TextDocument::looksBinary(leftData)
        || TextDocument::looksBinary(rightData);
    if (options.method == CompareMethod::ContentText || (textMayNormalize && !binary)) {
        const QString leftText =
            TextDocument::decode(leftData, TextDocument::detectEncoding(leftData));
        const QString rightText =
            TextDocument::decode(rightData, TextDocument::detectEncoding(rightData));
        const auto leftLines = TextDocument::splitLines(leftText);
        const auto rightLines = TextDocument::splitLines(rightText);
        const QVector<DiffBlock> blocks =
            DiffEngine::diffLines(leftLines, rightLines, options.textOptions);
        const int blockCount = DiffEngine::diffBlockCount(blocks);
        return blockCount == 0 ? DiffType::Same : DiffType::Different;
    }

    return DiffType::Different;
}

DiffType FolderCompareEngine::compareFiles3(const QString& leftPath,
                                            const QString& middlePath,
                                            const QString& rightPath,
                                            const FolderCompareOptions& options)
{
    const bool leftExists = QFileInfo::exists(leftPath);
    const bool middleExists = QFileInfo::exists(middlePath);
    const bool rightExists = QFileInfo::exists(rightPath);

    const int count = int(leftExists) + int(middleExists) + int(rightExists);
    if (count == 0)
        return DiffType::None;
    if (count == 1) {
        if (leftExists)
            return DiffType::LeftOnly;
        if (middleExists)
            return DiffType::MiddleOnly;
        return DiffType::RightOnly;
    }

    if (count == 2)
        return DiffType::Different;

    const DiffType leftMiddle = compareFiles(leftPath, middlePath, options);
    const DiffType rightMiddle = compareFiles(rightPath, middlePath, options);

    if (leftMiddle == DiffType::Same && rightMiddle == DiffType::Same)
        return DiffType::Same;
    if (leftMiddle == DiffType::Same || rightMiddle == DiffType::Same)
        return DiffType::Different;

    const DiffType leftRight = compareFiles(leftPath, rightPath, options);
    return leftRight == DiffType::Same ? DiffType::Same : DiffType::Conflict;
}

QVector<FolderCompareItem> FolderCompareEngine::compare(const QString& leftDir,
                                                        const QString& rightDir,
                                                        const FolderCompareOptions& options,
                                                        bool* aborted,
                                                        FolderProgressCallback progress,
                                                        FolderBatchCallback batchReady)
{
    QVector<FolderCompareItem> items;

    QSet<QString> leftPaths;
    QSet<QString> rightPaths;
    collectPaths(leftDir, QString(), options, &leftPaths, aborted);
    collectPaths(rightDir, QString(), options, &rightPaths, aborted);
    // 目录扫描阶段总量未知，先通知 UI 进入忙碌状态。
    if (progress)
        progress(0, 0);

    const QStringList all = sortedUnion(leftPaths, rightPaths);
    items.reserve(all.size());

    for (const QString& rel : all) {
        if (aborted && *aborted)
            break;

        FolderCompareItem item;
        item.relativePath = rel;
        item.leftPath = leftPaths.contains(rel) ? joinPath(leftDir, rel) : QString();
        item.rightPath = rightPaths.contains(rel) ? joinPath(rightDir, rel) : QString();

        // 匹配范围过滤：单侧模式下直接跳过另一侧独有的条目（公共文件保留）。
        if (!scopeKeepsItem(options, !item.leftPath.isEmpty(),
                            !item.rightPath.isEmpty()))
            continue;

        const QFileInfo leftInfo(item.leftPath);
        const QFileInfo rightInfo(item.rightPath);
        item.isDirectory = (leftInfo.exists() && leftInfo.isDir())
            || (rightInfo.exists() && rightInfo.isDir());

        item.leftSize = leftInfo.exists() && !leftInfo.isDir() ? leftInfo.size() : -1;
        item.rightSize = rightInfo.exists() && !rightInfo.isDir() ? rightInfo.size() : -1;
        item.leftTime = leftInfo.exists() ? leftInfo.lastModified() : QDateTime();
        item.rightTime = rightInfo.exists() ? rightInfo.lastModified() : QDateTime();

        if (item.isDirectory) {
            if (item.leftPath.isEmpty())
                item.type = DiffType::RightOnly;
            else if (item.rightPath.isEmpty())
                item.type = DiffType::LeftOnly;
            else
                item.type = DiffType::Same;
        } else if (item.leftPath.isEmpty()) {
            item.type = DiffType::RightOnly;
        } else if (item.rightPath.isEmpty()) {
            item.type = DiffType::LeftOnly;
        } else {
            item.type = DiffType::None;   // 稍后比较
        }

        items.append(item);
    }

    // 范围过滤后可能留下不含任何保留文件的空目录，统一剪枝。
    if (options.matchScope != MatchScope::All)
        pruneEmptyDirectories(items);

    const int total = static_cast<int>(items.size());
    int finalized = 0;
    QVector<FolderCompareItem> batch;
    batch.reserve(kFolderBatchSize);
    // 投递单个已定稿条目；攒满一批时统一回调，避免跨线程事件过密。
    auto deliver = [&](const FolderCompareItem& item) {
        batch.append(item);
        ++finalized;
        if (batch.size() >= kFolderBatchSize) {
            if (batchReady)
                batchReady(batch);
            batch.clear();
        }
        if (progress)
            progress(finalized, total);
    };
    auto flushBatch = [&]() {
        if (batchReady && !batch.isEmpty())
            batchReady(batch);
        batch.clear();
    };

    // 目录与单侧条目在构建阶段已定稿，先投递以便 UI 尽早显示。
    for (const FolderCompareItem& item : items) {
        if (item.type != DiffType::None)
            deliver(item);
    }
    flushBatch();

    // 收集需要按内容/时间比较的文件对。
    QVector<int> pending;
    pending.reserve(items.size());
    for (int i = 0; i < items.size(); ++i) {
        if (items.at(i).type == DiffType::None && !items.at(i).isDirectory)
            pending.append(i);
    }

    // 分块处理：每块内部可并行，块结束时全部定稿，再按块投递，
    // 既保留多线程加速，又保证回调期间 QVector 不会被并发改写。
    bool firstDiffHit = false;
    for (int chunkStart = 0; chunkStart < pending.size();
         chunkStart += kFolderBatchSize) {
        if (aborted && *aborted)
            break;

        // 注意必须是可写的 QVector：blockingMap 对 const 容器会以
        // const T& 调用映射函数，与下面的 int& 形参不匹配。
        const qsizetype chunkSize =
            qMin<qsizetype>(kFolderBatchSize, pending.size() - chunkStart);
        QVector<int> chunk(pending.cbegin() + chunkStart,
                           pending.cbegin() + chunkStart + chunkSize);

        if (options.stopAfterFirstDiff) {
            // 首差异即停：顺序比较，遇到不同就保留后续为未比较。
            for (int index : chunk) {
                const FolderCompareItem& item = items.at(index);
                items[index].type = compareFiles(item.leftPath, item.rightPath, options);
                if (items[index].type == DiffType::Different) {
                    firstDiffHit = true;
                    break;
                }
            }
        } else if (options.threadCount != 1 && chunk.size() > 1) {
            // 多线程比较文件对；项目顺序不变，仅并行计算 type。
            // 用 data() 取裸指针，避免工作线程并发调用 QVector::operator[] 触发 detach。
            FolderCompareItem* data = items.data();
            QtConcurrent::blockingMap(chunk, [data, &options](int& index) {
                const FolderCompareItem& item = data[index];
                data[index].type = compareFiles(item.leftPath, item.rightPath, options);
            });
        } else {
            for (int index : chunk) {
                FolderCompareItem& item = items[index];
                item.type = compareFiles(item.leftPath, item.rightPath, options);
            }
        }

        for (int index : chunk) {
            if (items.at(index).type != DiffType::None)
                deliver(items.at(index));
        }
        flushBatch();
        if (firstDiffHit)
            break;
    }

    if (progress)
        progress(finalized, total);

    if (options.detectRenames)
        detectRenames(items);

    return items;
}

QVector<FolderCompareItem> FolderCompareEngine::compare3(const QString& leftDir,
                                                         const QString& middleDir,
                                                         const QString& rightDir,
                                                         const FolderCompareOptions& options,
                                                         bool* aborted,
                                                         FolderProgressCallback progress,
                                                         FolderBatchCallback batchReady)
{
    QVector<FolderCompareItem> items;

    QSet<QString> leftPaths;
    QSet<QString> middlePaths;
    QSet<QString> rightPaths;
    collectPaths(leftDir, QString(), options, &leftPaths, aborted);
    collectPaths(middleDir, QString(), options, &middlePaths, aborted);
    collectPaths(rightDir, QString(), options, &rightPaths, aborted);
    if (progress)
        progress(0, 0);

    const QStringList all = sortedUnion3(leftPaths, middlePaths, rightPaths);
    items.reserve(all.size());

    // 三目录模式下条目在构建循环中即定稿，可直接按批投递。
    const int total = static_cast<int>(all.size());
    int finalized = 0;
    QVector<FolderCompareItem> batch;
    batch.reserve(kFolderBatchSize);

    for (const QString& rel : all) {
        if (aborted && *aborted)
            break;

        FolderCompareItem item;
        item.relativePath = rel;
        item.leftPath = leftPaths.contains(rel) ? joinPath(leftDir, rel) : QString();
        item.middlePath = middlePaths.contains(rel) ? joinPath(middleDir, rel) : QString();
        item.rightPath = rightPaths.contains(rel) ? joinPath(rightDir, rel) : QString();

        const QFileInfo leftInfo(item.leftPath);
        const QFileInfo middleInfo(item.middlePath);
        const QFileInfo rightInfo(item.rightPath);
        item.isDirectory = (leftInfo.exists() && leftInfo.isDir())
            || (middleInfo.exists() && middleInfo.isDir())
            || (rightInfo.exists() && rightInfo.isDir());

        item.leftSize = leftInfo.exists() && !leftInfo.isDir() ? leftInfo.size() : -1;
        item.middleSize = middleInfo.exists() && !middleInfo.isDir() ? middleInfo.size() : -1;
        item.rightSize = rightInfo.exists() && !rightInfo.isDir() ? rightInfo.size() : -1;
        item.leftTime = leftInfo.exists() ? leftInfo.lastModified() : QDateTime();
        item.middleTime = middleInfo.exists() ? middleInfo.lastModified() : QDateTime();
        item.rightTime = rightInfo.exists() ? rightInfo.lastModified() : QDateTime();

        if (item.isDirectory) {
            const int dirCount = int(!item.leftPath.isEmpty())
                + int(!item.middlePath.isEmpty())
                + int(!item.rightPath.isEmpty());
            if (dirCount == 3)
                item.type = DiffType::Same;
            else if (dirCount == 1) {
                if (!item.leftPath.isEmpty())
                    item.type = DiffType::LeftOnly;
                else if (!item.middlePath.isEmpty())
                    item.type = DiffType::MiddleOnly;
                else
                    item.type = DiffType::RightOnly;
            } else {
                item.type = DiffType::Different;
            }
        } else {
            item.type = compareFiles3(item.leftPath, item.middlePath, item.rightPath, options);
        }

        items.append(item);
        batch.append(item);
        ++finalized;
        if (batch.size() >= kFolderBatchSize) {
            if (batchReady)
                batchReady(batch);
            batch.clear();
        }
        if (progress)
            progress(finalized, total);
    }

    if (batchReady && !batch.isEmpty())
        batchReady(batch);
    if (progress)
        progress(finalized, total);

    return items;
}

} // namespace qwm
