// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "FolderCompareDialog.h"

#include "core/Settings.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMessageBox>
#include <QPair>
#include <QPushButton>
#include <QRegularExpression>
#include <QVBoxLayout>

namespace qwm {

FolderCompareDialog::FolderCompareDialog(QWidget* parent)
    : QDialog(parent)
{
    buildUi();
    loadFromSettings();
}

void FolderCompareDialog::buildUi()
{
    setWindowTitle(tr("Compare Folders"));
    resize(560, 420);

    auto* layout = new QVBoxLayout(this);

    auto* foldersGroup = new QGroupBox(tr("Folders"), this);
    auto* foldersForm = new QFormLayout(foldersGroup);

    auto makeFolderRow = [foldersGroup](QComboBox** combo) {
        auto* row = new QWidget(foldersGroup);
        auto* rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(0, 0, 0, 0);
        auto* folderCombo = new QComboBox(row);
        // 可编辑：既能从历史下拉中选择，也能直接输入或粘贴路径。
        folderCombo->setEditable(true);
        folderCombo->setInsertPolicy(QComboBox::NoInsert);
        folderCombo->setMaxVisibleItems(FOLDER_HISTORY_LIMIT);
        auto* browse = new QPushButton(tr("Browse..."), row);
        rowLayout->addWidget(folderCombo, 1);
        rowLayout->addWidget(browse);
        *combo = folderCombo;
        return qMakePair(row, browse);
    };

    const QPair<QWidget*, QPushButton*> leftRow = makeFolderRow(&m_leftEdit);
    const QPair<QWidget*, QPushButton*> rightRow = makeFolderRow(&m_rightEdit);
    m_leftRow = leftRow.first;
    m_rightRow = rightRow.first;
    foldersForm->addRow(tr("Left folder:"), leftRow.first);
    foldersForm->addRow(tr("Right folder:"), rightRow.first);

    m_recursive = new QCheckBox(tr("Include subdirectories"), foldersGroup);
    foldersForm->addRow(QString(), m_recursive);

    // 文件匹配方案：Both 仅两侧都有的文件（缺省）；Only Left/Only Right
    // 仅对应一侧独有的文件；All 为两侧全部文件。
    auto* matchRow = new QWidget(foldersGroup);
    auto* matchLayout = new QHBoxLayout(matchRow);
    matchLayout->setContentsMargins(0, 0, 0, 0);
    m_matchScope = new QComboBox(matchRow);
    m_matchScope->addItem(tr("Both"));
    m_matchScope->addItem(tr("Only Left"));
    m_matchScope->addItem(tr("Only Right"));
    m_matchScope->addItem(tr("All"));
    m_matchScope->setToolTip(tr("Choose which files participate in the comparison."));
    matchLayout->addWidget(m_matchScope);
    matchLayout->addStretch(1);
    foldersForm->addRow(tr("Match files:"), matchRow);
    layout->addWidget(foldersGroup);

    auto* excludeGroup = new QGroupBox(tr("Exclude directories"), this);
    auto* excludeLayout = new QVBoxLayout(excludeGroup);
    m_excludedList = new QListWidget(excludeGroup);
    m_excludedList->setSelectionMode(QAbstractItemView::ExtendedSelection);
    excludeLayout->addWidget(m_excludedList, 1);

    auto* excludeRow = new QHBoxLayout;
    m_excludeEdit = new QLineEdit(excludeGroup);
    m_excludeEdit->setPlaceholderText(tr("Directory name, for example .git"));
    auto* addButton = new QPushButton(tr("Add"), excludeGroup);
    auto* removeButton = new QPushButton(tr("Remove"), excludeGroup);
    excludeRow->addWidget(m_excludeEdit, 1);
    excludeRow->addWidget(addButton);
    excludeRow->addWidget(removeButton);
    excludeLayout->addLayout(excludeRow);

    auto* hint = new QLabel(
        tr("Directories whose names match an entry are skipped. Separate multiple names with commas."),
        excludeGroup);
    hint->setWordWrap(true);
    excludeLayout->addWidget(hint);
    layout->addWidget(excludeGroup, 1);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                         this);
    buttons->button(QDialogButtonBox::Ok)->setText(tr("Compare"));
    buttons->button(QDialogButtonBox::Ok)->setDefault(true);
    layout->addWidget(buttons);

