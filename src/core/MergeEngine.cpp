// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "MergeEngine.h"

namespace qwm {

const MergeEngine::Options& MergeEngine::defaultOptions()
{
    static const Options options;
    return options;
}

namespace {

// base 每一行在另一侧文档中的匹配行号（未匹配为 -1）。
struct Align {
    QVector<int> toOther;

    int at(int baseIndex) const
    {
        if (baseIndex < 0 || baseIndex >= toOther.size())
            return -1;
        return toOther.at(baseIndex);
    }
};

Align buildAlign(const QStringList& base, const QStringList& other,
                 const DiffEngine::Options& options)
{
    const QVector<DiffBlock> blocks = DiffEngine::diffLines(base, other, options);
    Align align;
    align.toOther.fill(-1, base.size());
    for (const DiffBlock& block : blocks) {
        if (!block.equal)
            continue;
        for (int k = 0; k < block.leftCount; ++k)
            align.toOther[block.leftStart + k] = block.rightStart + k;
    }
    return align;
}

bool sameLines(const QString& a, const QString& b, const DiffEngine::Options& options)
{
    return DiffEngine::lineEquals(a, b, options);
}

bool sameSlice(const QStringList& a, int aStart, int aCount,
               const QStringList& b, int bStart, int bCount,
               const DiffEngine::Options& options)
{
    if (aCount != bCount)
        return false;
    for (int k = 0; k < aCount; ++k) {
        if (!sameLines(a.at(aStart + k), b.at(bStart + k), options))
            return false;
    }
    return true;
}

} // namespace

QStringList MergeEngine::conflictMarkerLines(const QStringList& leftLines,
                                             const QStringList& rightLines,
                                             const Options& options)
{
    QStringList out;
    const QString leftLabel = options.markersWithLabels ? options.leftLabel : QString();
    const QString rightLabel = options.markersWithLabels ? options.rightLabel : QString();

    out << QStringLiteral("<<<<<<< ") + leftLabel;
    out << leftLines;
    out << QStringLiteral("=======");
    out << rightLines;
    out << QStringLiteral(">>>>>>> ") + rightLabel;
    return out;
}

MergeEngine::Result MergeEngine::merge3(const QStringList& base,
                                        const QStringList& left,
                                        const QStringList& right,
                                        const QVector<MergeChoice>& choices,
                                        const Options& options)
{
    Result result;

    const DiffEngine::Options& diffOptions = options.diff;
    const Align alignL = buildAlign(base, left, diffOptions);
    const Align alignR = buildAlign(base, right, diffOptions);

    const int baseCount = base.size();
    const int leftCount = left.size();
    const int rightCount = right.size();

    int i = 0;   // base 当前行
    int lp = 0;  // left 当前行
    int rp = 0;  // right 当前行

    auto recordHunk = [&result](MergeHunk::Kind kind, int baseStart, int baseCount,
                                int leftStart, int leftCount,
                                int rightStart, int rightCount,
                                int mergedStart, int mergedCount, int conflictIndex) {
        MergeHunk hunk;
        hunk.kind = kind;
        hunk.baseStart = baseStart;
        hunk.baseCount = baseCount;
        hunk.leftStart = leftStart;
        hunk.leftCount = leftCount;
        hunk.rightStart = rightStart;
        hunk.rightCount = rightCount;
        hunk.mergedStart = mergedStart;
        hunk.mergedCount = mergedCount;
        hunk.conflictIndex = conflictIndex;
        result.hunks.append(hunk);
    };

    // 处理一段区域：base[i, j) 对应 left[ls, le) 与 right[rs, re)。
    auto emitRegion = [&](int regionBaseStart, int regionBaseCount,
                          int ls, int le, int rs, int re) {
        const int lc = le - ls;
        const int rc = re - rs;
        if (regionBaseCount == 0 && lc == 0 && rc == 0)
            return;

        const int mergedStart = result.mergedLines.size();

        // 两侧改动一致 -> 直接采用（含双方同时删除的情形）
        if (sameSlice(left, ls, lc, right, rs, rc, diffOptions)) {
            result.mergedLines << left.mid(ls, lc);
            if (lc > 0) {
                recordHunk(MergeHunk::Kind::SameChange, regionBaseStart, regionBaseCount,
                           ls, lc, rs, rc, mergedStart, lc, -1);
            }
            return;
        }

        // 只有右侧改动 -> 取右侧
        if (sameSlice(left, ls, lc, base, regionBaseStart, regionBaseCount, diffOptions)) {
            result.mergedLines << right.mid(rs, rc);
            recordHunk(MergeHunk::Kind::TakeRight, regionBaseStart, regionBaseCount,
                       ls, lc, rs, rc, mergedStart, rc, -1);
            return;
        }

        // 只有左侧改动 -> 取左侧
        if (sameSlice(right, rs, rc, base, regionBaseStart, regionBaseCount, diffOptions)) {
            result.mergedLines << left.mid(ls, lc);
            recordHunk(MergeHunk::Kind::TakeLeft, regionBaseStart, regionBaseCount,
                       ls, lc, rs, rc, mergedStart, lc, -1);
            return;
        }

        // 真正冲突
        MergeConflict conflict;
        conflict.index = result.conflicts.size();
        conflict.baseStart = regionBaseStart;
        conflict.baseCount = regionBaseCount;
        conflict.leftStart = ls;
        conflict.leftCount = lc;
        conflict.rightStart = rs;
        conflict.rightCount = rc;
        conflict.mergedStart = mergedStart;

        MergeChoice choice = MergeChoice::Unresolved;
        if (conflict.index < choices.size())
            choice = choices.at(conflict.index);
        conflict.choice = choice;

        const QStringList leftSlice = left.mid(ls, lc);
        const QStringList rightSlice = right.mid(rs, rc);

        switch (choice) {
        case MergeChoice::UseLeft:
            result.mergedLines << leftSlice;
            break;
        case MergeChoice::UseRight:
            result.mergedLines << rightSlice;
            break;
        case MergeChoice::UseBoth:
            result.mergedLines << leftSlice << rightSlice;
            break;
        case MergeChoice::Unresolved:
            if (options.useConflictMarkers) {
                result.mergedLines << conflictMarkerLines(leftSlice, rightSlice, options);
            } else {
                // 无标记模式：保留左侧内容，冲突留给 UI 解析
                result.mergedLines << leftSlice;
                ++result.unresolvedCount;
            }
            break;
        }

        conflict.mergedCount = result.mergedLines.size() - mergedStart;
        result.conflicts.append(conflict);
        recordHunk(MergeHunk::Kind::Conflict, regionBaseStart, regionBaseCount,
                   ls, lc, rs, rc, mergedStart, conflict.mergedCount, conflict.index);
    };

    while (i < baseCount) {
        // 当前位置是否三方一致且左右均无待处理插入
        const int li = alignL.at(i);
        const int ri = alignR.at(i);
        const bool stable = li == lp && ri == rp
            && sameLines(left.at(li), base.at(i), diffOptions)
            && sameLines(right.at(ri), base.at(i), diffOptions);

        if (stable) {
            result.mergedLines << base.at(i);
            ++i;
            ++lp;
            ++rp;
            continue;
        }

        // 向后寻找下一个稳定对齐点
        int j = i + 1;
        while (j < baseCount) {
            const int lj = alignL.at(j);
            const int rj = alignR.at(j);
            if (lj >= 0 && rj >= 0
                && sameLines(left.at(lj), base.at(j), diffOptions)
                && sameLines(right.at(rj), base.at(j), diffOptions)) {
                break;
            }
            ++j;
        }

        const int le = (j < baseCount) ? alignL.at(j) : leftCount;
        const int re = (j < baseCount) ? alignR.at(j) : rightCount;
        emitRegion(i, j - i, lp, le, rp, re);

        i = j;
        lp = le;
        rp = re;
    }

    // 收尾：base 结束后两侧仍有插入行
    emitRegion(baseCount, 0, lp, leftCount, rp, rightCount);

    return result;
}

MergeEngine::Result MergeEngine::merge3Text(const QString& base,
                                            const QString& left,
                                            const QString& right,
                                            const QVector<MergeChoice>& choices,
                                            const Options& options)
{
    return merge3(base.split(QLatin1Char('\n')),
                  left.split(QLatin1Char('\n')),
                  right.split(QLatin1Char('\n')),
                  choices, options);
}

DiffType MergeEngine::classify(const QStringList& base,
                               const QStringList& left,
                               const QStringList& right,
                               const DiffEngine::Options& diffOptions)
{
    const bool leftSame = sameSlice(left, 0, left.size(), base, 0, base.size(), diffOptions);
    const bool rightSame = sameSlice(right, 0, right.size(), base, 0, base.size(), diffOptions);

    if (leftSame && rightSame)
        return DiffType::Same;
    if (leftSame != rightSame)
        return DiffType::Different;
    if (sameSlice(left, 0, left.size(), right, 0, right.size(), diffOptions))
        return DiffType::Same;
    return DiffType::Conflict;
}

} // namespace qwm
