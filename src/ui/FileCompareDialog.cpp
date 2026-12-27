#include "FileCompareDialog.h"

#include "core/Settings.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>

namespace qwm {

namespace {

QWidget* createFileRow(QComboBox* combo, QPushButton* browse, QWidget* parent)
{
    auto* row = new QWidget(parent);
    auto* layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(combo, 1);
    layout->addWidget(browse);
    return row;
}

// 把最近使用的路径放到最前，去重并限制条目数。
void rememberPath(QStringList& history, const QString& path)
{
    history.removeAll(path);
    history.prepend(path);
    while (history.size() > FILE_HISTORY_LIMIT)
        history.removeLast();
}

} // namespace

FileCompareDialog::FileCompareDialog(QWidget* parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Compare Files"));
    resize(720, 180);

    auto* layout = new QVBoxLayout(this);

    auto* filesGroup = new QGroupBox(tr("Files"), this);
    auto* form = new QFormLayout(filesGroup);
    form->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);

    m_leftCombo = new QComboBox(filesGroup);
    m_leftCombo->setEditable(true);
    m_leftCombo->setInsertPolicy(QComboBox::NoInsert);
    m_leftCombo->setMaxVisibleItems(FILE_HISTORY_LIMIT);
    auto* leftBrowse = new QPushButton(tr("Browse..."), filesGroup);
    connect(leftBrowse, &QPushButton::clicked, this, &FileCompareDialog::browseLeft);
    m_leftRow = createFileRow(m_leftCombo, leftBrowse, filesGroup);
    form->addRow(tr("Left file:"), m_leftRow);

    m_rightCombo = new QComboBox(filesGroup);
    m_rightCombo->setEditable(true);
    m_rightCombo->setInsertPolicy(QComboBox::NoInsert);
    m_rightCombo->setMaxVisibleItems(FILE_HISTORY_LIMIT);
    auto* rightBrowse = new QPushButton(tr("Browse..."), filesGroup);
    connect(rightBrowse, &QPushButton::clicked, this, &FileCompareDialog::browseRight);
    m_rightRow = createFileRow(m_rightCombo, rightBrowse, filesGroup);
    form->addRow(tr("Right file:"), m_rightRow);

    layout->addWidget(filesGroup);
    layout->addStretch(1);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
    QPushButton* compareButton =
        buttons->addButton(tr("Compare"), QDialogButtonBox::AcceptRole);
    compareButton->setDefault(true);
    connect(buttons, &QDialogButtonBox::accepted, this, &FileCompareDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    // 回填历史：最近使用的在最前，并作为当前输入。
    const Settings& settings = Settings::instance();
    m_leftCombo->addItems(settings.fileCompareLeftHistory());
    if (m_leftCombo->count() > 0)
        m_leftCombo->setCurrentIndex(0);

    m_rightCombo->addItems(settings.fileCompareRightHistory());
    if (m_rightCombo->count() > 0)
        m_rightCombo->setCurrentIndex(0);
}

QString FileCompareDialog::leftFile() const
{
    return m_leftCombo->currentText().trimmed();
}

QString FileCompareDialog::rightFile() const
{
    return m_rightCombo->currentText().trimmed();
}

void FileCompareDialog::setFilePaths(const QStringList& paths, int preferredSide)
{
    if (paths.isEmpty())
        return;
    if (paths.size() >= 2) {
        // 两个文件按拖入顺序分别填入左、右两侧。
        m_leftCombo->setCurrentText(paths.at(0));
        m_rightCombo->setCurrentText(paths.at(1));
        return;
    }
    // 单个文件：按拖放落入的区域覆盖对应输入框，默认左侧。
    if (preferredSide == 1)
        m_rightCombo->setCurrentText(paths.at(0));
    else
        m_leftCombo->setCurrentText(paths.at(0));
}

int FileCompareDialog::dropSideAt(const QPoint& globalPos) const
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

void FileCompareDialog::browseLeft()
{
    const QString file = QFileDialog::getOpenFileName(
        this, tr("Select Left File"), m_leftCombo->currentText());
    if (!file.isEmpty())
        m_leftCombo->setCurrentText(file);
}

void FileCompareDialog::browseRight()
{
    const QString file = QFileDialog::getOpenFileName(
        this, tr("Select Right File"), m_rightCombo->currentText());
    if (!file.isEmpty())
        m_rightCombo->setCurrentText(file);
}

void FileCompareDialog::accept()
{
    const QString left = leftFile();
    const QString right = rightFile();
    if (left.isEmpty() || right.isEmpty()) {
        QMessageBox::warning(this, tr("Compare Files"),
                             tr("Both files must be specified."));
        return;
    }
    if (!QFileInfo(left).isFile()) {
        QMessageBox::warning(this, tr("Compare Files"),
                             tr("File does not exist: %1").arg(left));
        return;
    }
    if (!QFileInfo(right).isFile()) {
        QMessageBox::warning(this, tr("Compare Files"),
                             tr("File does not exist: %1").arg(right));
        return;
    }

    Settings& settings = Settings::instance();
    QStringList leftHistory = settings.fileCompareLeftHistory();
    rememberPath(leftHistory, left);
    settings.setFileCompareLeftHistory(leftHistory);

    QStringList rightHistory = settings.fileCompareRightHistory();
    rememberPath(rightHistory, right);
    settings.setFileCompareRightHistory(rightHistory);

    QDialog::accept();
}

} // namespace qwm
