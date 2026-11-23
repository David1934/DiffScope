// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QRegularExpression>
#include <QString>
#include <QStringList>
#include <QVector>

namespace qwm {

// WinMerge 风格的文件过滤器。
//
// 语法：
//   f:*.cpp          只比较 cpp 文件（存在任意 f: 包含规则时，其他文件被排除）
//   f:!*.obj         排除 obj 文件
//   d:build          只进入 build 目录（存在任意 d: 包含规则时，其他目录被排除）
//   d:!.git          跳过 .git 目录
//   f:\!literal.txt  以反斜杠转义，表示字面量
// 多个规则可以用换行或分号分隔。
class FileFilter
{
public:
    FileFilter() = default;
    explicit FileFilter(const QStringList& patterns, bool caseSensitive = false);

    static FileFilter fromString(const QString& text, bool caseSensitive = false);
    static FileFilter fromFile(const QString& path, bool caseSensitive = false,
                               QString* error = nullptr);

    bool isEmpty() const { return m_rules.isEmpty(); }
    bool hasFileRules() const { return m_hasFileInclude; }
    bool hasDirectoryRules() const { return m_hasDirInclude; }
    bool caseSensitive() const { return m_caseSensitive; }
    void setCaseSensitive(bool value) { m_caseSensitive = value; rebuild(); }

    // fileName 用于匹配，relativePath 提供路径形式（'/' 分隔）供带目录的掩码使用。
    bool isFileAllowed(const QString& fileName,
                       const QString& relativePath = QString()) const;
    bool isDirectoryAllowed(const QString& dirName,
                            const QString& relativePath = QString()) const;

    QStringList rawPatterns() const { return m_rawPatterns; }
    QString toString() const;

private:
    struct Rule {
        bool directory = false;
        bool include = true;
        QString pattern;
        QRegularExpression regex;
    };

    void rebuild();
    bool matches(const Rule& rule, const QString& name, const QString& relativePath) const;

    QVector<Rule> m_rules;
    QStringList m_rawPatterns;
    bool m_caseSensitive = false;
    bool m_hasFileInclude = false;
    bool m_hasDirInclude = false;
};

} // namespace qwm