    connect(leftRow.second, &QPushButton::clicked, this, &FolderCompareDialog::browseLeft);
    connect(rightRow.second, &QPushButton::clicked, this, &FolderCompareDialog::browseRight);
    connect(addButton, &QPushButton::clicked, this, &FolderCompareDialog::addExclusion);
    connect(removeButton, &QPushButton::clicked, this, &FolderCompareDialog::removeExclusion);
    connect(m_excludeEdit, &QLineEdit::returnPressed, this,
            &FolderCompareDialog::addExclusion);
    connect(buttons, &QDialogButtonBox::accepted, this, &FolderCompareDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

void FolderCompareDialog::loadFromSettings()
{
    const Settings& settings = Settings::instance();
    // 回填上一次比较的文件夹与选项；历史路径来自设置，最近使用的在最前。
    m_leftEdit->clear();
    m_leftEdit->addItems(settings.folderCompareLeftHistory());
    const QString lastLeft = settings.lastFolderCompareLeft();
    if (!lastLeft.isEmpty())
        m_leftEdit->setCurrentText(lastLeft);
    else if (m_leftEdit->count() > 0)
        m_leftEdit->setCurrentIndex(0);

    m_rightEdit->clear();
    m_rightEdit->addItems(settings.folderCompareRightHistory());
    const QString lastRight = settings.lastFolderCompareRight();
    if (!lastRight.isEmpty())
        m_rightEdit->setCurrentText(lastRight);
    else if (m_rightEdit->count() > 0)
        m_rightEdit->setCurrentIndex(0);
    m_recursive->setChecked(settings.folderRecursive());
    m_matchScope->setCurrentIndex(qBound(0, settings.folderMatchScope(), 3));
    for (const QString& name : settings.folderExcludedDirectories())
        m_excludedList->addItem(name);
}

QString FolderCompareDialog::leftFolder() const
{
    return m_leftEdit->currentText().trimmed();
}

QString FolderCompareDialog::rightFolder() const
{
    return m_rightEdit->currentText().trimmed();
}

void FolderCompareDialog::setFolderPaths(const QStringList& paths, int preferredSide)
{
    if (paths.isEmpty())
        return;
    if (paths.size() >= 2) {
        // 两个文件夹按拖入顺序分别填入左、右两侧。
        m_leftEdit->setCurrentText(paths.at(0));
        m_rightEdit->setCurrentText(paths.at(1));
        return;
    }
    // 单个文件夹：按拖放落入的区域覆盖对应输入框，默认左侧。
    if (preferredSide == 1)
        m_rightEdit->setCurrentText(paths.at(0));
    else
        m_leftEdit->setCurrentText(paths.at(0));
}

int FolderCompareDialog::dropSideAt(const QPoint& globalPos) const
{
    // 落在某一行控件上则直接判定；否则按与两行中心的纵向距离就近选择。
    const QWidget* rows[2] = { m_leftRow, m_rightRow };
    int nearest = -1;
    int bestDistance = 0;
    for (int side = 0; side < 2; ++side) {
        const QWidget* row = rows[side];
        if (!row)
            continue;
        const QPoint local = row->mapFromGlobal(globalPos);
        if (row->rect().contains(local))
            return side;
        const int centerY = row->mapToGlobal(row->rect().center()).y();
        const int distance = qAbs(globalPos.y() - centerY);
        if (nearest < 0 || distance < bestDistance) {
            nearest = side;
            bestDistance = distance;
        }
    }
    return nearest;
}

QStringList FolderCompareDialog::excludedDirectories() const
{
    QStringList names;
    for (int i = 0; i < m_excludedList->count(); ++i)
        names.append(m_excludedList->item(i)->text());
    return names;
}

void FolderCompareDialog::browseLeft()
{
    const QString directory = QFileDialog::getExistingDirectory(
        this, tr("Select Left Folder"), m_leftEdit->currentText());
    if (!directory.isEmpty())
        m_leftEdit->setCurrentText(directory);
}

void FolderCompareDialog::browseRight()
{
    const QString directory = QFileDialog::getExistingDirectory(
        this, tr("Select Right Folder"), m_rightEdit->currentText());
    if (!directory.isEmpty())
        m_rightEdit->setCurrentText(directory);
}

void FolderCompareDialog::addExclusionNames(const QString& text)
{
    const QStringList names = text.split(QRegularExpression(QStringLiteral("[,;]")),
                                         Qt::SkipEmptyParts);
    for (const QString& raw : names) {
        const QString name = raw.trimmed();
        if (name.isEmpty())
            continue;
        const QList<QListWidgetItem*> existing =
            m_excludedList->findItems(name, Qt::MatchFixedString);
        if (!existing.isEmpty())
            continue;
        m_excludedList->addItem(name);
    }
}

void FolderCompareDialog::addExclusion()
{
    addExclusionNames(m_excludeEdit->text());
    m_excludeEdit->clear();
    m_excludeEdit->setFocus();
}

void FolderCompareDialog::removeExclusion()
{
    const QList<QListWidgetItem*> selected = m_excludedList->selectedItems();
    for (QListWidgetItem* item : selected)
        delete item;
}

void FolderCompareDialog::accept()
{
    const QString left = leftFolder();
    const QString right = rightFolder();
    if (left.isEmpty() || right.isEmpty()) {
        QMessageBox::warning(this, tr("Compare Folders"),
                             tr("Both folders must be specified."));
        return;
    }
    if (!QFileInfo(left).isDir()) {
        QMessageBox::warning(this, tr("Compare Folders"),
                             tr("Folder does not exist: %1").arg(left));
        return;
    }
    if (!QFileInfo(right).isDir()) {
        QMessageBox::warning(this, tr("Compare Folders"),
                             tr("Folder does not exist: %1").arg(right));
        return;
    }

    Settings& settings = Settings::instance();
    // 维护最近使用的文件夹历史：去重、最近优先、保留 FOLDER_HISTORY_LIMIT 条。
    QStringList leftHistory = settings.folderCompareLeftHistory();
    leftHistory.removeAll(left);
    leftHistory.prepend(left);
    while (leftHistory.size() > FOLDER_HISTORY_LIMIT)
        leftHistory.removeLast();
    settings.setFolderCompareLeftHistory(leftHistory);

    QStringList rightHistory = settings.folderCompareRightHistory();
    rightHistory.removeAll(right);
    rightHistory.prepend(right);
    while (rightHistory.size() > FOLDER_HISTORY_LIMIT)
        rightHistory.removeLast();
    settings.setFolderCompareRightHistory(rightHistory);

    settings.setFolderRecursive(m_recursive->isChecked());
    settings.setFolderMatchScope(m_matchScope->currentIndex());
    settings.setFolderExcludedDirectories(excludedDirectories());
    QDialog::accept();
}

} // namespace qwm
