// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "SyntaxHighlighter.h"

#include <QColor>
#include <QFont>
#include <QTextBlock>
#include <QTextDocument>

namespace qwm {

SyntaxHighlighter::SyntaxHighlighter(QTextDocument* document, QObject* parent)
    : QSyntaxHighlighter(document)
    , m_language(SyntaxLanguage::PlainText)
{
    if (parent)
        setParent(parent);
    rebuildFormats();

    // 文档内容变化后，丢弃变化行之后的跨行状态缓存。
    connect(document, &QTextDocument::contentsChange, this,
            [this](int position, int removed, int added) {
                Q_UNUSED(removed);
                Q_UNUSED(added);
                // 注意用 this-> 限定，避免解析到构造函数的同名参数 document。
                const QTextBlock block = this->document()->findBlock(position);
                const int keep = block.blockNumber() + 1;
                if (m_states.size() > keep)
                    m_states.resize(keep);
            });
}

void SyntaxHighlighter::rebuildFormats()
{
    for (int i = 0; i < 10; ++i)
        m_formats[i] = QTextCharFormat();

    auto set = [this](SyntaxStyle style, const QColor& color, bool bold = false,
                      bool italic = false) {
        QTextCharFormat fmt;
        fmt.setForeground(color);
        if (bold)
            fmt.setFontWeight(QFont::Bold);
        fmt.setFontItalic(italic);
        m_formats[static_cast<int>(style)] = fmt;
    };

    set(SyntaxStyle::Text, QColor(0x1e, 0x1e, 0x1e));
    set(SyntaxStyle::Comment, QColor(0x00, 0x80, 0x00), false, true);
    set(SyntaxStyle::String, QColor(0xa3, 0x15, 0x15));
    set(SyntaxStyle::Keyword, QColor(0x00, 0x00, 0xff), true);
    set(SyntaxStyle::Type, QColor(0x26, 0x7f, 0x99));
    set(SyntaxStyle::Number, QColor(0x09, 0x86, 0x58));
    set(SyntaxStyle::Preprocessor, QColor(0x80, 0x80, 0x80));
    set(SyntaxStyle::Operator, QColor(0x66, 0x66, 0x66));
    set(SyntaxStyle::Tag, QColor(0x80, 0x00, 0x00), true);
    set(SyntaxStyle::Attribute, QColor(0xe5, 0x00, 0x00));
}

void SyntaxHighlighter::setLanguage(SyntaxLanguage language)
{
    if (m_language == language)
        return;
    m_language = language;
    m_states.clear();
    rehighlight();
}

void SyntaxHighlighter::highlightBlock(const QString& text)
{
    const int index = currentBlock().blockNumber();
    while (m_states.size() <= index)
        m_states.append(SyntaxState());

    SyntaxState state = m_states.at(index);
    const QVector<SyntaxSpan> spans = SyntaxManager::tokenizeLine(text, m_language, state);
    m_states[index] = state;

    setCurrentBlockState(0);
    if (m_language == SyntaxLanguage::PlainText)
        return;

    for (const SyntaxSpan& span : spans)
        applySpan(text, span);
}

void SyntaxHighlighter::applySpan(const QString& text, const SyntaxSpan& span)
{
    if (span.length <= 0 || span.start < 0 || span.start >= text.size())
        return;
    const int style = static_cast<int>(span.style);
    if (style < 0 || style >= 10)
        return;
    const QTextCharFormat& fmt = m_formats[style];
    if (fmt == QTextCharFormat())
        return;

    const int length = qMin(span.length, text.size() - span.start);
    setFormat(span.start, length, fmt);
}

} // namespace qwm
