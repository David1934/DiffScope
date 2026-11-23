// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "TableCompareView.h"
#include "Theme.h"
#include "core/Settings.h"
#include "core/TextDocument.h"

#include <QCheckBox>
#include <QColor>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPalette>
#include <QSpinBox>
#include <QSplitter>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

namespace qwm {

TableCompareView::TableCompareView(QWidget* parent)
    : QWidget(parent)
{
    buildUi();
    applyOptionsFromControls();
}

void TableCompareView::buildUi()
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(4);

    m_summary = new QLabel(tr("Select two CSV/TSV files to compare."), this);
    layout->addWidget(m_summary);

    auto* optionsBar = new QHBoxLayout;
    const Settings& settings = Settings::instance();

    optionsBar->addWidget(new QLabel(tr("Delimiter:"), this));
    m_delimiterEdit = new QLineEdit(this);
    m_delimiterEdit->setMaximumWidth(50);
    m_delimiterEdit->setText(settings.tableDelimiter());
    m_delimiterEdit->setPlaceholderText(QStringLiteral(","));
    optionsBar->addWidget(m_delimiterEdit);

    optionsBar->addWidget(new QLabel(tr("Quote:"), this));
    m_quoteEdit = new QLineEdit(this);
    m_quoteEdit->setMaximumWidth(50);
    m_quoteEdit->setText(settings.tableQuote());
    m_quoteEdit->setPlaceholderText(QStringLiteral("\""));
    optionsBar->addWidget(m_quoteEdit);

    m_headerCheck = new QCheckBox(tr("First row is header"), this);
    m_headerCheck->setChecked(settings.tableHasHeader());
    optionsBar->addWidget(m_headerCheck);

    optionsBar->addWidget(new QLabel(tr("Key column:"), this));
    m_keyColumnSpin = new QSpinBox(this);
    m_keyColumnSpin->setRange(-1, 999);
    m_keyColumnSpin->setSpecialValueText(tr("None"));
    m_keyColumnSpin->setValue(settings.tableKeyColumn());
    optionsBar->addWidget(m_keyColumnSpin);
    optionsBar->addStretch(1);
    layout->addLayout(optionsBar);

    const auto onChanged = [this]() { applyOptionsFromControls(); };
    connect(m_delimiterEdit, &QLineEdit::editingFinished, this, onChanged);
    connect(m_quoteEdit, &QLineEdit::editingFinished, this, onChanged);
    connect(m_headerCheck, &QCheckBox::toggled, this, onChanged);
    connect(m_keyColumnSpin, &QSpinBox::valueChanged, this, onChanged);

    auto* splitter = new QSplitter(Qt::Horizontal, this);
    m_leftTable = new QTableWidget(splitter);
    m_rightTable = new QTableWidget(splitter);
    for (QTableWidget* table : {m_leftTable, m_rightTable}) {
        table->setEditTriggers(QAbstractItemView::NoEditTriggers);
        table->setSelectionBehavior(QAbstractItemView::SelectItems);
        table->setAlternatingRowColors(true);
        table->horizontalHeader()->setStretchLastSection(true);
        table->verticalHeader()->setDefaultSectionSize(20);
    }
    splitter->addWidget(m_leftTable);
    splitter->addWidget(m_rightTable);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 1);
    layout->addWidget(splitter, 1);

    connect(m_leftTable, &QTableWidget::currentCellChanged, this,
            [this](int row, int column, int, int) {
                syncCurrentCell(true, row, column);
            });
    connect(m_rightTable, &QTableWidget::currentCellChanged, this,
            [this](int row, int column, int, int) {
                syncCurrentCell(false, row, column);
            });
}

void TableCompareView::syncCurrentCell(bool fromLeft, int row, int column)
{
    if (m_syncing)
        return;
    m_syncing = true;
    QTableWidget* other = fromLeft ? m_rightTable : m_leftTable;
    if (row >= 0 && row < other->rowCount()) {
        other->setCurrentCell(row, qBound(0, column, qMax(0, other->columnCount() - 1)));
    }
    m_syncing = false;
}

bool TableCompareView::openFiles(const QString& leftPath, const QString& rightPath,
                                 QString* error)
{
    TextDocument leftDoc;
    TextDocument rightDoc;
    if (!leftDoc.load(leftPath, error) || !rightDoc.load(rightPath, error))
        return false;
    if (leftDoc.isBinary() || rightDoc.isBinary()) {
        if (error)
            *error = tr("Binary files cannot be compared as tables.");
        return false;
    }

    m_leftPath = leftPath;
    m_rightPath = rightPath;
    m_leftName = leftDoc.displayName();
    m_rightName = rightDoc.displayName();
    m_leftText = TextDocument::joinLines(leftDoc.lines(), QStringLiteral("\n"));
    m_rightText = TextDocument::joinLines(rightDoc.lines(), QStringLiteral("\n"));
    refresh();
    return true;
}

