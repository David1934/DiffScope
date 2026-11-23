// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "core/TableCompareEngine.h"

#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QSpinBox;
class QTableWidget;

namespace qwm {

// CSV / TSV 表格比较视图：左右两个表格，按行同步选择，差异单元格着色。
class TableCompareView : public QWidget
{
    Q_OBJECT

public:
    explicit TableCompareView(QWidget* parent = nullptr);

    bool openFiles(const QString& leftPath, const QString& rightPath,
                   QString* error = nullptr);
    bool loadTexts(const QString& leftText, const QString& rightText,
                   const QString& leftName = QStringLiteral("Left"),
                   const QString& rightName = QStringLiteral("Right"));

    void setOptions(const TableCompareOptions& options);
    TableCompareOptions options() const { return m_options; }
    void refresh();

    QString leftPath() const { return m_leftPath; }
    QString rightPath() const { return m_rightPath; }

signals:
    void statusMessage(const QString& message);

private:
    void buildUi();
    void populateTables();
    void syncCurrentCell(bool fromLeft, int row, int column);
    void applyOptionsFromControls();

    QTableWidget* m_leftTable = nullptr;
    QTableWidget* m_rightTable = nullptr;
    QLabel* m_summary = nullptr;
    QLineEdit* m_delimiterEdit = nullptr;
    QLineEdit* m_quoteEdit = nullptr;
    QCheckBox* m_headerCheck = nullptr;
    QSpinBox* m_keyColumnSpin = nullptr;

    TableCompareOptions m_options;
    TableDiffResult m_result;
    QString m_leftText;
    QString m_rightText;
    QString m_leftPath;
    QString m_rightPath;
    QString m_leftName;
    QString m_rightName;
    bool m_syncing = false;
};

} // namespace qwm
