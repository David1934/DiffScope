// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "core/SyntaxManager.h"

#include <QSyntaxHighlighter>
#include <QTextCharFormat>
#include <QVector>

namespace qwm {

// 基于 SyntaxManager 的轻量级高亮器。
// 按行维护跨行词法状态（块注释 / 多行字符串），逐行着色。
class SyntaxHighlighter : public QSyntaxHighlighter
{
    Q_OBJECT

public:
    explicit SyntaxHighlighter(QTextDocument* document, QObject* parent = nullptr);

    void setLanguage(SyntaxLanguage language);
    SyntaxLanguage language() const { return m_language; }

protected:
    void highlightBlock(const QString& text) override;

private:
    void rebuildFormats();
    void applySpan(const QString& text, const SyntaxSpan& span);

    SyntaxLanguage m_language = SyntaxLanguage::PlainText;
    QTextCharFormat m_formats[10];
    QVector<SyntaxState> m_states;
};

} // namespace qwm
