// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "TableCompareEngine.h"
#include "DiffEngine.h"

#include <QFile>
#include <QHash>
#include <QObject>
#include <QSaveFile>

namespace qwm {

namespace {

QString normalizedCell(const QString& text, const TableCompareOptions& options)
{
    QString value = options.ignoreWhitespace ? text.simplified() : text;
    if (options.ignoreCase)
        value = value.toCaseFolded();
    return value;
}

TableCellDiff makeCell(const QString& left, const QString& right,
                       const TableCompareOptions& options)
{
    TableCellDiff cell;
    cell.left = left;
    cell.right = right;
    cell.different = normalizedCell(left, options) != normalizedCell(right, options);
    return cell;
}

QString rowKey(const QStringList& row, int column)
{
    if (column < 0 || column >= row.size())
        return QString();
    return row.at(column);
}

void fillRow(TableRowDiff* diff, const QStringList& left, const QStringList& right,
             int leftRow, int rightRow, const TableCompareOptions& options)
{
    diff->leftRow = leftRow;
    diff->rightRow = rightRow;
    diff->equal = true;

    const int columns = qMax(left.size(), right.size());
    diff->cells.reserve(columns);
    for (int c = 0; c < columns; ++c) {
        const QString l = c < left.size() ? left.at(c) : QString();
        const QString r = c < right.size() ? right.at(c) : QString();
        TableCellDiff cell = makeCell(l, r, options);
        if (cell.different)
            diff->equal = false;
        diff->cells.append(cell);
    }
}

bool headersDiffer(const QStringList& left, const QStringList& right,
                   const TableCompareOptions& options)
{
    const int columns = qMax(left.size(), right.size());
    for (int c = 0; c < columns; ++c) {
        const QString l = c < left.size() ? left.at(c) : QString();
        const QString r = c < right.size() ? right.at(c) : QString();
        if (normalizedCell(l, options) != normalizedCell(r, options))
            return true;
    }
    return false;
}

} // namespace

int TableDiffResult::columnCount() const
{
    int columns = qMax(leftHeader.size(), rightHeader.size());
    for (const TableRowDiff& row : rows)
        columns = qMax(columns, int(row.cells.size()));
    return columns;
}

QVector<QStringList> TableCompareEngine::parse(const QString& text,
                                               const TableCompareOptions& options,
                                               QString* error)
{
    QVector<QStringList> rows;
    QStringList row;
    QString field;
    bool inQuotes = false;
    bool fieldStarted = false;

    for (int i = 0; i < text.size(); ++i) {
        const QChar c = text.at(i);

        if (inQuotes) {
            if (c == options.quote) {
                if (i + 1 < text.size() && text.at(i + 1) == options.quote) {
                    field.append(c);
                    ++i;
                } else {
                    inQuotes = false;
                }
            } else {
                field.append(c);
            }
            continue;
        }

        if (c == options.quote) {
            inQuotes = true;
            fieldStarted = true;
        } else if (c == options.delimiter) {
            row.append(field);
            field.clear();
            fieldStarted = true;
        } else if (c == QLatin1Char('\n')) {
            row.append(field);
            rows.append(row);
            row.clear();
            field.clear();
            fieldStarted = false;
        } else if (c == QLatin1Char('\r')) {
            continue;
        } else {
            field.append(c);
            fieldStarted = true;
        }
    }

    if (fieldStarted || !row.isEmpty() || !field.isEmpty()) {
        row.append(field);
        rows.append(row);
    }

    if (inQuotes && error)
        *error = QObject::tr("Unterminated quote in table content");
    return rows;
}

bool TableCompareEngine::load(const QString& path,
                              QVector<QStringList>* rows,
                              const TableCompareOptions& options,
                              QString* error)
{
    if (!rows)
        return false;

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QObject::tr("Cannot read table file: %1").arg(path);
        return false;
    }

    const QByteArray data = file.readAll();
    const QString text = QString::fromUtf8(data);
    *rows = parse(text, options, error);
    return true;
}

QString TableCompareEngine::serialize(const QVector<QStringList>& rows,
                                      const TableCompareOptions& options)
{
    QString out;
    for (const QStringList& row : rows) {
        QStringList fields;
        fields.reserve(row.size());
        for (QString field : row) {
            const bool needQuote = field.contains(options.delimiter)
                || field.contains(options.quote)
                || field.contains(QLatin1Char('\n'))
                || field.contains(QLatin1Char('\r'));
            if (needQuote) {
                field.replace(options.quote, QString(options.quote) + options.quote);
                field = options.quote + field + options.quote;
            }
            fields.append(field);
        }
        out += fields.join(options.delimiter);
        out += QLatin1Char('\n');
    }
    return out;
}

