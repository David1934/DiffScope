// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "BuiltinPlugins.h"
#include "Settings.h"

#include <QFileInfo>
#include <QObject>
#include <QPair>
#include <QRegularExpression>

#include <utility>

namespace qwm {

namespace {

QStringList cLikeExtensions()
{
    return {QStringLiteral("c"), QStringLiteral("h"), QStringLiteral("cc"),
            QStringLiteral("cpp"), QStringLiteral("cxx"), QStringLiteral("hpp"),
            QStringLiteral("hh"), QStringLiteral("hxx"), QStringLiteral("cs"),
            QStringLiteral("java"), QStringLiteral("js"), QStringLiteral("ts"),
            QStringLiteral("jsx"), QStringLiteral("tsx")};
}

class BuiltinPluginBase : public IFilePlugin
{
public:
    explicit BuiltinPluginBase(QString name, bool defaultEnabled)
        : m_name(std::move(name))
    {
        m_enabled = Settings::instance()
                        .value(QStringLiteral("Plugins/%1/enabled").arg(m_name), defaultEnabled)
                        .toBool();
    }

    QString name() const override { return m_name; }
    QString version() const override { return QStringLiteral("1.0"); }

    bool isEnabled() const override { return m_enabled; }
    void setEnabled(bool enabled) override
    {
        m_enabled = enabled;
        Settings::instance().setValue(QStringLiteral("Plugins/%1/enabled").arg(m_name), enabled);
    }

protected:
    QString m_name;
    bool m_enabled = false;
};

class IgnoreCommentsPlugin : public BuiltinPluginBase
{
public:
    IgnoreCommentsPlugin()
        : BuiltinPluginBase(QStringLiteral("IgnoreComments"), false) {}

    QString description() const override
    {
        return QObject::tr("Ignore C/C++/Java/JavaScript/C# style comments during comparison");
    }

    bool supportsFile(const QString& path) const override
    {
        return cLikeExtensions().contains(QFileInfo(path).suffix().toLower());
    }

    bool prepareLines(QStringList& lines, const QString& path, QString* error) override
    {
        Q_UNUSED(path);
        Q_UNUSED(error);
        bool inBlock = false;
        for (QString& line : lines)
            line = stripComments(line, inBlock);
        return true;
    }

private:
    static QString stripComments(const QString& line, bool& inBlock)
    {
        QString out;
        out.reserve(line.size());
        bool inString = false;
        QChar quote;

        for (int i = 0; i < line.size(); ++i) {
            const QChar c = line.at(i);

            if (inBlock) {
                if (c == QLatin1Char('*') && i + 1 < line.size()
                    && line.at(i + 1) == QLatin1Char('/')) {
                    inBlock = false;
                    ++i;
                }
                continue;
            }

            if (inString) {
                out += c;
                if (c == QLatin1Char('\\') && i + 1 < line.size()) {
                    out += line.at(++i);
                    continue;
                }
                if (c == quote)
                    inString = false;
                continue;
            }

            if (c == QLatin1Char('/') && i + 1 < line.size() && line.at(i + 1) == QLatin1Char('/'))
                break;
            if (c == QLatin1Char('/') && i + 1 < line.size() && line.at(i + 1) == QLatin1Char('*')) {
                inBlock = true;
                ++i;
                continue;
            }
            if (c == QLatin1Char('"') || c == QLatin1Char('\'')) {
                inString = true;
                quote = c;
                out += c;
                continue;
            }
            out += c;
        }
        return out;
    }
};

class TrimLinePlugin : public BuiltinPluginBase
{
public:
    TrimLinePlugin()
        : BuiltinPluginBase(QStringLiteral("TrimLine"), false) {}

    QString description() const override
    {
        return QObject::tr("Ignore leading and trailing whitespace on each line");
    }

    bool prepareLines(QStringList& lines, const QString& path, QString* error) override
    {
        Q_UNUSED(path);
        Q_UNUSED(error);
        for (QString& line : lines)
            line = line.trimmed();
        return true;
    }
};

class IgnoreRegexpPlugin : public BuiltinPluginBase
{
public:
    IgnoreRegexpPlugin()
        : BuiltinPluginBase(QStringLiteral("IgnoreRegexp"), false) {}

    QString description() const override
    {
        return QObject::tr("Ignore text matching a regular expression (configure in plugin settings)");
    }

    bool prepareLines(QStringList& lines, const QString& path, QString* error) override
    {
        Q_UNUSED(path);
        const QString pattern = Settings::instance()
                                    .value(QStringLiteral("Plugins/IgnoreRegexp/pattern"))
                                    .toString();
        if (pattern.isEmpty())
            return true;

        const QRegularExpression regex(pattern);
        if (!regex.isValid()) {
            if (error)
                *error = QObject::tr("Invalid IgnoreRegexp regular expression: %1").arg(regex.errorString());
            return false;
        }
        for (QString& line : lines)
            line.remove(regex);
        return true;
    }
};

class IgnoreColumnsPlugin : public BuiltinPluginBase
{
public:
    IgnoreColumnsPlugin()
        : BuiltinPluginBase(QStringLiteral("IgnoreColumns"), false) {}

    QString description() const override
    {
        return QObject::tr("Ignore content in the given column ranges, e.g. 1-10,20-30 (configure in plugin settings)");
    }

    bool prepareLines(QStringList& lines, const QString& path, QString* error) override
    {
        Q_UNUSED(path);
        const QString config = Settings::instance()
                                   .value(QStringLiteral("Plugins/IgnoreColumns/columns"))
                                   .toString();
        if (config.trimmed().isEmpty())
            return true;

        QVector<QPair<int, int>> ranges;
        const QStringList parts = config.split(QLatin1Char(','), Qt::SkipEmptyParts);
        for (const QString& part : parts) {
            const QString trimmed = part.trimmed();
            const QStringList bounds = trimmed.split(QLatin1Char('-'));
            if (bounds.size() == 2) {
                const int from = bounds.at(0).toInt();
                const int to = bounds.at(1).toInt();
                if (from > 0 && to >= from)
                    ranges.append({from - 1, to - 1});
            } else if (bounds.size() == 1) {
                const int column = bounds.at(0).toInt();
                if (column > 0)
                    ranges.append({column - 1, column - 1});
            }
        }

        if (ranges.isEmpty()) {
            if (error)
                *error = QObject::tr("Invalid IgnoreColumns range format: %1").arg(config);
            return false;
        }

        for (QString& line : lines) {
            QString out;
            out.reserve(line.size());
            for (int i = 0; i < line.size(); ++i) {
                bool ignored = false;
                for (const auto& range : ranges) {
                    if (i >= range.first && i <= range.second) {
                        ignored = true;
                        break;
                    }
                }
                if (!ignored)
                    out += line.at(i);
            }
            line = out;
        }
        return true;
    }
};

} // namespace

QList<IFilePlugin*> createBuiltinPlugins()
{
    return {
        new IgnoreCommentsPlugin(),
        new TrimLinePlugin(),
        new IgnoreRegexpPlugin(),
        new IgnoreColumnsPlugin()
    };
}

} // namespace qwm
