// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "DiffTypes.h"

#include <QPair>
#include <QStringList>
#include <QVector>

namespace qwm {

// Line and word level diff engine.
//
// The engine is stateless and thread-safe.  It implements Myers' O(ND)
// difference algorithm with a memory bounded trace, plus Patience/Histogram
// anchor based variants.  When the edit distance exceeds the configured
// limit (or the configured time budget is exceeded) the engine degrades
// gracefully to a single change block between the common prefix and suffix,
// which keeps the UI responsive for pathological inputs.
class DiffEngine
{
public:
    enum class Whitespace {
        Compare,             // whitespace is significant
        IgnoreAll,           // "a b" == "ab"
        IgnoreChangeAmount,  // "a  b" == "a b", but "ab" != "a b"
        IgnoreLeading,
        IgnoreTrailing
    };

    // 比较算法。None 表示不做对齐（逐行比较），Patience/Histogram 使用
    // 唯一行锚点递归切分，适合大文件与移动较多的代码。
    enum class Algorithm {
        Myers,
        Patience,
        Histogram,
        None
    };

    // 注释风格，用于“忽略注释”选项。
    enum class CommentStyle {
        None,
        Cpp,        // // 与 /* */
        Html,       // <!-- -->
        Hash,       // #（脚本、配置文件）
        Semicolon   // ;（INI 等）
    };

    struct Options {
        bool ignoreCase = false;
        Whitespace whitespace = Whitespace::Compare;
        bool ignoreBlankLines = false;
        bool ignoreEol = true;
        bool wordLevel = true;
        bool charLevel = false;
        int maxEditDistance = 2500;
        int timeBudgetMs = 8000;

        // WinMerge Compare 页补充项。
        bool ignoreNumbers = false;
        bool ignoreComments = false;
        CommentStyle commentStyle = CommentStyle::None;
        bool ignoreMissingEol = false;
        bool ignoreCodepage = true;      // 统一转成 UTF-16 后再比较
        Algorithm algorithm = Algorithm::Myers;
        bool detectMovedBlocks = false;

        bool operator==(const Options& o) const
        {
            return ignoreCase == o.ignoreCase && whitespace == o.whitespace
                && ignoreBlankLines == o.ignoreBlankLines && ignoreEol == o.ignoreEol
                && wordLevel == o.wordLevel && charLevel == o.charLevel
                && ignoreNumbers == o.ignoreNumbers
                && ignoreComments == o.ignoreComments
                && commentStyle == o.commentStyle
                && ignoreMissingEol == o.ignoreMissingEol
                && ignoreCodepage == o.ignoreCodepage
                && algorithm == o.algorithm
                && detectMovedBlocks == o.detectMovedBlocks
                && maxEditDistance == o.maxEditDistance
                && timeBudgetMs == o.timeBudgetMs;
        }

        bool operator!=(const Options& o) const { return !(*this == o); }
    };

    // Computes a complete block list (equal and different blocks) for two
    // documents.  Blocks cover both documents fully and in order.
    static QVector<DiffBlock> diffLines(const QStringList& left,
                                        const QStringList& right,
                                        const Options& options);

    static QVector<DiffBlock> diffLines(const QVector<TextLine>& left,
                                        const QVector<TextLine>& right,
                                        const Options& options);

    // Word / character level diff of a single line pair.  Only changed spans
    // are returned.
    static IntralineDiff diffWords(const QString& left,
                                   const QString& right,
                                   bool ignoreCase,
                                   bool ignoreWhitespace,
                                   bool charLevel = false);

    // Statistics derived from the block list.
    static DiffStats statistics(const QVector<DiffBlock>& blocks,
                                const QVector<TextLine>& left,
                                const QVector<TextLine>& right,
                                const Options& options);

    // Normalizes one line for comparison purposes.
    static QString normalizeLine(const QString& line, const Options& options);

    // True when both lines are considered equal under the given options.
    static bool lineEquals(const QString& left, const QString& right,
                           const Options& options);

    // Block navigation helpers.  Return -1 when there is no (further) diff.
    static int findBlock(const QVector<DiffBlock>& blocks, int line, bool leftSide);
    static int nextDiffBlock(const QVector<DiffBlock>& blocks, int current, int direction);
    static int firstDiffBlock(const QVector<DiffBlock>& blocks);
    static int lastDiffBlock(const QVector<DiffBlock>& blocks);
    static int diffBlockCount(const QVector<DiffBlock>& blocks);

    // Converts a block list to its non-equal blocks only.
    static QVector<DiffBlock> diffBlocksOnly(const QVector<DiffBlock>& blocks);

    // 共用的注释剥离工具，也供文件夹比较/插件复用。
    static QStringList stripComments(const QStringList& lines, CommentStyle style);

private:
    static QStringList keysFor(const QStringList& texts, const Options& options);
    static QVector<DiffBlock> computeBlocks(const QStringList& leftKeys,
                                            const QStringList& rightKeys,
                                            int leftCount,
                                            int rightCount,
                                            const Options& options);
    static void markBlankBlocksEqual(QVector<DiffBlock>& blocks,
                                     const QStringList& left,
                                     const QStringList& right);
    static void markMovedBlocks(QVector<DiffBlock>& blocks,
                                const QStringList& leftKeys,
                                const QStringList& rightKeys);
    static QVector<QPair<int, int>> myers(const QVector<int>& a,
                                          const QVector<int>& b,
                                          int maxEditDistance,
                                          int timeBudgetMs,
                                          bool* ok);
    static QVector<QPair<int, int>> anchorMatches(const QVector<int>& a,
                                                  const QVector<int>& b,
                                                  bool histogram,
                                                  int maxEditDistance,
                                                  int timeBudgetMs,
                                                  bool* ok);
    static QVector<DiffBlock> buildBlocks(int leftCount, int rightCount,
                                          const QVector<QPair<int, int>>& matches);
    static QVector<DiffBlock> pairwiseBlocks(const QVector<int>& a,
                                             const QVector<int>& b);
    static QVector<DiffBlock> fallbackBlocks(const QVector<int>& a,
                                             const QVector<int>& b);
    static QVector<DiffBlock> coalesce(const QVector<DiffBlock>& blocks);
};

} // namespace qwm
