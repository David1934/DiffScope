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
    form->addRow(tr("Left file:"), createFileRow(m_leftCombo, leftBrowse, filesGroup));

    m_rightCombo = new QComboBox(filesGroup);
    m_rightCombo->setEditable(true);
    m_rightCombo->setInsertPolicy(QComboBox::NoInsert);
    m_rightCombo->setMaxVisibleItems(FILE_HISTORY_LIMIT);
    auto* rightBrowse = new QPushButton(tr("Browse..."), filesGroup);
    connect(rightBrowse, &QPushButton::clicked, this, &FileCompareDialog::browseRight);
    form->addRow(tr("Right file:"), createFileRow(m_rightCombo, rightBrowse, filesGroup));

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
