// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QChar>
#include <QString>
#include <QStringList>
#include <QVector>

namespace qwm {

enum class SyntaxLanguage {
    PlainText,
    Cpp,
    CSharp,
    Java,
    JavaScript,
    TypeScript,
    Python,
    Shell,
    Html,
    Xml,
    Css,
    Json,
    Sql,
    Pascal,
    Batch,
    Makefile,
    Ini,
    CMake
};

enum class SyntaxStyle {
    Text,
    Comment,
    String,
    Keyword,
    Type,
    Number,
    Preprocessor,
    Operator,
    Tag,
    Attribute
};

struct SyntaxSpan {
    int start = 0;
    int length = 0;
    SyntaxStyle style = SyntaxStyle::Text;
};

// 跨行词法状态（块注释、多行字符串）。
struct SyntaxState {
    bool inBlockComment = false;
    QString blockEnd;
    QString multilineStringEnd;
};

// 轻量级语法高亮：按行返回需要着色的片段，UI 层负责映射为格式。
class SyntaxManager
{
public:
    static SyntaxLanguage languageForFile(const QString& pathOrName);
    static QString languageName(SyntaxLanguage language);
    static QStringList supportedExtensions();

    static QVector<SyntaxSpan> tokenizeLine(const QString& line,
                                            SyntaxLanguage language,
                                            SyntaxState& state);

    static QStringList keywords(SyntaxLanguage language);
};

} // namespace qwm
