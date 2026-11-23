// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "DiffTypes.h"

#include <QString>
#include <QVector>

namespace qwm {

enum class ReportFormat {
    Text,
    Csv,
    Html,
    Xml
};

struct ReportOptions {
    QString title = QStringLiteral("DiffScope 比较报告");
    QString leftRoot;
    QString middleRoot;
    QString rightRoot;
    bool includeSame = false;
    bool includeLeftOnly = true;
    bool includeRightOnly = true;
    bool includeMiddleOnly = true;
    bool includeDifferent = true;
    bool includeConflict = true;
    QString dateFormat = QStringLiteral("yyyy-MM-dd HH:mm:ss");
};

class ReportWriter
{
public:
    static QString generate(ReportFormat format,
                            const QVector<CompareItemInfo>& items,
                            const ReportOptions& options = ReportOptions());

    static bool save(const QString& path,
                     ReportFormat format,
                     const QVector<CompareItemInfo>& items,
                     const ReportOptions& options = ReportOptions(),
                     QString* error = nullptr);

    static QString formatName(ReportFormat format);
    static ReportFormat formatFromName(const QString& name);
    static QString fileFilterFor(ReportFormat format);
};

} // namespace qwm