TableDiffResult TableCompareEngine::compare(const QVector<QStringList>& left,
                                            const QVector<QStringList>& right,
                                            const TableCompareOptions& options)
{
    TableDiffResult result;

    QVector<QStringList> leftRows = left;
    QVector<QStringList> rightRows = right;

    if (options.hasHeader && !leftRows.isEmpty()) {
        result.leftHeader = leftRows.takeFirst();
        if (!rightRows.isEmpty())
            result.rightHeader = rightRows.takeFirst();
        result.headerDifferent = headersDiffer(result.leftHeader, result.rightHeader, options);
    }

    result.leftRowCount = leftRows.size();
    result.rightRowCount = rightRows.size();

    if (options.keyColumn >= 0) {
        QHash<QString, int> rightByKey;
        for (int i = 0; i < rightRows.size(); ++i) {
            const QString key = normalizedCell(rowKey(rightRows.at(i), options.keyColumn), options);
            if (!rightByKey.contains(key))
                rightByKey.insert(key, i);
        }

        QVector<bool> consumed(rightRows.size(), false);
        for (int i = 0; i < leftRows.size(); ++i) {
            const QString key = normalizedCell(rowKey(leftRows.at(i), options.keyColumn), options);
            const auto it = rightByKey.constFind(key);
            TableRowDiff diff;
            if (it != rightByKey.constEnd() && !consumed.at(it.value())) {
                const int r = it.value();
                consumed[r] = true;
                fillRow(&diff, leftRows.at(i), rightRows.at(r), i + 1, r + 1, options);
                if (!diff.equal)
                    ++result.changedRows;
                for (const TableCellDiff& cell : diff.cells) {
                    if (cell.different)
                        ++result.changedCells;
                }
            } else {
                diff.leftRow = i + 1;
                diff.leftOnly = true;
                diff.equal = false;
                diff.cells.resize(leftRows.at(i).size());
                for (int c = 0; c < leftRows.at(i).size(); ++c)
                    diff.cells[c].left = leftRows.at(i).at(c);
                ++result.leftOnlyRows;
            }
            result.rows.append(diff);
        }

        for (int r = 0; r < rightRows.size(); ++r) {
            if (consumed.at(r))
                continue;
            TableRowDiff diff;
            diff.rightRow = r + 1;
            diff.rightOnly = true;
            diff.equal = false;
            diff.cells.resize(rightRows.at(r).size());
            for (int c = 0; c < rightRows.at(r).size(); ++c)
                diff.cells[c].right = rightRows.at(r).at(c);
            result.rows.append(diff);
            ++result.rightOnlyRows;
        }
        return result;
    }

    QStringList leftKeys;
    QStringList rightKeys;
    leftKeys.reserve(leftRows.size());
    rightKeys.reserve(rightRows.size());
    for (const QStringList& row : leftRows)
        leftKeys.append(row.join(QChar(0x0001)));
    for (const QStringList& row : rightRows)
        rightKeys.append(row.join(QChar(0x0001)));

    DiffEngine::Options diffOptions;
    diffOptions.ignoreCase = options.ignoreCase;
    diffOptions.whitespace = options.ignoreWhitespace
        ? DiffEngine::Whitespace::IgnoreChangeAmount
        : DiffEngine::Whitespace::Compare;
    diffOptions.wordLevel = false;

    const QVector<DiffBlock> blocks = DiffEngine::diffLines(leftKeys, rightKeys, diffOptions);

    for (const DiffBlock& block : blocks) {
        if (block.equal) {
            for (int k = 0; k < block.leftCount; ++k) {
                TableRowDiff diff;
                fillRow(&diff,
                        leftRows.at(block.leftStart + k),
                        rightRows.at(block.rightStart + k),
                        block.leftStart + k + 1,
                        block.rightStart + k + 1,
                        options);
                result.rows.append(diff);
            }
            continue;
        }

        const int aligned = qMin(block.leftCount, block.rightCount);
        for (int k = 0; k < aligned; ++k) {
            TableRowDiff diff;
            fillRow(&diff,
                    leftRows.at(block.leftStart + k),
                    rightRows.at(block.rightStart + k),
                    block.leftStart + k + 1,
                    block.rightStart + k + 1,
                    options);
            ++result.changedRows;
            for (const TableCellDiff& cell : diff.cells) {
                if (cell.different)
                    ++result.changedCells;
            }
            result.rows.append(diff);
        }

        for (int k = aligned; k < block.leftCount; ++k) {
            TableRowDiff diff;
            diff.leftRow = block.leftStart + k + 1;
            diff.leftOnly = true;
            diff.equal = false;
            const QStringList& row = leftRows.at(block.leftStart + k);
            diff.cells.resize(row.size());
            for (int c = 0; c < row.size(); ++c)
                diff.cells[c].left = row.at(c);
            result.rows.append(diff);
            ++result.leftOnlyRows;
        }

        for (int k = aligned; k < block.rightCount; ++k) {
            TableRowDiff diff;
            diff.rightRow = block.rightStart + k + 1;
            diff.rightOnly = true;
            diff.equal = false;
            const QStringList& row = rightRows.at(block.rightStart + k);
            diff.cells.resize(row.size());
            for (int c = 0; c < row.size(); ++c)
                diff.cells[c].right = row.at(c);
            result.rows.append(diff);
            ++result.rightOnlyRows;
        }
    }

    return result;
}

TableDiffResult TableCompareEngine::compareText(const QString& left,
                                                const QString& right,
                                                const TableCompareOptions& options)
{
    return compare(parse(left, options), parse(right, options), options);
}

} // namespace qwm
