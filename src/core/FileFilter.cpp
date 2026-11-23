// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "FileFilter.h"

#include <QFile>
#include <QFileInfo>
#include <QObject>
#include <QTextStream>

namespace qwm {

namespace {

QString normalizedPath(const QString& path)
{
    QString p = path;
    p.replace(QLatin1Char('\\'), QLatin1Char('/'));
    while (p.startsWith(QStringLiteral("./")))
        p.remove(0, 2);
    return p;
}

QString wildcardToRegexPattern(const QString& wildcard)
{
    QString result = QRegularExpression::wildcardToRegularExpression(wildcard);
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    result = QStringLiteral("\\A") + result + QStringLiteral("\\z");
#endif
    return result;
}

} // namespace

FileFilter::FileFilter(const QStringList& patterns, bool caseSensitive)
    : m_rawPatterns(patterns), m_caseSensitive(caseSensitive)
{
    rebuild();
}

FileFilter FileFilter::fromString(const QString& text, bool caseSensitive)
{
    QStringList patterns;
    const QStringList lines = text.split(QLatin1Char('\n'));
    for (const QString& line : lines) {
        const QStringList parts = line.split(QLatin1Char(';'));
        for (const QString& part : parts) {
            const QString trimmed = part.trimmed();
            if (!trimmed.isEmpty() && !trimmed.startsWith(QLatin1Char('#')))
                patterns.append(trimmed);
        }
    }
    return FileFilter(patterns, caseSensitive);
}

FileFilter FileFilter::fromFile(const QString& path, bool caseSensitive, QString* error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        if (error)
            *error = QObject::tr("Cannot read filter file: %1").arg(path);
        return FileFilter();
    }
    QTextStream stream(&file);
    const QString content = stream.readAll();
    return fromString(content, caseSensitive);
}

void FileFilter::rebuild()
{
    m_rules.clear();
    m_hasFileInclude = false;
    m_hasDirInclude = false;

    for (QString pattern : m_rawPatterns) {
        pattern = pattern.trimmed();
        if (pattern.isEmpty() || pattern.startsWith(QLatin1Char('#')))
            continue;

        Rule rule;
        if (pattern.startsWith(QStringLiteral("f:"), Qt::CaseInsensitive)) {
            rule.directory = false;
            pattern.remove(0, 2);
        } else if (pattern.startsWith(QStringLiteral("d:"), Qt::CaseInsensitive)) {
            rule.directory = true;
            pattern.remove(0, 2);
        }

        if (pattern.startsWith(QLatin1Char('!'))) {
            rule.include = false;
            pattern.remove(0, 1);
        } else if (pattern.startsWith(QLatin1Char('\\'))) {
            pattern.remove(0, 1); // 转义：后续字符按字面量处理
        }

        pattern = normalizedPath(pattern);
        if (pattern.isEmpty())
            continue;

        QRegularExpression::PatternOptions flags = QRegularExpression::NoPatternOption;
        if (!m_caseSensitive)
            flags |= QRegularExpression::CaseInsensitiveOption;
        rule.pattern = pattern;
        rule.regex = QRegularExpression(wildcardToRegexPattern(pattern), flags);
        if (!rule.regex.isValid())
            continue;

        if (rule.include) {
            if (rule.directory)
                m_hasDirInclude = true;
            else
                m_hasFileInclude = true;
        }
        m_rules.append(rule);
    }
}

bool FileFilter::matches(const Rule& rule, const QString& name,
                         const QString& relativePath) const
{
    if (rule.regex.match(name).hasMatch())
        return true;
    if (!relativePath.isEmpty()) {
        const QString rel = normalizedPath(relativePath);
        if (rule.regex.match(rel).hasMatch())
            return true;
        // 带目录的掩码同时允许匹配相对路径后缀（如 */generated/*）
        if (rule.regex.match(QLatin1Char('/') + rel).hasMatch())
            return true;
    }
    return false;
}

bool FileFilter::isFileAllowed(const QString& fileName, const QString& relativePath) const
{
    bool included = !m_hasFileInclude;
    bool excluded = false;

    for (const Rule& rule : m_rules) {
        if (rule.directory)
            continue;
        if (!matches(rule, fileName, relativePath))
            continue;
        if (rule.include)
            included = true;
        else
            excluded = true;
    }
    return included && !excluded;
}

bool FileFilter::isDirectoryAllowed(const QString& dirName, const QString& relativePath) const
{
    bool included = !m_hasDirInclude;
    bool excluded = false;

    for (const Rule& rule : m_rules) {
        if (!rule.directory)
            continue;
        if (!matches(rule, dirName, relativePath))
            continue;
        if (rule.include)
            included = true;
        else
            excluded = true;
    }
    return included && !excluded;
}

QString FileFilter::toString() const
{
    return m_rawPatterns.join(QLatin1Char('\n'));
}

} // namespace qwm
