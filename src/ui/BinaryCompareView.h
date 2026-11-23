// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QByteArray>
#include <QPlainTextEdit>
#include <QVector>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;

namespace qwm {

// 二进制比较视图：十六进制双栏显示，差异行着色与双向滚动同步。
class BinaryCompareView : public QWidget
{
    Q_OBJECT

public:
    explicit BinaryCompareView(QWidget* parent = nullptr);

    bool openFiles(const QString& leftPath, const QString& rightPath,
                   QString* error = nullptr);

    QString leftPath() const { return m_leftPath; }
    QString rightPath() const { return m_rightPath; }
    int differenceCount() const { return m_diffRows.size(); }

public slots:
    void refresh();
    void goToNextDiff();
    void goToPreviousDiff();

signals:
    void statusMessage(const QString& message);

private:
    void buildUi();
    void populate();
    void updateHighlights();
    void navigate(int rowIndex);
    void applyViewOptions();

    QPlainTextEdit* m_left = nullptr;
    QPlainTextEdit* m_right = nullptr;
    QLabel* m_info = nullptr;
    QComboBox* m_bytesCombo = nullptr;
    QComboBox* m_radixCombo = nullptr;
    QCheckBox* m_bigEndian = nullptr;

    int m_bytesPerRow = 16;
    int m_offsetRadix = 16;
    bool m_useBigEndian = false;

    QString m_leftPath;
    QString m_rightPath;
    QByteArray m_leftData;
    QByteArray m_rightData;
    QVector<QString> m_rows;
    QVector<int> m_diffRows;
    int m_currentRow = -1;
    bool m_syncing = false;
};

} // namespace qwm
