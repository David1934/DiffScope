// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "DiffPane.h"
#include "SyntaxHighlighter.h"
#include "Theme.h"

#include <QFont>
#include <QFontDatabase>
#include <QFontMetricsF>
#include <QPainter>
#include <QRectF>
#include <QScrollBar>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>

namespace qwm {

namespace {

// 行号栏：仅负责绘制，具体绘制逻辑委托给 DiffPane。
class LineNumberArea : public QWidget
{
public:
    explicit LineNumberArea(DiffPane* pane)
        : QWidget(pane)
        , m_pane(pane)
    {
    }

    QSize sizeHint() const override
    {
        return QSize(m_pane->lineNumberAreaWidth(), 0);
    }

protected:
    void paintEvent(QPaintEvent* event) override
    {
        m_pane->lineNumberAreaPaintEvent(event);
    }

private:
    DiffPane* m_pane;
};

} // namespace

DiffPane::DiffPane(QWidget* parent)
    : QPlainTextEdit(parent)
{
    m_editorOptions = Settings::instance().editorOptions();

    setLineWrapMode(QPlainTextEdit::NoWrap);
    // 允许用户直接编辑文本；程序化刷新期间由 FileCompareView 的 m_syncing 抑制回写。
    setReadOnly(false);
    setUndoRedoEnabled(true);
    setCenterOnScroll(false);

    m_highlighter = new SyntaxHighlighter(document(), this);

    m_lineNumberArea = new LineNumberArea(this);
    connect(this, &QPlainTextEdit::blockCountChanged,
            this, &DiffPane::updateLineNumberAreaWidth);
    connect(this, &QPlainTextEdit::updateRequest,
            this, &DiffPane::updateLineNumberArea);

    updateLineNumberAreaWidth(1);
    setEditorOptions(m_editorOptions);
}

void DiffPane::setEditorOptions(const EditorOptions& options)
{
    m_editorOptions = options;

    QFont font(options.fontFamily, options.fontSize);
    font.setStyleHint(QFont::TypeWriter);
    font.setFixedPitch(true);
    setFont(font);

    if (options.wordWrap) {
        setLineWrapMode(QPlainTextEdit::WidgetWidth);
        setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    } else {
        setLineWrapMode(QPlainTextEdit::NoWrap);
    }

    setTabStopDistance(QFontMetricsF(font).horizontalAdvance(QLatin1Char(' '))
                       * qMax(1, options.tabWidth));

    setShowLineNumbers(options.showLineNumbers);
    setSyntaxHighlightingEnabled(options.highlightSyntax);
    updateLineNumberAreaWidth(blockCount());
}

void DiffPane::setTextLines(const QStringList& lines)
{
    verticalScrollBar()->blockSignals(true);
    setPlainText(lines.join(QLatin1Char('\n')));
    verticalScrollBar()->blockSignals(false);
    verticalScrollBar()->setValue(0);
    m_realLineNumbers.clear();
    m_highlights.clear();
    m_inlineSelections.clear();
    rebuildExtraSelections();
}

void DiffPane::setDisplayLines(const QStringList& lines,
                               const QVector<int>& realLineNumbers)
{
    verticalScrollBar()->blockSignals(true);
    setPlainText(lines.join(QLatin1Char('\n')));
    verticalScrollBar()->blockSignals(false);
    m_realLineNumbers = realLineNumbers;
    if (m_realLineNumbers.size() > blockCount())
        m_realLineNumbers.resize(blockCount());
    m_highlights.clear();
    m_inlineSelections.clear();
    rebuildExtraSelections();
}

void DiffPane::setRealLineNumbers(const QVector<int>& realLineNumbers)
{
    m_realLineNumbers = realLineNumbers;
    if (m_realLineNumbers.size() > blockCount())
        m_realLineNumbers.resize(blockCount());
    if (m_lineNumberArea)
        m_lineNumberArea->update();
}

int DiffPane::realLineNumber(int displayLine) const
{
    if (displayLine < 0)
        return -1;
    if (m_realLineNumbers.isEmpty())
        return displayLine;
    if (displayLine >= m_realLineNumbers.size())
        return -1;
    return m_realLineNumbers.at(displayLine);
}

bool DiffPane::isLineVisible(int line) const
{
    const QTextBlock block = document()->findBlockByNumber(line);
    if (!block.isValid())
        return false;
    const QRectF rect = blockBoundingGeometry(block).translated(contentOffset());
    return rect.top() >= 0.0 && rect.bottom() <= viewport()->height();
}

QStringList DiffPane::textLines() const
{
    return toPlainText().split(QLatin1Char('\n'));
}

void DiffPane::setLineHighlights(const QVector<DiffLineHighlight>& highlights)
{
    m_highlights = highlights;
    rebuildExtraSelections();
}

void DiffPane::clearLineHighlights()
{
    m_highlights.clear();
    rebuildExtraSelections();
}

void DiffPane::addInlineHighlight(int line, const QVector<WordSpan>& spans,
                                  const QColor& color)
{
    const QTextBlock block = document()->findBlockByNumber(line);
    if (!block.isValid())
        return;

    for (const WordSpan& span : spans) {
        if (span.length <= 0)
            continue;
        QTextEdit::ExtraSelection selection;
        QTextCursor cursor(block);
        cursor.movePosition(QTextCursor::StartOfBlock);
        cursor.movePosition(QTextCursor::Right, QTextCursor::MoveAnchor, span.offset);
        cursor.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor, span.length);
        selection.cursor = cursor;
        selection.format.setBackground(color);
        // 差异字符加粗，进一步拉开与普通文字的视觉差异。
        selection.format.setFontWeight(QFont::DemiBold);
        m_inlineSelections.append(selection);
    }
    rebuildExtraSelections();
}

