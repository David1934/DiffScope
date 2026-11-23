// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QDateTime>
#include <QMetaType>
#include <QString>
#include <QStringList>
#include <QVector>

#include <utility>

namespace qwm {

// ---------------------------------------------------------------------------
// Basic comparison result types
// ---------------------------------------------------------------------------

enum class DiffType {
    None,        // not compared yet
    Same,
    Different,
    LeftOnly,
    RightOnly,
    MiddleOnly,  // 3-way folder compare
    Conflict     // 3-way merge conflict
};

inline QString diffTypeName(DiffType type)
{
    switch (type) {
    case DiffType::Same:       return QStringLiteral("Same");
    case DiffType::Different:  return QStringLiteral("Different");
    case DiffType::LeftOnly:   return QStringLiteral("Left only");
    case DiffType::RightOnly:  return QStringLiteral("Right only");
    case DiffType::MiddleOnly: return QStringLiteral("Middle only");
    case DiffType::Conflict:   return QStringLiteral("Conflict");
    case DiffType::None:       break;
    }
    return QStringLiteral("Unknown");
}

enum class EolStyle { Unknown, Lf, CrLf, Cr, Mixed };

inline QString eolString(EolStyle style)
{
    switch (style) {
    case EolStyle::Lf:   return QStringLiteral("\n");
    case EolStyle::CrLf: return QStringLiteral("\r\n");
    case EolStyle::Cr:   return QStringLiteral("\r");
    default:             return QStringLiteral("\n");
    }
}

inline QString eolStyleName(EolStyle style)
{
    switch (style) {
    case EolStyle::Lf:   return QStringLiteral("Unix (LF)");
    case EolStyle::CrLf: return QStringLiteral("Windows (CRLF)");
    case EolStyle::Cr:   return QStringLiteral("Mac classic (CR)");
    case EolStyle::Mixed:return QStringLiteral("Mixed");
    default:             return QStringLiteral("Unknown");
    }
}

enum class TextEncoding {
    Auto,
    Utf8,
    Utf8Bom,
    Utf16LE,
    Utf16BE,
    Utf32LE,
    Utf32BE,
    Latin1,
    Gb18030,
    System
};

inline QString encodingName(TextEncoding enc)
{
    switch (enc) {
    case TextEncoding::Utf8:    return QStringLiteral("UTF-8");
    case TextEncoding::Utf8Bom: return QStringLiteral("UTF-8 with BOM");
    case TextEncoding::Utf16LE: return QStringLiteral("UTF-16 LE");
    case TextEncoding::Utf16BE: return QStringLiteral("UTF-16 BE");
    case TextEncoding::Utf32LE: return QStringLiteral("UTF-32 LE");
    case TextEncoding::Utf32BE: return QStringLiteral("UTF-32 BE");
    case TextEncoding::Latin1:  return QStringLiteral("Latin-1");
    case TextEncoding::Gb18030: return QStringLiteral("GB18030");
    case TextEncoding::System:  return QStringLiteral("System");
    case TextEncoding::Auto:    break;
    }
    return QStringLiteral("Auto detect");
}

// ---------------------------------------------------------------------------
// Text line
// ---------------------------------------------------------------------------

struct TextLine {
    QString text;
    QString eol;

    TextLine() = default;
    TextLine(QString t, QString e) : text(std::move(t)), eol(std::move(e)) {}

    bool isBlank() const { return text.trimmed().isEmpty(); }
    bool hasEol() const { return !eol.isEmpty(); }
};

// ---------------------------------------------------------------------------
// A diff block describes one contiguous region of the aligned documents.
// Blocks always cover both documents completely, in order:
//   block[0].leftStart == 0, block[i].leftEnd() == block[i+1].leftStart,
//   and the last block ends at the line count of the document.
// ---------------------------------------------------------------------------

struct DiffBlock {
    int leftStart = 0;
    int leftCount = 0;
    int rightStart = 0;
    int rightCount = 0;
    bool equal = false;

    // 移动块检测结果：moved 为真时表示该块内容在另一侧的其他位置出现，
    // movedGroup 相同的一对左右块视为同一组移动。
    bool moved = false;
    int movedGroup = 0;

    int leftEnd() const { return leftStart + leftCount; }
    int rightEnd() const { return rightStart + rightCount; }
    bool isEmpty() const { return leftCount == 0 && rightCount == 0; }

    // True when the block contains lines on both sides that differ.
    bool isChange() const { return !equal && leftCount > 0 && rightCount > 0; }
    bool isLeftOnly() const { return !equal && rightCount == 0 && leftCount > 0; }
    bool isRightOnly() const { return !equal && leftCount == 0 && rightCount > 0; }
};

// ---------------------------------------------------------------------------
// Intra-line (word / character) diff spans; offsets are UTF-16 positions
// inside the line text.
// ---------------------------------------------------------------------------

struct WordSpan {
    int offset = 0;
    int length = 0;
};

struct IntralineDiff {
    QVector<WordSpan> leftSpans;
    QVector<WordSpan> rightSpans;
    bool isEmpty() const { return leftSpans.isEmpty() && rightSpans.isEmpty(); }
};

// ---------------------------------------------------------------------------
// Statistics used by the status bar and the report writer.
// ---------------------------------------------------------------------------

struct DiffStats {
    int sameLines = 0;
    int changedLines = 0;
    int leftOnlyLines = 0;
    int rightOnlyLines = 0;
    int diffBlockCount = 0;

    bool identical() const
    {
        return changedLines == 0 && leftOnlyLines == 0 && rightOnlyLines == 0;
    }
};

// ---------------------------------------------------------------------------
// Folder comparison item (flattened view used by report writer).
// ---------------------------------------------------------------------------

struct CompareItemInfo {
    QString relativePath;
    DiffType type = DiffType::None;
    qint64 leftSize = -1;
    qint64 rightSize = -1;
    QDateTime leftTime;
    QDateTime rightTime;
    bool isDirectory = false;
};

} // namespace qwm

Q_DECLARE_METATYPE(qwm::DiffType)
