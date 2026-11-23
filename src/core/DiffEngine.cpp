// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "DiffEngine.h"

#include <QElapsedTimer>
#include <QHash>

#include <algorithm>
#include <climits>
#include <functional>

namespace qwm {
namespace {

inline bool isCjk(QChar c)
{
    const ushort u = c.unicode();
    return (u >= 0x2E80 && u <= 0x9FFF)
        || (u >= 0xAC00 && u <= 0xD7AF)
        || (u >= 0xF900 && u <= 0xFAFF);
}

inline bool isWordChar(QChar c)
{
    return c.isLetterOrNumber() || c == QLatin1Char('_');
}

QString removeAllWhitespace(const QString& s)
{
    QString out;
    out.reserve(s.size());
    for (const QChar c : s) {
        if (!c.isSpace())
            out.append(c);
    }
    return out;
}

QString collapseWhitespace(const QString& s)
{
    QString out;
    out.reserve(s.size());
    bool pendingSpace = false;
    for (const QChar c : s) {
        if (c.isSpace()) {
            pendingSpace = !out.isEmpty();
        } else {
            if (pendingSpace) {
                out.append(QLatin1Char(' '));
                pendingSpace = false;
            }
            out.append(c);
        }
    }
    return out;
}

QString trimLeading(const QString& s)
{
    int i = 0;
    while (i < s.size() && s.at(i).isSpace())
        ++i;
    return s.mid(i);
}

QString trimTrailing(const QString& s)
{
    int i = s.size();
    while (i > 0 && s.at(i - 1).isSpace())
        --i;
    return s.left(i);
}

struct TokenInfo {
    int start = 0;
    int length = 0;
    bool whitespace = false;
    QString key;
};

// 把行文本映射为整数 ID。左右两侧必须共用同一个 map，否则同一文本在
// 两侧会得到不同的 ID，Myers 会把完全不同的行误判为“相等”。
QVector<int> canonicalIds(const QStringList& keys, QHash<QString, int>& map)
{
    QVector<int> ids;
    ids.reserve(keys.size());
    for (const QString& key : keys) {
        auto it = map.find(key);
        if (it == map.end())
            it = map.insert(key, map.size());
        ids.append(it.value());
    }
    return ids;
}

QVector<TokenInfo> tokenize(const QString& text, bool ignoreCase,
                            bool ignoreWhitespace, bool charLevel)
{
    QVector<TokenInfo> tokens;
    const int n = text.size();
    int i = 0;

    const auto addToken = [&](int start, int len) {
        TokenInfo t;
        t.start = start;
        t.length = len;
        const QString raw = text.mid(start, len);
        t.whitespace = raw.trimmed().isEmpty();
        if (t.whitespace && ignoreWhitespace)
            t.key = QString();
        else
            t.key = ignoreCase ? raw.toCaseFolded() : raw;
        tokens.append(t);
    };

    while (i < n) {
        const QChar c = text.at(i);
        if (c.isSpace()) {
            int j = i + 1;
            while (j < n && text.at(j).isSpace())
                ++j;
            addToken(i, j - i);
            i = j;
        } else if (charLevel || isCjk(c)) {
            addToken(i, 1);
            ++i;
        } else if (isWordChar(c)) {
            int j = i + 1;
            while (j < n && isWordChar(text.at(j)) && !isCjk(text.at(j)))
                ++j;
            addToken(i, j - i);
            i = j;
        } else {
            addToken(i, 1);
            ++i;
        }
    }
    return tokens;
}

} // namespace

QVector<DiffBlock> DiffEngine::computeBlocks(const QStringList& leftKeys,
                                             const QStringList& rightKeys,
                                             int leftCount,
                                             int rightCount,
                                             const Options& options)
{
    QHash<QString, int> idMap;
    idMap.reserve(leftKeys.size() + rightKeys.size());
    const QVector<int> a = canonicalIds(leftKeys, idMap);
    const QVector<int> b = canonicalIds(rightKeys, idMap);

    if (options.algorithm == Algorithm::None)
        return pairwiseBlocks(a, b);

    bool ok = true;
    QVector<QPair<int, int>> matches;
    if (options.algorithm == Algorithm::Patience
        || options.algorithm == Algorithm::Histogram) {
        matches = anchorMatches(a, b, options.algorithm == Algorithm::Histogram,
                                options.maxEditDistance, options.timeBudgetMs, &ok);
    } else {
        matches = myers(a, b, options.maxEditDistance, options.timeBudgetMs, &ok);
    }
    if (ok)
        return buildBlocks(leftCount, rightCount, matches);
    return fallbackBlocks(a, b);
}

// 逐行比较（不做对齐），对应 WinMerge 的 “None” 算法。
QVector<DiffBlock> DiffEngine::pairwiseBlocks(const QVector<int>& a,
                                              const QVector<int>& b)
{
    const int count = qMax(a.size(), b.size());
    QVector<DiffBlock> blocks;
    blocks.reserve(count);
    for (int i = 0; i < count; ++i) {
        const bool hasLeft = i < a.size();
        const bool hasRight = i < b.size();
        DiffBlock block;
        block.leftStart = i;
        block.leftCount = hasLeft ? 1 : 0;
        block.rightStart = i;
        block.rightCount = hasRight ? 1 : 0;
        block.equal = hasLeft && hasRight && a.at(i) == b.at(i);
        blocks.append(block);
    }
    // 逐行模式保持每行独立，避免把相邻的不同行/单侧行合并后丢失行对齐。
    return blocks;
}

// Patience / Histogram：用唯一（或低频）行作为锚点递归切分。
QVector<QPair<int, int>> DiffEngine::anchorMatches(const QVector<int>& a,
                                                   const QVector<int>& b,
                                                   bool histogram,
                                                   int maxEditDistance,
                                                   int timeBudgetMs,
                                                   bool* ok)
{
    QVector<QPair<int, int>> matches;
    bool budgetExceeded = false;
    QElapsedTimer timer;
    timer.start();

    std::function<void(int, int, int, int)> recurse =
        [&](int a0, int a1, int b0, int b1) {
            if (budgetExceeded)
                return;
            if (timer.elapsed() > timeBudgetMs) {
                budgetExceeded = true;
                return;
            }

            while (a0 < a1 && b0 < b1 && a.at(a0) == b.at(b0)) {
                matches.append(qMakePair(a0, b0));
                ++a0;
                ++b0;
            }

            int suffix = 0;
            while (a1 - suffix > a0 && b1 - suffix > b0
                   && a.at(a1 - 1 - suffix) == b.at(b1 - 1 - suffix)) {
                ++suffix;
            }
            const int aEnd = a1 - suffix;
            const int bEnd = b1 - suffix;

            if (a0 < aEnd && b0 < bEnd) {
                QHash<int, int> countA;
                QHash<int, int> countB;
                for (int i = a0; i < aEnd; ++i)
                    ++countA[a.at(i)];
                for (int j = b0; j < bEnd; ++j)
                    ++countB[b.at(j)];

                if (histogram) {
                    int bestId = -1;
                    int bestCount = INT_MAX;
                    for (auto it = countA.constBegin(); it != countA.constEnd(); ++it) {
                        const auto other = countB.constFind(it.key());
                        if (other == countB.constEnd())
                            continue;
                        const int total = it.value() + other.value();
                        if (total < bestCount) {
                            bestCount = total;
                            bestId = it.key();
                        }
                    }
                    if (bestId >= 0) {
                        int ai = a0;
                        while (ai < aEnd && a.at(ai) != bestId)
                            ++ai;
                        int bj = b0;
                        while (bj < bEnd && b.at(bj) != bestId)
                            ++bj;
                        recurse(a0, ai, b0, bj);
                        if (budgetExceeded)
                            return;
                        matches.append(qMakePair(ai, bj));
                        recurse(ai + 1, aEnd, bj + 1, bEnd);
                    }
                } else {
                    QHash<int, int> positionInB;
                    for (int j = b0; j < bEnd; ++j) {
                        if (countB.value(b.at(j)) == 1)
                            positionInB.insert(b.at(j), j);
                    }
                    QVector<QPair<int, int>> anchors;
                    for (int i = a0; i < aEnd; ++i) {
                        if (countA.value(a.at(i)) != 1)
                            continue;
                        const auto it = positionInB.constFind(a.at(i));
                        if (it != positionInB.constEnd())
                            anchors.append(qMakePair(i, it.value()));
                    }

                    if (!anchors.isEmpty()) {
                        // 对 b 下标求最长递增子序列，保证锚点单调。
                        QVector<int> tails;
                        QVector<int> previous(anchors.size(), -1);
                        for (int i = 0; i < anchors.size(); ++i) {
                            int lo = 0;
                            int hi = tails.size();
                            while (lo < hi) {
                                const int mid = (lo + hi) / 2;
                                if (anchors.at(tails.at(mid)).second < anchors.at(i).second)
                                    lo = mid + 1;
                                else
                                    hi = mid;
                            }
                            if (lo > 0)
                                previous[i] = tails.at(lo - 1);
                            if (lo == tails.size())
                                tails.append(i);
                            else
                                tails[lo] = i;
                        }
                        QVector<QPair<int, int>> chain;
                        for (int i = tails.isEmpty() ? -1 : tails.last(); i >= 0;
                             i = previous.at(i)) {
                            chain.prepend(anchors.at(i));
                        }

                        int previousA = a0;
                        int previousB = b0;
                        for (const QPair<int, int>& anchor : chain) {
                            recurse(previousA, anchor.first, previousB, anchor.second);
                            if (budgetExceeded)
                                return;
                            matches.append(anchor);
                            previousA = anchor.first + 1;
                            previousB = anchor.second + 1;
                        }
                        recurse(previousA, aEnd, previousB, bEnd);
                    } else {
                        // 没有唯一行锚点：退回 Myers，只处理该区间。
                        QVector<int> leftSlice = a.mid(a0, aEnd - a0);
                        QVector<int> rightSlice = b.mid(b0, bEnd - b0);
                        bool sliceOk = true;
                        const QVector<QPair<int, int>> sub = myers(
                            leftSlice, rightSlice, maxEditDistance, timeBudgetMs, &sliceOk);
                        if (sliceOk) {
                            for (const QPair<int, int>& pair : sub)
                                matches.append(qMakePair(a0 + pair.first,
                                                         b0 + pair.second));
                        }
                    }
                }
            }

            for (int k = suffix; k >= 1; --k)
                matches.append(qMakePair(a1 - k, b1 - k));
        };

    recurse(0, a.size(), 0, b.size());
    if (ok)
        *ok = !budgetExceeded;
    return matches;
}

// With "ignore blank lines" enabled any block that only consists of blank
// lines is downgraded to an equal block so it is neither highlighted nor
// counted as a difference.
void DiffEngine::markBlankBlocksEqual(QVector<DiffBlock>& blocks,
                                      const QStringList& left,
                                      const QStringList& right)
{
    bool changed = false;
    for (DiffBlock& block : blocks) {
        if (block.equal)
            continue;
        bool allBlank = true;
        for (int i = block.leftStart; i < block.leftEnd() && allBlank; ++i) {
            if (i >= 0 && i < left.size() && !left.at(i).trimmed().isEmpty())
                allBlank = false;
        }
        for (int i = block.rightStart; i < block.rightEnd() && allBlank; ++i) {
            if (i >= 0 && i < right.size() && !right.at(i).trimmed().isEmpty())
                allBlank = false;
        }
        if (allBlank) {
            block.equal = true;
            changed = true;
        }
    }
    if (changed)
        blocks = coalesce(blocks);
}

QString DiffEngine::normalizeLine(const QString& line, const Options& options)
{
    QString s = line;
    switch (options.whitespace) {
    case Whitespace::IgnoreAll:
        s = removeAllWhitespace(s);
        break;
    case Whitespace::IgnoreChangeAmount:
        s = collapseWhitespace(s);
        break;
    case Whitespace::IgnoreLeading:
        s = trimLeading(s);
        break;
    case Whitespace::IgnoreTrailing:
        s = trimTrailing(s);
        break;
    case Whitespace::Compare:
        break;
    }
    if (options.ignoreCase)
        s = s.toCaseFolded();
    if (options.ignoreNumbers) {
        QString replaced;
        replaced.reserve(s.size());
        bool inNumber = false;
        for (const QChar c : s) {
            if (c.isDigit()) {
                if (!inNumber) {
                    replaced.append(QLatin1Char('0'));
                    inNumber = true;
                }
            } else {
                replaced.append(c);
                inNumber = false;
            }
        }
        s = replaced;
    }
    return s;
}

bool DiffEngine::lineEquals(const QString& left, const QString& right,
                            const Options& options)
{
    return normalizeLine(left, options) == normalizeLine(right, options);
}

QStringList DiffEngine::keysFor(const QStringList& texts, const Options& options)
{
    const QStringList source = options.ignoreComments
        ? stripComments(texts, options.commentStyle)
        : texts;

    QStringList keys;
    keys.reserve(source.size());
    for (int i = 0; i < source.size(); ++i) {
        const QString& text = source.at(i);
        QString key = normalizeLine(text, options);
        if (options.ignoreBlankLines && text.trimmed().isEmpty())
            key.clear();
        keys.append(key);
    }
    return keys;
}

QStringList DiffEngine::stripComments(const QStringList& lines, CommentStyle style)
{
    if (style == CommentStyle::None)
        return lines;

    QStringList out;
    out.reserve(lines.size());
    bool inBlockComment = false;

    for (const QString& line : lines) {
        QString text;
        text.reserve(line.size());
        const int n = line.size();
        int i = 0;

        if (style == CommentStyle::Cpp) {
            QChar quote;
            while (i < n) {
                const QChar c = line.at(i);
                if (inBlockComment) {
                    if (c == QLatin1Char('*') && i + 1 < n
                        && line.at(i + 1) == QLatin1Char('/')) {
                        inBlockComment = false;
                        i += 2;
                        text.append(QLatin1Char(' '));
                    } else {
                        ++i;
                    }
                    continue;
                }
                if (!quote.isNull()) {
                    text.append(c);
                    if (c == QLatin1Char('\\') && i + 1 < n) {
                        text.append(line.at(i + 1));
                        i += 2;
                        continue;
                    }
                    if (c == quote)
                        quote = QChar();
                    ++i;
                    continue;
                }
                if (c == QLatin1Char('"') || c == QLatin1Char('\'')) {
                    quote = c;
                    text.append(c);
                    ++i;
                    continue;
                }
                if (c == QLatin1Char('/') && i + 1 < n) {
                    if (line.at(i + 1) == QLatin1Char('/'))
                        break;
                    if (line.at(i + 1) == QLatin1Char('*')) {
                        inBlockComment = true;
                        i += 2;
                        text.append(QLatin1Char(' '));
                        continue;
                    }
                }
                text.append(c);
                ++i;
            }
        } else if (style == CommentStyle::Html) {
            while (i < n) {
                if (inBlockComment) {
                    if (line.mid(i, 3) == QLatin1String("-->")) {
                        inBlockComment = false;
                        i += 3;
                        text.append(QLatin1Char(' '));
                    } else {
                        ++i;
                    }
                    continue;
                }
                if (line.mid(i, 4) == QLatin1String("<!--")) {
                    inBlockComment = true;
                    i += 4;
                    text.append(QLatin1Char(' '));
                    continue;
                }
                text.append(line.at(i));
                ++i;
            }
        } else {
            const QChar marker = (style == CommentStyle::Hash) ? QLatin1Char('#')
                                                              : QLatin1Char(';');
            QChar quote;
            while (i < n) {
                const QChar c = line.at(i);
                if (!quote.isNull()) {
                    text.append(c);
                    if (c == quote)
                        quote = QChar();
                    ++i;
                    continue;
                }
                if (c == QLatin1Char('"') || c == QLatin1Char('\'')) {
                    quote = c;
                    text.append(c);
                    ++i;
                    continue;
                }
                if (c == marker)
                    break;
                text.append(c);
                ++i;
            }
        }

        out.append(text);
    }
    return out;
}

void DiffEngine::markMovedBlocks(QVector<DiffBlock>& blocks,
                                 const QStringList& leftKeys,
                                 const QStringList& rightKeys)
{
    // 以块内容为键配对“左侧独有”和“右侧独有”的块，配对成功即视为移动。
    const auto signature = [](const QStringList& keys, int start, int count) {
        if (count <= 0 || start < 0 || start + count > keys.size())
            return QString();
        QStringList slice = keys.mid(start, count);
        return slice.join(QChar(0x1F));
    };

    QHash<QString, QVector<int>> rightOnlyBySignature;
    for (int i = 0; i < blocks.size(); ++i) {
        const DiffBlock& block = blocks.at(i);
        if (block.equal || block.leftCount != 0 || block.rightCount == 0)
            continue;
        const QString sig = signature(rightKeys, block.rightStart, block.rightCount);
        if (!sig.isEmpty())
            rightOnlyBySignature[sig].append(i);
    }

    int group = 1;
    for (DiffBlock& block : blocks) {
        if (block.equal || block.rightCount != 0 || block.leftCount == 0)
            continue;
        const QString sig = signature(leftKeys, block.leftStart, block.leftCount);
        if (sig.isEmpty())
            continue;
        auto it = rightOnlyBySignature.find(sig);
        if (it == rightOnlyBySignature.end() || it.value().isEmpty())
            continue;
        const int counterpartIndex = it.value().takeFirst();
        block.moved = true;
        block.movedGroup = group;
        DiffBlock& counterpart = blocks[counterpartIndex];
        counterpart.moved = true;
        counterpart.movedGroup = group;
        ++group;
        if (it.value().isEmpty())
            rightOnlyBySignature.erase(it);
    }
}

QVector<DiffBlock> DiffEngine::buildBlocks(int leftCount, int rightCount,
                                           const QVector<QPair<int, int>>& matches)
{
    QVector<DiffBlock> blocks;
    blocks.reserve(matches.size() * 2 + 1);

    int la = 0;
    int rb = 0;
    for (const QPair<int, int>& match : matches) {
        if (match.first > la || match.second > rb) {
            DiffBlock diff;
            diff.leftStart = la;
            diff.leftCount = match.first - la;
            diff.rightStart = rb;
            diff.rightCount = match.second - rb;
            diff.equal = false;
            blocks.append(diff);
        }
        DiffBlock same;
        same.leftStart = match.first;
        same.leftCount = 1;
        same.rightStart = match.second;
        same.rightCount = 1;
        same.equal = true;
        blocks.append(same);
        la = match.first + 1;
        rb = match.second + 1;
    }
    if (la < leftCount || rb < rightCount) {
        DiffBlock diff;
        diff.leftStart = la;
        diff.leftCount = leftCount - la;
        diff.rightStart = rb;
        diff.rightCount = rightCount - rb;
        diff.equal = false;
        blocks.append(diff);
    }
    return coalesce(blocks);
}

QVector<DiffBlock> DiffEngine::fallbackBlocks(const QVector<int>& a,
                                              const QVector<int>& b)
{
    const int n = a.size();
    const int m = b.size();

    int prefix = 0;
    while (prefix < n && prefix < m && a.at(prefix) == b.at(prefix))
        ++prefix;

    int suffix = 0;
    while (suffix < n - prefix && suffix < m - prefix
           && a.at(n - 1 - suffix) == b.at(m - 1 - suffix))
        ++suffix;

    QVector<DiffBlock> blocks;
    if (prefix > 0) {
        DiffBlock equal;
        equal.leftCount = prefix;
        equal.rightCount = prefix;
        equal.equal = true;
        blocks.append(equal);
    }
    if (n - prefix - suffix > 0 || m - prefix - suffix > 0) {
        DiffBlock diff;
        diff.leftStart = prefix;
        diff.leftCount = n - prefix - suffix;
        diff.rightStart = prefix;
        diff.rightCount = m - prefix - suffix;
        diff.equal = false;
        blocks.append(diff);
    }
    if (suffix > 0) {
        DiffBlock equal;
        equal.leftStart = n - suffix;
        equal.leftCount = suffix;
        equal.rightStart = m - suffix;
        equal.rightCount = suffix;
        equal.equal = true;
        blocks.append(equal);
    }
    return coalesce(blocks);
}

QVector<DiffBlock> DiffEngine::coalesce(const QVector<DiffBlock>& blocks)
{
    QVector<DiffBlock> out;
    out.reserve(blocks.size());
    for (const DiffBlock& block : blocks) {
        if (block.isEmpty())
            continue;
        if (!out.isEmpty()) {
            DiffBlock& last = out.last();
            if (last.equal == block.equal
                && last.leftEnd() == block.leftStart
                && last.rightEnd() == block.rightStart) {
                last.leftCount += block.leftCount;
                last.rightCount += block.rightCount;
                continue;
            }
        }
        out.append(block);
    }
    return out;
}

QVector<QPair<int, int>> DiffEngine::myers(const QVector<int>& a,
                                           const QVector<int>& b,
                                           int maxEditDistance,
                                           int timeBudgetMs,
                                           bool* ok)
{
    if (ok)
        *ok = true;

    const int n = a.size();
    const int m = b.size();
    if (n == 0 || m == 0)
        return {};

    const int max = n + m;
    const int limit = qMin(maxEditDistance > 0 ? maxEditDistance : max, max);
    const int off = max + 1;

    QVector<int> v(2 * max + 3, 0);
    QVector<QVector<int>> trace;
    trace.reserve(qMin(limit, 256) + 1);

    QElapsedTimer timer;
    timer.start();

    int foundD = -1;
    for (int d = 0; d <= limit; ++d) {
        if (d > 0 && (d & 0x3F) == 0 && timer.elapsed() > timeBudgetMs) {
            if (ok)
                *ok = false;
            return {};
        }

        // Snapshot of V before step d (needed for backtracking).
        QVector<int> snap(2 * d + 3, 0);
        for (int k = -d - 1; k <= d + 1; ++k) {
            if (k >= -max && k <= max)
                snap[k + d + 1] = v.at(off + k);
        }
        trace.append(snap);

        for (int k = -d; k <= d; k += 2) {
            int x;
            if (k == -d || (k != d && v.at(off + k - 1) < v.at(off + k + 1)))
                x = v.at(off + k + 1);
            else
                x = v.at(off + k - 1) + 1;
            int y = x - k;
            while (x < n && y < m && a.at(x) == b.at(y)) {
                ++x;
                ++y;
            }
            v[off + k] = x;
            if (x >= n && y >= m) {
                foundD = d;
                break;
            }
        }
        if (foundD >= 0)
            break;
    }

    if (foundD < 0) {
        if (ok)
            *ok = false;
        return {};
    }

    QVector<QPair<int, int>> matches;
    matches.reserve(qMin(n, m));
    int x = n;
    int y = m;
    for (int d = foundD; d >= 0; --d) {
        const QVector<int>& snap = trace.at(d);
        const int snapOff = d + 1;
        const int k = x - y;
        const int prevK =
            (k == -d || (k != d && snap.at(k - 1 + snapOff) < snap.at(k + 1 + snapOff)))
                ? k + 1
                : k - 1;
        const int prevX = snap.at(prevK + snapOff);
        const int prevY = prevX - prevK;
        while (x > prevX && y > prevY) {
            matches.append(qMakePair(x - 1, y - 1));
            --x;
            --y;
        }
        if (d > 0) {
            x = prevX;
            y = prevY;
        }
    }
    std::reverse(matches.begin(), matches.end());
    return matches;
}

QVector<DiffBlock> DiffEngine::diffLines(const QStringList& left,
                                         const QStringList& right,
                                         const Options& options)
{
    const QStringList leftKeys = keysFor(left, options);
    const QStringList rightKeys = keysFor(right, options);

    QVector<DiffBlock> blocks =
        computeBlocks(leftKeys, rightKeys, left.size(), right.size(), options);

    if (options.ignoreBlankLines)
        markBlankBlocksEqual(blocks, left, right);
    if (options.detectMovedBlocks)
        markMovedBlocks(blocks, leftKeys, rightKeys);

    return blocks;
}

QVector<DiffBlock> DiffEngine::diffLines(const QVector<TextLine>& left,
                                         const QVector<TextLine>& right,
                                         const Options& options)
{
    QStringList leftTexts;
    QStringList rightTexts;
    leftTexts.reserve(left.size());
    rightTexts.reserve(right.size());
    for (const TextLine& line : left)
        leftTexts.append(line.text);
    for (const TextLine& line : right)
        rightTexts.append(line.text);

    const QStringList leftSource = options.ignoreComments
        ? stripComments(leftTexts, options.commentStyle)
        : leftTexts;
    const QStringList rightSource = options.ignoreComments
        ? stripComments(rightTexts, options.commentStyle)
        : rightTexts;

    QStringList leftKeys;
    QStringList rightKeys;
    leftKeys.reserve(left.size());
    rightKeys.reserve(right.size());

    for (int i = 0; i < left.size(); ++i) {
        const TextLine& line = left.at(i);
        QString key = normalizeLine(leftSource.at(i), options);
        if (options.ignoreBlankLines && line.isBlank())
            key.clear();
        const bool lastLine = (i + 1 == left.size());
        if (!options.ignoreEol && !(lastLine && options.ignoreMissingEol)) {
            key.append(QChar(0x0002));
            key.append(line.eol);
        }
        leftKeys.append(key);
    }
    for (int i = 0; i < right.size(); ++i) {
        const TextLine& line = right.at(i);
        QString key = normalizeLine(rightSource.at(i), options);
        if (options.ignoreBlankLines && line.isBlank())
            key.clear();
        const bool lastLine = (i + 1 == right.size());
        if (!options.ignoreEol && !(lastLine && options.ignoreMissingEol)) {
            key.append(QChar(0x0002));
            key.append(line.eol);
        }
        rightKeys.append(key);
    }

    QVector<DiffBlock> blocks =
        computeBlocks(leftKeys, rightKeys, left.size(), right.size(), options);

    if (options.ignoreBlankLines)
        markBlankBlocksEqual(blocks, leftTexts, rightTexts);
    if (options.detectMovedBlocks)
        markMovedBlocks(blocks, leftKeys, rightKeys);

    return blocks;
}

IntralineDiff DiffEngine::diffWords(const QString& left,
                                    const QString& right,
                                    bool ignoreCase,
                                    bool ignoreWhitespace,
                                    bool charLevel)
{
    IntralineDiff result;
    if (left.isEmpty() && right.isEmpty())
        return result;

    const QVector<TokenInfo> leftTokens =
        tokenize(left, ignoreCase, ignoreWhitespace, charLevel);
    const QVector<TokenInfo> rightTokens =
        tokenize(right, ignoreCase, ignoreWhitespace, charLevel);

    QStringList leftKeys;
    QStringList rightKeys;
    leftKeys.reserve(leftTokens.size());
    rightKeys.reserve(rightTokens.size());
    for (const TokenInfo& token : leftTokens)
        leftKeys.append(token.key);
    for (const TokenInfo& token : rightTokens)
        rightKeys.append(token.key);

    QHash<QString, int> idMap;
    idMap.reserve(leftKeys.size() + rightKeys.size());
    const QVector<int> a = canonicalIds(leftKeys, idMap);
    const QVector<int> b = canonicalIds(rightKeys, idMap);

    bool ok = true;
    const QVector<QPair<int, int>> matches = myers(a, b, 20000, 4000, &ok);
    if (!ok)
        return result;

    QVector<bool> leftMatched(leftTokens.size(), false);
    QVector<bool> rightMatched(rightTokens.size(), false);
    for (const QPair<int, int>& match : matches) {
        if (match.first >= 0 && match.first < leftMatched.size())
            leftMatched[match.first] = true;
        if (match.second >= 0 && match.second < rightMatched.size())
            rightMatched[match.second] = true;
    }

    const auto collectSpans = [ignoreWhitespace](const QVector<TokenInfo>& tokens,
                                                 const QVector<bool>& matched,
                                                 QVector<WordSpan>& spans) {
        bool open = false;
        int start = 0;
        int end = 0;
        for (int i = 0; i < tokens.size(); ++i) {
            const TokenInfo& token = tokens.at(i);
            const bool changed =
                !matched.at(i) && !(ignoreWhitespace && token.whitespace);
            if (changed) {
                if (open && token.start == end) {
                    end = token.start + token.length;
                } else {
                    if (open)
                        spans.append(WordSpan{start, end - start});
                    start = token.start;
                    end = token.start + token.length;
                    open = true;
                }
            } else if (open) {
                spans.append(WordSpan{start, end - start});
                open = false;
            }
        }
        if (open)
            spans.append(WordSpan{start, end - start});
    };

    collectSpans(leftTokens, leftMatched, result.leftSpans);
    collectSpans(rightTokens, rightMatched, result.rightSpans);
    return result;
}

DiffStats DiffEngine::statistics(const QVector<DiffBlock>& blocks,
                                 const QVector<TextLine>& left,
                                 const QVector<TextLine>& right,
                                 const Options& options)
{
    Q_UNUSED(left)
    Q_UNUSED(right)
    Q_UNUSED(options)

    DiffStats stats;
    for (const DiffBlock& block : blocks) {
        if (block.equal) {
            stats.sameLines += block.leftCount;
            continue;
        }
        ++stats.diffBlockCount;
        if (block.rightCount == 0)
            stats.leftOnlyLines += block.leftCount;
        else if (block.leftCount == 0)
            stats.rightOnlyLines += block.rightCount;
        else
            stats.changedLines += qMax(block.leftCount, block.rightCount);
    }
    return stats;
}

int DiffEngine::findBlock(const QVector<DiffBlock>& blocks, int line, bool leftSide)
{
    if (blocks.isEmpty())
        return -1;

    for (int i = 0; i < blocks.size(); ++i) {
        const DiffBlock& block = blocks.at(i);
        const int start = leftSide ? block.leftStart : block.rightStart;
        const int count = leftSide ? block.leftCount : block.rightCount;
        if (count > 0 && line >= start && line < start + count)
            return i;
    }

    int best = -1;
    int bestDistance = 0x7FFFFFFF;
    for (int i = 0; i < blocks.size(); ++i) {
        const DiffBlock& block = blocks.at(i);
        const int start = leftSide ? block.leftStart : block.rightStart;
        const int count = leftSide ? block.leftCount : block.rightCount;
        const int end = start + count;
        int distance = 0;
        if (line < start)
            distance = start - line;
        else if (line > end)
            distance = line - end;
        if (distance < bestDistance) {
            bestDistance = distance;
            best = i;
        }
    }
    return best;
}

int DiffEngine::nextDiffBlock(const QVector<DiffBlock>& blocks, int current,
                              int direction)
{
    const int count = blocks.size();
    if (count == 0)
        return -1;

    if (direction >= 0) {
        int index = current < 0 ? 0 : (current + 1) % count;
        for (int i = 0; i < count; ++i) {
            if (!blocks.at(index).equal)
                return index;
            index = (index + 1) % count;
        }
    } else {
        int index = current < 0 ? count - 1 : (current - 1 + count) % count;
        for (int i = 0; i < count; ++i) {
            if (!blocks.at(index).equal)
                return index;
            index = (index - 1 + count) % count;
        }
    }
    return -1;
}

int DiffEngine::firstDiffBlock(const QVector<DiffBlock>& blocks)
{
    for (int i = 0; i < blocks.size(); ++i) {
        if (!blocks.at(i).equal)
            return i;
    }
    return -1;
}

int DiffEngine::lastDiffBlock(const QVector<DiffBlock>& blocks)
{
    for (int i = blocks.size() - 1; i >= 0; --i) {
        if (!blocks.at(i).equal)
            return i;
    }
    return -1;
}

int DiffEngine::diffBlockCount(const QVector<DiffBlock>& blocks)
{
    int count = 0;
    for (const DiffBlock& block : blocks) {
        if (!block.equal)
            ++count;
    }
    return count;
}

QVector<DiffBlock> DiffEngine::diffBlocksOnly(const QVector<DiffBlock>& blocks)
{
    QVector<DiffBlock> out;
    out.reserve(blocks.size());
    for (const DiffBlock& block : blocks) {
        if (!block.equal)
            out.append(block);
    }
    return out;
}

} // namespace qwm
