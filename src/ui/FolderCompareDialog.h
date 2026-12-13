// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QDialog>
#include <QStringList>

class QCheckBox;
class QComboBox;
class QLineEdit;
class QListWidget;

// 文件夹历史下拉列表保留的最大条目数。
#define FOLDER_HISTORY_LIMIT 10

namespace qwm {

// “比较文件夹”对话框：选择左右两个目录，并设置是否递归、按名称排除目录。
// 点击“比较”后把递归与排除项写入 Settings，供 FolderCompareView 使用。
class FolderCompareDialog : public QDialog
{
    Q_OBJECT

public:
    explicit FolderCompareDialog(QWidget* parent = nullptr);

    QString leftFolder() const;
    QString rightFolder() const;
    QStringList excludedDirectories() const;

private slots:
    void browseLeft();
    void browseRight();
    void addExclusion();
    void removeExclusion();
    void accept() override;

private:
    void buildUi();
    void loadFromSettings();
    void addExclusionNames(const QString& text);

    QComboBox* m_leftEdit = nullptr;
    QComboBox* m_rightEdit = nullptr;
    QCheckBox* m_recursive = nullptr;
    QComboBox* m_matchScope = nullptr;
    QListWidget* m_excludedList = nullptr;
    QLineEdit* m_excludeEdit = nullptr;
};

} // namespace qwm
