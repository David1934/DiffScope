// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QChar>
#include <QString>
#include <QStringList>
#include <QVector>

namespace qwm {

struct TableCompareOptions {
    QChar delimiter = QLatin1Char(',');
    QChar quote = QLatin1Char('"');
    bool hasHeader = true;
    bool ignoreCase = false;
    bool ignoreWhitespace = true;
    int keyColumn = -1;   // >=0 时按该列键值对齐，而不是按行序对齐
};

struct TableCellDiff {
    QString left;
    QString right;
    bool different = false;
};

struct TableRowDiff {
    int leftRow = -1;    // 1 基行号（不含表头），-1 表示该侧不存在
    int rightRow = -1;
    bool leftOnly = false;
    bool rightOnly = false;
    bool equal = false;
    bool header = false;
    QVector<TableCellDiff> cells;
};

struct TableDiffResult {
    QVector<TableRowDiff> rows;
    QStringList leftHeader;
    QStringList rightHeader;
    bool headerDifferent = false;
    int leftRowCount = 0;
    int rightRowCount = 0;
    int changedRows = 0;
    int leftOnlyRows = 0;
    int rightOnlyRows = 0;
    int changedCells = 0;

    bool identical() const
    {
        return !headerDifferent && changedRows == 0
            && leftOnlyRows == 0 && rightOnlyRows == 0;
    }

    int columnCount() const;
};

// CSV/TSV 表格比较。
class TableCompareEngine
{
public:
    static QVector<QStringList> parse(const QString& text,
                                      const TableCompareOptions& options,
                                      QString* error = nullptr);

    static bool load(const QString& path,
                     QVector<QStringList>* rows,
                     const TableCompareOptions& options,
                     QString* error = nullptr);

    static QString serialize(const QVector<QStringList>& rows,
                             const TableCompareOptions& options);

    static TableDiffResult compare(const QVector<QStringList>& left,
                                   const QVector<QStringList>& right,
                                   const TableCompareOptions& options);

    static TableDiffResult compareText(const QString& left,
                                       const QString& right,
                                       const TableCompareOptions& options);
};

} // namespace qwm
