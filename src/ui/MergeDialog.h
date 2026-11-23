// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "core/MergeEngine.h"

#include <QDialog>
#include <QStringList>
#include <QVector>

class QCheckBox;
class QLabel;
class QListWidget;
class QPlainTextEdit;
class QPushButton;

namespace qwm {

// 三路合并对话框：base / left / right 三栏输入，冲突列表逐项解决，
// 底部实时预览合并结果并可另存。
class MergeDialog : public QDialog
{
    Q_OBJECT

public:
    explicit MergeDialog(QWidget* parent = nullptr);

    bool openFiles(const QString& basePath, const QString& leftPath,
                   const QString& rightPath, QString* error = nullptr);
    bool loadTexts(const QString& baseText, const QString& leftText,
                   const QString& rightText,
                   const QString& baseName = QStringLiteral("Base"),
                   const QString& leftName = QStringLiteral("Left"),
                   const QString& rightName = QStringLiteral("Right"));

    QString mergedText() const;
    int unresolvedCount() const;

public slots:
    bool saveResult(const QString& path, QString* error = nullptr);
    void saveResultAs();

private slots:
    void rebuild();
    void onConflictSelected(int index);
    void useLeft();
    void useRight();
    void useBoth();
    void resetConflict();

private:
    void buildUi();
    void populateConflicts(int keepSelection = -1);
    void updatePreview();
    void scrollToLine(QPlainTextEdit* editor, int line);

    QPlainTextEdit* m_base = nullptr;
    QPlainTextEdit* m_left = nullptr;
    QPlainTextEdit* m_right = nullptr;
    QPlainTextEdit* m_merged = nullptr;
    QListWidget* m_conflicts = nullptr;
    QLabel* m_summary = nullptr;
    QLabel* m_status = nullptr;
    QPushButton* m_useLeft = nullptr;
    QPushButton* m_useRight = nullptr;
    QPushButton* m_useBoth = nullptr;
    QPushButton* m_reset = nullptr;
    QCheckBox* m_markers = nullptr;

    QStringList m_baseLines;
    QStringList m_leftLines;
    QStringList m_rightLines;
    QString m_basePath;
    QString m_leftPath;
    QString m_rightPath;
    QString m_baseName = QStringLiteral("Base");
    QString m_leftName = QStringLiteral("Left");
    QString m_rightName = QStringLiteral("Right");

    QVector<MergeChoice> m_choices;
    MergeEngine::Result m_result;
};

} // namespace qwm
