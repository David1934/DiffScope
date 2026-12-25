// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "core/DiffTypes.h"
#include "core/Settings.h"

#include <QColor>
#include <QPlainTextEdit>
#include <QSet>
#include <QTextEdit>
#include <QVector>

class QWidget;

namespace qwm {

class SyntaxHighlighter;

// 单侧文本窗格：带行号、差异行着色与可选语法高亮。
// FileCompareView 使用两个 DiffPane 组成左右对比视图。
struct DiffLineHighlight {
    int startLine = 0;
    int lineCount = 0;
    QColor background;
};

class DiffPane : public QPlainTextEdit
{
    Q_OBJECT

public:
    explicit DiffPane(QWidget* parent = nullptr);

    void setEditorOptions(const EditorOptions& options);
    const EditorOptions& editorOptions() const { return m_editorOptions; }

    void setTextLines(const QStringList& lines);
    // 设置带“显示行 → 真实行号”映射的文本。realLineNumbers 与 lines 等长，
    // -1 表示该显示行是 filler（对侧插入/删除造成的占位行），不显示行号。
    void setDisplayLines(const QStringList& lines, const QVector<int>& realLineNumbers);
    // 仅更新“显示行 → 真实行号”映射，不重建文本（用户编辑时保留光标与撤销历史）。
    void setRealLineNumbers(const QVector<int>& realLineNumbers);
    QStringList textLines() const;

    // 显示行对应的真实行号；无映射时等同显示行；filler 行返回 -1。
    int realLineNumber(int displayLine) const;

    // 该显示行是否完整位于当前可视区域内。
    bool isLineVisible(int line) const;

    // 设置整行差异底色（行号从 0 开始）。
    void setLineHighlights(const QVector<DiffLineHighlight>& highlights);
    void clearLineHighlights();

    // 行内（词/字符级）差异底色。
    void addInlineHighlight(int line, const QVector<WordSpan>& spans, const QColor& color);
    void clearInlineHighlights();

    void setLanguageForFile(const QString& pathOrName);

    // 书签（行号从 0 开始），在行号栏左侧绘制标记。
    void setBookmarks(const QSet<int>& lines);

    int lineNumberAreaWidth() const;
    int firstVisibleLine() const;
    void scrollToLine(int line);

    void lineNumberAreaPaintEvent(QPaintEvent* event);

    void setShowLineNumbers(bool show);
    void setSyntaxHighlightingEnabled(bool enabled);

protected:
    void resizeEvent(QResizeEvent* event) override;

private slots:
    void updateLineNumberAreaWidth(int newBlockCount);
    void updateLineNumberArea(const QRect& rect, int dy);

private:
    void rebuildExtraSelections();

    QWidget* m_lineNumberArea = nullptr;
    SyntaxHighlighter* m_highlighter = nullptr;
    EditorOptions m_editorOptions;
    QVector<DiffLineHighlight> m_highlights;
    QVector<QTextEdit::ExtraSelection> m_inlineSelections;
    QVector<int> m_realLineNumbers;
    QSet<int> m_bookmarks;
};

} // namespace qwm
