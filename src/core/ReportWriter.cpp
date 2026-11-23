// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "ReportWriter.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QFile>
#include <QLocale>
#include <QSaveFile>
#include <QStringList>

namespace qwm {

namespace {

QString trReport(const char* text)
{
    return QCoreApplication::translate("ReportWriter", text);
}

bool included(DiffType type, const ReportOptions& options)
{
    switch (type) {
    case DiffType::Same:       return options.includeSame;
    case DiffType::Different:  return options.includeDifferent;
    case DiffType::LeftOnly:   return options.includeLeftOnly;
    case DiffType::RightOnly:  return options.includeRightOnly;
    case DiffType::MiddleOnly: return options.includeMiddleOnly;
    case DiffType::Conflict:   return options.includeConflict;
    case DiffType::None:       break;
    }
    return false;
}

QVector<CompareItemInfo> filtered(const QVector<CompareItemInfo>& items,
                                  const ReportOptions& options)
{
    QVector<CompareItemInfo> out;
    out.reserve(items.size());
    for (const CompareItemInfo& item : items) {
        if (included(item.type, options))
            out.append(item);
    }
    return out;
}

QString escapeHtml(const QString& text)
{
    QString value = text;
    value.replace(QLatin1Char('&'), QStringLiteral("&amp;"));
    value.replace(QLatin1Char('<'), QStringLiteral("&lt;"));
    value.replace(QLatin1Char('>'), QStringLiteral("&gt;"));
    value.replace(QLatin1Char('"'), QStringLiteral("&quot;"));
    return value;
}

QString escapeXml(const QString& text)
{
    QString value = escapeHtml(text);
    value.replace(QLatin1Char('\''), QStringLiteral("&apos;"));
    return value;
}

QString csvField(const QString& text)
{
    if (text.contains(QLatin1Char(',')) || text.contains(QLatin1Char('"'))
        || text.contains(QLatin1Char('\n')) || text.contains(QLatin1Char('\r'))) {
        QString value = text;
        value.replace(QLatin1Char('"'), QStringLiteral("\"\""));
        return QLatin1Char('"') + value + QLatin1Char('"');
    }
    return text;
}

QString formatTime(const QDateTime& time, const QString& format)
{
    return time.isValid() ? time.toString(format) : QStringLiteral("-");
}

QString sizeText(qint64 size)
{
    if (size < 0)
        return QStringLiteral("-");
    return QLocale::system().toString(size);
}

QString buildText(const QVector<CompareItemInfo>& items, const ReportOptions& options)
{
    QString out;
    out += options.title + QLatin1Char('\n');
    out += trReport("Generated: ") + QDateTime::currentDateTime().toString(options.dateFormat)
        + QLatin1Char('\n');
    if (!options.leftRoot.isEmpty())
        out += trReport("Left: ") + options.leftRoot + QLatin1Char('\n');
    if (!options.middleRoot.isEmpty())
        out += trReport("Middle: ") + options.middleRoot + QLatin1Char('\n');
    if (!options.rightRoot.isEmpty())
        out += trReport("Right: ") + options.rightRoot + QLatin1Char('\n');
    out += QLatin1Char('\n');

    for (const CompareItemInfo& item : items) {
        out += QStringLiteral("%1  [%2]")
                   .arg(item.relativePath, diffTypeName(item.type));
        if (!item.isDirectory) {
            out += trReport("  Left: ") + sizeText(item.leftSize)
                + trReport(" bytes  Right: ") + sizeText(item.rightSize) + trReport(" bytes");
        }
        out += QLatin1Char('\n');
    }
    out += trReport("\n%1 items\n").arg(items.size());
    return out;
}

QString buildCsv(const QVector<CompareItemInfo>& items, const ReportOptions& options)
{
    QString out;
    out += QStringLiteral("Relative path,Result,Type,Left size,Right size,Left modified,Right modified\n");
    for (const CompareItemInfo& item : items) {
        QStringList fields;
        fields << csvField(item.relativePath)
               << csvField(diffTypeName(item.type))
               << csvField(item.isDirectory ? QStringLiteral("Directory") : QStringLiteral("File"))
               << sizeText(item.leftSize)
               << sizeText(item.rightSize)
               << csvField(formatTime(item.leftTime, options.dateFormat))
               << csvField(formatTime(item.rightTime, options.dateFormat));
        out += fields.join(QLatin1Char(',')) + QLatin1Char('\n');
    }
    return out;
}

QString buildHtml(const QVector<CompareItemInfo>& items, const ReportOptions& options)
{
    QString html;
    html += QStringLiteral("<!DOCTYPE html>\n<html>\n<head>\n");
    html += QStringLiteral("<meta charset=\"utf-8\">\n");
    html += QStringLiteral("<title>") + escapeHtml(options.title) + QStringLiteral("</title>\n");
    html += QStringLiteral(
        "<style>"
        "body{font-family:Segoe UI,Microsoft YaHei,sans-serif;margin:24px;color:#202020;}"
        "h1{font-size:20px;margin:0 0 8px;}"
        ".meta{color:#666;font-size:12px;margin-bottom:16px;}"
        "table{border-collapse:collapse;width:100%;font-size:13px;}"
        "th,td{border:1px solid #d0d0d0;padding:6px 10px;text-align:left;}"
        "th{background:#f2f4f7;font-weight:600;}"
        "tr:nth-child(even) td{background:#fafbfc;}"
        ".same{color:#2f7d32;}.different{color:#b26a00;}.leftonly{color:#1565c0;}"
        ".rightonly{color:#6a1b9a;}.conflict{color:#c62828;font-weight:600;}"
        "</style>\n</head>\n<body>\n");

    html += QStringLiteral("<h1>") + escapeHtml(options.title) + QStringLiteral("</h1>\n");
    html += trReport("<div class=\"meta\">Generated: ")
        + QDateTime::currentDateTime().toString(options.dateFormat);
    if (!options.leftRoot.isEmpty())
        html += trReport(" &nbsp;|&nbsp; Left: ") + escapeHtml(options.leftRoot);
    if (!options.middleRoot.isEmpty())
        html += trReport(" &nbsp;|&nbsp; Middle: ") + escapeHtml(options.middleRoot);
    if (!options.rightRoot.isEmpty())
        html += trReport(" &nbsp;|&nbsp; Right: ") + escapeHtml(options.rightRoot);
    html += QStringLiteral("</div>\n<table>\n<thead><tr>")
        + trReport("<th>Relative Path</th><th>Result</th><th>Left Size</th><th>Right Size</th>"
                   "<th>Left Modified</th><th>Right Modified</th></tr></thead>\n<tbody>\n");

    for (const CompareItemInfo& item : items) {
        QString css;
        switch (item.type) {
        case DiffType::Same:       css = QStringLiteral("same"); break;
        case DiffType::Different:  css = QStringLiteral("different"); break;
        case DiffType::LeftOnly:   css = QStringLiteral("leftonly"); break;
        case DiffType::RightOnly:  css = QStringLiteral("rightonly"); break;
        case DiffType::Conflict:   css = QStringLiteral("conflict"); break;
        default: break;
        }

        html += QStringLiteral("<tr><td>") + escapeHtml(item.relativePath) + QStringLiteral("</td>");
        html += QStringLiteral("<td class=\"") + css + QStringLiteral("\">")
            + escapeHtml(diffTypeName(item.type)) + QStringLiteral("</td>");
        html += QStringLiteral("<td>") + sizeText(item.leftSize) + QStringLiteral("</td>");
        html += QStringLiteral("<td>") + sizeText(item.rightSize) + QStringLiteral("</td>");
        html += QStringLiteral("<td>") + formatTime(item.leftTime, options.dateFormat) + QStringLiteral("</td>");
        html += QStringLiteral("<td>") + formatTime(item.rightTime, options.dateFormat) + QStringLiteral("</td>");
        html += QStringLiteral("</tr>\n");
    }

    html += QStringLiteral("</tbody>\n</table>\n");
    html += trReport("<p class=\"meta\">%1 items</p>\n").arg(items.size());
    html += QStringLiteral("</body>\n</html>\n");
    return html;
}

QString buildXml(const QVector<CompareItemInfo>& items, const ReportOptions& options)
{
    QString xml;
    xml += QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n");
    xml += QStringLiteral("<report title=\"") + escapeXml(options.title)
        + QStringLiteral("\" generated=\"")
        + QDateTime::currentDateTime().toString(Qt::ISODate)
        + QStringLiteral("\">\n");
    xml += QStringLiteral("  <left>") + escapeXml(options.leftRoot) + QStringLiteral("</left>\n");
    if (!options.middleRoot.isEmpty())
        xml += QStringLiteral("  <middle>") + escapeXml(options.middleRoot) + QStringLiteral("</middle>\n");
    xml += QStringLiteral("  <right>") + escapeXml(options.rightRoot) + QStringLiteral("</right>\n");

    for (const CompareItemInfo& item : items) {
        xml += QStringLiteral("  <item path=\"") + escapeXml(item.relativePath)
            + QStringLiteral("\" result=\"") + escapeXml(diffTypeName(item.type))
            + QStringLiteral("\" directory=\"") + (item.isDirectory ? QStringLiteral("true") : QStringLiteral("false"))
            + QStringLiteral("\" leftSize=\"") + QString::number(item.leftSize)
            + QStringLiteral("\" rightSize=\"") + QString::number(item.rightSize)
            + QStringLiteral("\" leftModified=\"") + item.leftTime.toString(Qt::ISODate)
            + QStringLiteral("\" rightModified=\"") + item.rightTime.toString(Qt::ISODate)
            + QStringLiteral("\" />\n");
    }
    xml += QStringLiteral("</report>\n");
    return xml;
}

} // namespace

QString ReportWriter::generate(ReportFormat format,
                               const QVector<CompareItemInfo>& items,
                               const ReportOptions& options)
{
    const QVector<CompareItemInfo> selected = filtered(items, options);
    switch (format) {
    case ReportFormat::Csv:  return buildCsv(selected, options);
    case ReportFormat::Html: return buildHtml(selected, options);
    case ReportFormat::Xml:  return buildXml(selected, options);
    case ReportFormat::Text: break;
    }
    return buildText(selected, options);
}

bool ReportWriter::save(const QString& path,
                        ReportFormat format,
                        const QVector<CompareItemInfo>& items,
                        const ReportOptions& options,
                        QString* error)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        if (error)
            *error = trReport("Cannot write report file: %1").arg(path);
        return false;
    }
    const QByteArray data = generate(format, items, options).toUtf8();
    if (file.write(data) != data.size()) {
        if (error)
            *error = trReport("Failed to write report: %1").arg(path);
        return false;
    }
    if (!file.commit()) {
        if (error)
            *error = trReport("Failed to commit report file: %1").arg(path);
        return false;
    }
    return true;
}

QString ReportWriter::formatName(ReportFormat format)
{
    switch (format) {
    case ReportFormat::Csv:  return QStringLiteral("CSV");
    case ReportFormat::Html: return QStringLiteral("HTML");
    case ReportFormat::Xml:  return QStringLiteral("XML");
    case ReportFormat::Text: break;
    }
    return QStringLiteral("Text");
}

ReportFormat ReportWriter::formatFromName(const QString& name)
{
    const QString lower = name.trimmed().toLower();
    if (lower == QStringLiteral("csv"))
        return ReportFormat::Csv;
    if (lower == QStringLiteral("html"))
        return ReportFormat::Html;
    if (lower == QStringLiteral("xml"))
        return ReportFormat::Xml;
    return ReportFormat::Text;
}

QString ReportWriter::fileFilterFor(ReportFormat format)
{
    switch (format) {
    case ReportFormat::Csv:  return trReport("CSV files (*.csv)");
    case ReportFormat::Html: return trReport("HTML files (*.html *.htm)");
    case ReportFormat::Xml:  return trReport("XML files (*.xml)");
    case ReportFormat::Text: break;
    }
    return trReport("Text files (*.txt)");
}

} // namespace qwm
