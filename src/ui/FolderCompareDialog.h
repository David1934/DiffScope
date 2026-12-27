// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QDialog>
#include <QPoint>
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

    // 将拖入的文件夹路径填入输入框：两个文件夹依次填入左、右两侧；
    // 单个文件夹按 preferredSide（0 左、1 右，其他默认左侧）覆盖对应输入框。
    void setFolderPaths(const QStringList& paths, int preferredSide = -1);
    // 根据拖放落点的全局坐标判断落入左侧(0)还是右侧(1)输入框区域。
    int dropSideAt(const QPoint& globalPos) const;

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
    QWidget* m_leftRow = nullptr;
    QWidget* m_rightRow = nullptr;
    QCheckBox* m_recursive = nullptr;
    QComboBox* m_matchScope = nullptr;
    QListWidget* m_excludedList = nullptr;
    QLineEdit* m_excludeEdit = nullptr;
};

} // namespace qwm