bool TableCompareView::loadTexts(const QString& leftText, const QString& rightText,
                                 const QString& leftName, const QString& rightName)
{
    m_leftPath.clear();
    m_rightPath.clear();
    m_leftName = leftName;
    m_rightName = rightName;
    m_leftText = leftText;
    m_rightText = rightText;
    refresh();
    return true;
}

void TableCompareView::setOptions(const TableCompareOptions& options)
{
    m_options = options;
    refresh();
}

void TableCompareView::applyOptionsFromControls()
{
    if (!m_delimiterEdit)
        return;
    const QString delimiter = m_delimiterEdit->text();
    const QString quote = m_quoteEdit->text();
    m_options.delimiter = delimiter.isEmpty() ? QLatin1Char(',') : delimiter.at(0);
    m_options.quote = quote.isEmpty() ? QLatin1Char('"') : quote.at(0);
    m_options.hasHeader = m_headerCheck->isChecked();
    m_options.keyColumn = m_keyColumnSpin->value();

    Settings& settings = Settings::instance();
    settings.setTableDelimiter(delimiter);
    settings.setTableQuote(quote);
    settings.setTableHasHeader(m_options.hasHeader);
    settings.setTableKeyColumn(m_options.keyColumn);

    refresh();
}

void TableCompareView::refresh()
{
    if (m_leftText.isNull() && m_rightText.isNull())
        return;

    m_result = TableCompareEngine::compareText(m_leftText, m_rightText, m_options);
    populateTables();

    if (m_result.identical()) {
        m_summary->setText(tr("%1 ↔ %2: table contents are identical (%3 rows)")
                               .arg(m_leftName, m_rightName)
                               .arg(m_result.leftRowCount));
    } else {
        m_summary->setText(tr("%1 ↔ %2: %3 lines differ, %4 lines left only, %5 lines right only, %6 cells differ")
                               .arg(m_leftName, m_rightName)
                               .arg(m_result.changedRows)
                               .arg(m_result.leftOnlyRows)
                               .arg(m_result.rightOnlyRows)
                               .arg(m_result.changedCells));
    }
    emit statusMessage(m_summary->text());
}

void TableCompareView::populateTables()
{
    const int columns = qMax(1, m_result.columnCount());
    const int rows = m_result.rows.size();

    m_leftTable->clear();
    m_rightTable->clear();
    m_leftTable->setColumnCount(columns);
    m_rightTable->setColumnCount(columns);
    m_leftTable->setRowCount(rows);
    m_rightTable->setRowCount(rows);

    QStringList leftHeader;
    QStringList rightHeader;
    for (int c = 0; c < columns; ++c) {
        leftHeader.append(c < m_result.leftHeader.size()
                              ? m_result.leftHeader.at(c)
                              : tr("Column %1").arg(c + 1));
        rightHeader.append(c < m_result.rightHeader.size()
                               ? m_result.rightHeader.at(c)
                               : tr("Column %1").arg(c + 1));
    }
    m_leftTable->setHorizontalHeaderLabels(leftHeader);
    m_rightTable->setHorizontalHeaderLabels(rightHeader);

    const QColor changedColor = Theme::color(QStringLiteral("folderDifferent"));
    const QColor leftOnlyColor = Theme::color(QStringLiteral("folderLeftOnly"));
    const QColor rightOnlyColor = Theme::color(QStringLiteral("folderRightOnly"));

    for (int r = 0; r < rows; ++r) {
        const TableRowDiff& row = m_result.rows.at(r);
        m_leftTable->setVerticalHeaderItem(
            r, new QTableWidgetItem(row.leftRow > 0 ? QString::number(row.leftRow)
                                                    : QString()));
        m_rightTable->setVerticalHeaderItem(
            r, new QTableWidgetItem(row.rightRow > 0 ? QString::number(row.rightRow)
                                                     : QString()));

        for (int c = 0; c < columns; ++c) {
            const TableCellDiff cell =
                c < row.cells.size() ? row.cells.at(c) : TableCellDiff();
            auto* leftItem = new QTableWidgetItem(cell.left);
            auto* rightItem = new QTableWidgetItem(cell.right);
            m_leftTable->setItem(r, c, leftItem);
            m_rightTable->setItem(r, c, rightItem);

            if (row.leftOnly) {
                leftItem->setBackground(leftOnlyColor);
            } else if (row.rightOnly) {
                rightItem->setBackground(rightOnlyColor);
            } else if (cell.different) {
                leftItem->setBackground(changedColor);
                rightItem->setBackground(changedColor);
            }
        }
    }

    m_leftTable->resizeColumnsToContents();
    m_rightTable->resizeColumnsToContents();
}

} // namespace qwm