void DiffPane::clearInlineHighlights()
{
    m_inlineSelections.clear();
    rebuildExtraSelections();
}

void DiffPane::rebuildExtraSelections()
{
    // 整行底色必须先加入，行内差异后加入：
    // ExtraSelection 按顺序合并格式，后者会覆盖前者的背景色。
    QList<QTextEdit::ExtraSelection> selections;

    for (const DiffLineHighlight& highlight : m_highlights) {
        if (highlight.lineCount <= 0)
            continue;
        for (int i = 0; i < highlight.lineCount; ++i) {
            const QTextBlock block =
                document()->findBlockByNumber(highlight.startLine + i);
            if (!block.isValid())
                break;
            QTextEdit::ExtraSelection selection;
            selection.cursor = QTextCursor(block);
            selection.format.setBackground(highlight.background);
            selection.format.setProperty(QTextFormat::FullWidthSelection, true);
            selections.append(selection);
        }
    }

    selections.append(m_inlineSelections);

    setExtraSelections(selections);
}

void DiffPane::setLanguageForFile(const QString& pathOrName)
{
    const SyntaxLanguage language = SyntaxManager::languageForFile(pathOrName);
    m_highlighter->setLanguage(language);
}

void DiffPane::setBookmarks(const QSet<int>& lines)
{
    m_bookmarks = lines;
    if (m_lineNumberArea)
        m_lineNumberArea->update();
}

int DiffPane::lineNumberAreaWidth() const
{
    int digits = 1;
    int maxLines = qMax(1, blockCount());
    while (maxLines >= 10) {
        maxLines /= 10;
        ++digits;
    }
    const int space = 12 + fontMetrics().horizontalAdvance(QLatin1Char('9')) * digits;
    return m_editorOptions.showLineNumbers ? space : 0;
}

void DiffPane::setShowLineNumbers(bool show)
{
    m_editorOptions.showLineNumbers = show;
    if (m_lineNumberArea)
        m_lineNumberArea->setVisible(show);
    updateLineNumberAreaWidth(blockCount());
}

void DiffPane::setSyntaxHighlightingEnabled(bool enabled)
{
    m_editorOptions.highlightSyntax = enabled;
    if (!m_highlighter)
        return;
    if (enabled)
        m_highlighter->rehighlight();
    else {
        m_highlighter->setLanguage(SyntaxLanguage::PlainText);
    }
}

int DiffPane::firstVisibleLine() const
{
    const QTextCursor cursor = cursorForPosition(QPoint(2, 2));
    return cursor.blockNumber();
}

void DiffPane::scrollToLine(int line)
{
    const int target = qBound(0, line, qMax(0, blockCount() - 1));
    const QTextBlock block = document()->findBlockByNumber(target);
    if (!block.isValid())
        return;

    QScrollBar* bar = verticalScrollBar();
    // QPlainTextEdit 的垂直滚动条以像素（文档坐标）为单位；极少数情况
    // 下若滚动范围与行数同量级，则按行号处理以兜底。
    if (bar->maximum() > 0 && bar->maximum() <= blockCount()) {
        bar->setValue(target);
        return;
    }
    const int top = static_cast<int>(blockBoundingGeometry(block).top());
    bar->setValue(qBound(0, top, bar->maximum()));
}

void DiffPane::updateLineNumberAreaWidth(int newBlockCount)
{
    Q_UNUSED(newBlockCount);
    setViewportMargins(lineNumberAreaWidth(), 0, 0, 0);
}

void DiffPane::updateLineNumberArea(const QRect& rect, int dy)
{
    if (!m_lineNumberArea)
        return;
    if (dy)
        m_lineNumberArea->scroll(0, dy);
    else
        m_lineNumberArea->update(0, rect.y(), m_lineNumberArea->width(), rect.height());
    if (rect.contains(viewport()->rect()))
        updateLineNumberAreaWidth(blockCount());
}

void DiffPane::resizeEvent(QResizeEvent* event)
{
    QPlainTextEdit::resizeEvent(event);
    if (!m_lineNumberArea)
        return;
    const QRect cr = contentsRect();
    m_lineNumberArea->setGeometry(QRect(cr.left(), cr.top(),
                                        lineNumberAreaWidth(), cr.height()));
}

void DiffPane::lineNumberAreaPaintEvent(QPaintEvent* event)
{
    if (!m_lineNumberArea)
        return;

    QPainter painter(m_lineNumberArea);
    painter.fillRect(event->rect(), palette().color(QPalette::AlternateBase));

    QTextBlock block = firstVisibleBlock();
    int blockNumber = block.blockNumber();
    int top = static_cast<int>(blockBoundingGeometry(block).translated(contentOffset()).top());
    int bottom = top + static_cast<int>(blockBoundingRect(block).height());

    while (block.isValid() && top <= event->rect().bottom()) {
        if (block.isVisible() && bottom >= event->rect().top()) {
            const int realLine = realLineNumber(blockNumber);
            if (realLine >= 0) {
                const QString number = QString::number(realLine + 1);
                painter.setPen(palette().color(QPalette::Disabled, QPalette::Text));
                painter.drawText(0, top, m_lineNumberArea->width() - 6,
                                 fontMetrics().height(),
                                 Qt::AlignRight | Qt::AlignVCenter, number);
            }
            if (m_bookmarks.contains(blockNumber)) {
                painter.save();
                painter.setPen(Qt::NoPen);
                painter.setBrush(Theme::color(QStringLiteral("moved")));
                painter.drawRect(QRect(2, top + (fontMetrics().height() - 6) / 2,
                                       5, 6));
                painter.restore();
            }
        }
        block = block.next();
        top = bottom;
        bottom = top + static_cast<int>(blockBoundingRect(block).height());
        ++blockNumber;
    }
}

} // namespace qwm
