// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "MergeDialog.h"
#include "core/TextDocument.h"

#include <QCheckBox>
#include <QFileDialog>
#include <QFontDatabase>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSaveFile>
#include <QSignalBlocker>
#include <QSplitter>
#include <QTextBlock>
#include <QTextCursor>
#include <QVBoxLayout>

namespace qwm {

MergeDialog::MergeDialog(QWidget* parent)
    : QDialog(parent)
{
    buildUi();
    rebuild();
}

void MergeDialog::buildUi()
{
    setWindowTitle(tr("Three-way Merge"));
    resize(1200, 800);

    auto* layout = new QVBoxLayout(this);

    auto makePane = [this](const QString& title, QPlainTextEdit** output) -> QWidget* {
        auto* box = new QGroupBox(title, this);
        auto* boxLayout = new QVBoxLayout(box);
        auto* editor = new QPlainTextEdit(box);
        editor->setReadOnly(true);
        editor->setLineWrapMode(QPlainTextEdit::NoWrap);
        editor->setUndoRedoEnabled(false);
        editor->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
        boxLayout->addWidget(editor);
        *output = editor;
        return box;
    };

    auto* inputSplitter = new QSplitter(Qt::Horizontal, this);
    inputSplitter->addWidget(makePane(tr("Base"), &m_base));
    inputSplitter->addWidget(makePane(tr("Left"), &m_left));
    inputSplitter->addWidget(makePane(tr("Right"), &m_right));
    inputSplitter->setStretchFactor(0, 1);
    inputSplitter->setStretchFactor(1, 1);
    inputSplitter->setStretchFactor(2, 1);
    layout->addWidget(inputSplitter, 3);

    auto* lowerSplitter = new QSplitter(Qt::Horizontal, this);

    auto* conflictBox = new QGroupBox(tr("Conflicts"), this);
    auto* conflictLayout = new QVBoxLayout(conflictBox);
    m_conflicts = new QListWidget(conflictBox);
    conflictLayout->addWidget(m_conflicts);
    auto* choiceRow = new QHBoxLayout;
    m_useLeft = new QPushButton(tr("Take Left"), conflictBox);
    m_useRight = new QPushButton(tr("Take Right"), conflictBox);
    m_useBoth = new QPushButton(tr("Keep Both"), conflictBox);
    m_reset = new QPushButton(tr("Reset"), conflictBox);
    choiceRow->addWidget(m_useLeft);
    choiceRow->addWidget(m_useRight);
    choiceRow->addWidget(m_useBoth);
    choiceRow->addWidget(m_reset);
    conflictLayout->addLayout(choiceRow);
    m_summary = new QLabel(conflictBox);
    m_summary->setWordWrap(true);
    conflictLayout->addWidget(m_summary);
    lowerSplitter->addWidget(conflictBox);

    auto* mergedBox = new QGroupBox(tr("Merge Result (Preview)"), this);
    auto* mergedLayout = new QVBoxLayout(mergedBox);
    m_merged = new QPlainTextEdit(mergedBox);
    m_merged->setReadOnly(true);
    m_merged->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_merged->setUndoRedoEnabled(false);
    m_merged->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    mergedLayout->addWidget(m_merged);
    lowerSplitter->addWidget(mergedBox);
    lowerSplitter->setStretchFactor(0, 1);
    lowerSplitter->setStretchFactor(1, 2);
    layout->addWidget(lowerSplitter, 2);

    auto* buttonRow = new QHBoxLayout;
    m_markers = new QCheckBox(tr("Write merge markers at conflicts"), this);
    m_markers->setChecked(true);
    m_status = new QLabel(this);
    auto* saveButton = new QPushButton(tr("Save Result..."), this);
    auto* closeButton = new QPushButton(tr("Close"), this);
    buttonRow->addWidget(m_markers);
    buttonRow->addSpacing(12);
    buttonRow->addWidget(m_status, 1);
    buttonRow->addWidget(saveButton);
    buttonRow->addWidget(closeButton);
    layout->addLayout(buttonRow);

    connect(m_useLeft, &QPushButton::clicked, this, &MergeDialog::useLeft);
    connect(m_useRight, &QPushButton::clicked, this, &MergeDialog::useRight);
    connect(m_useBoth, &QPushButton::clicked, this, &MergeDialog::useBoth);
    connect(m_reset, &QPushButton::clicked, this, &MergeDialog::resetConflict);
    connect(m_markers, &QCheckBox::toggled, this, &MergeDialog::rebuild);
    connect(m_conflicts, &QListWidget::currentRowChanged, this,
            &MergeDialog::onConflictSelected);
    connect(saveButton, &QPushButton::clicked, this, &MergeDialog::saveResultAs);
    connect(closeButton, &QPushButton::clicked, this, &QDialog::accept);
}

bool MergeDialog::openFiles(const QString& basePath, const QString& leftPath,
                            const QString& rightPath, QString* error)
{
    TextDocument baseDoc;
    TextDocument leftDoc;
    TextDocument rightDoc;
    if (!baseDoc.load(basePath, error) || !leftDoc.load(leftPath, error)
        || !rightDoc.load(rightPath, error)) {
        return false;
    }
    if (baseDoc.isBinary() || leftDoc.isBinary() || rightDoc.isBinary()) {
        if (error)
            *error = tr("Cannot perform a three-way text merge on binary files.");
        return false;
    }

    m_basePath = basePath;
    m_leftPath = leftPath;
    m_rightPath = rightPath;
    m_baseName = baseDoc.displayName();
    m_leftName = leftDoc.displayName();
    m_rightName = rightDoc.displayName();
    m_baseLines = baseDoc.plainLines();
    m_leftLines = leftDoc.plainLines();
    m_rightLines = rightDoc.plainLines();
    m_choices.clear();

    m_base->setPlainText(m_baseLines.join(QLatin1Char('\n')));
    m_left->setPlainText(m_leftLines.join(QLatin1Char('\n')));
    m_right->setPlainText(m_rightLines.join(QLatin1Char('\n')));
    rebuild();
    return true;
}

bool MergeDialog::loadTexts(const QString& baseText, const QString& leftText,
                            const QString& rightText, const QString& baseName,
                            const QString& leftName, const QString& rightName)
{
    m_basePath.clear();
    m_leftPath.clear();
    m_rightPath.clear();
    m_baseName = baseName;
    m_leftName = leftName;
    m_rightName = rightName;
    m_baseLines = baseText.split(QLatin1Char('\n'));
    m_leftLines = leftText.split(QLatin1Char('\n'));
    m_rightLines = rightText.split(QLatin1Char('\n'));
    m_choices.clear();

    m_base->setPlainText(baseText);
    m_left->setPlainText(leftText);
    m_right->setPlainText(rightText);
    rebuild();
    return true;
}

void MergeDialog::rebuild()
{
    MergeEngine::Options options;
    options.useConflictMarkers = m_markers->isChecked();
    options.leftLabel = m_leftName;
    options.rightLabel = m_rightName;

    if (m_choices.size() < m_result.conflicts.size())
        m_choices.resize(m_result.conflicts.size());

    m_result = MergeEngine::merge3(m_baseLines, m_leftLines, m_rightLines,
                                   m_choices, options);

    if (m_choices.size() < m_result.conflicts.size()) {
        const int oldSize = m_choices.size();
        m_choices.resize(m_result.conflicts.size());
        for (int i = oldSize; i < m_choices.size(); ++i)
            m_choices[i] = MergeChoice::Unresolved;
    }

    populateConflicts(m_conflicts->currentRow());
    updatePreview();
}

void MergeDialog::populateConflicts(int keepSelection)
{
    const QSignalBlocker blocker(m_conflicts);
    m_conflicts->clear();

    for (const MergeConflict& conflict : m_result.conflicts) {
        QString status;
        switch (conflict.choice) {
        case MergeChoice::UseLeft:  status = tr("Took left"); break;
        case MergeChoice::UseRight: status = tr("Took right"); break;
        case MergeChoice::UseBoth:  status = tr("Keep Both"); break;
        case MergeChoice::Unresolved: status = tr("Unresolved"); break;
        }
        const QString text =
            tr("Conflict %1: base lines %2-%3, left %4 lines / right %5 lines [%6]")
                .arg(conflict.index + 1)
                .arg(conflict.baseStart + 1)
                .arg(conflict.baseStart + conflict.baseCount)
                .arg(conflict.leftCount)
                .arg(conflict.rightCount)
                .arg(status);
        m_conflicts->addItem(text);
    }

    if (!m_result.conflicts.isEmpty()) {
        const int row = qBound(0, keepSelection < 0 ? 0 : keepSelection,
                               m_result.conflicts.size() - 1);
        m_conflicts->setCurrentRow(row);
    }

    int unresolved = 0;
    for (const MergeConflict& conflict : m_result.conflicts) {
        if (!conflict.isResolved())
            ++unresolved;
    }
    m_summary->setText(tr("%1 conflicts in total, %2 unresolved; %3 lines in the merge result.")
                           .arg(m_result.conflicts.size())
                           .arg(unresolved)
                           .arg(m_result.mergedLines.size()));
}

void MergeDialog::updatePreview()
{
    m_merged->setPlainText(m_result.mergedLines.join(QLatin1Char('\n')));
}

void MergeDialog::onConflictSelected(int index)
{
    if (index < 0 || index >= m_result.conflicts.size())
        return;
    const MergeConflict& conflict = m_result.conflicts.at(index);
    scrollToLine(m_base, conflict.baseStart);
    scrollToLine(m_left, conflict.leftStart);
    scrollToLine(m_right, conflict.rightStart);
}

void MergeDialog::scrollToLine(QPlainTextEdit* editor, int line)
{
    if (!editor)
        return;
    const QTextBlock block = editor->document()->findBlockByNumber(qMax(0, line));
    if (!block.isValid())
        return;
    editor->setTextCursor(QTextCursor(block));
    editor->centerCursor();
}

void MergeDialog::useLeft()
{
    const int index = m_conflicts->currentRow();
    if (index < 0 || index >= m_choices.size())
        return;
    m_choices[index] = MergeChoice::UseLeft;
    rebuild();
}

void MergeDialog::useRight()
{
    const int index = m_conflicts->currentRow();
    if (index < 0 || index >= m_choices.size())
        return;
    m_choices[index] = MergeChoice::UseRight;
    rebuild();
}

void MergeDialog::useBoth()
{
    const int index = m_conflicts->currentRow();
    if (index < 0 || index >= m_choices.size())
        return;
    m_choices[index] = MergeChoice::UseBoth;
    rebuild();
}

void MergeDialog::resetConflict()
{
    const int index = m_conflicts->currentRow();
    if (index < 0 || index >= m_choices.size())
        return;
    m_choices[index] = MergeChoice::Unresolved;
    rebuild();
}

QString MergeDialog::mergedText() const
{
    return m_result.mergedLines.join(QLatin1Char('\n'));
}

int MergeDialog::unresolvedCount() const
{
    int count = 0;
    for (const MergeConflict& conflict : m_result.conflicts) {
        if (!conflict.isResolved())
            ++count;
    }
    return count;
}

bool MergeDialog::saveResult(const QString& path, QString* error)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error)
            *error = tr("Cannot write %1: %2").arg(path, file.errorString());
        return false;
    }
    const QByteArray data = mergedText().toUtf8();
    if (file.write(data) != data.size() || !file.commit()) {
        if (error)
            *error = tr("Failed to write %1: %2").arg(path, file.errorString());
        return false;
    }
    m_status->setText(tr("Saved: %1").arg(path));
    return true;
}

void MergeDialog::saveResultAs()
{
    const QString path = QFileDialog::getSaveFileName(
        this, tr("Save Merge Result"), QString(), tr("All files (*)"));
    if (path.isEmpty())
        return;
    QString error;
    if (!saveResult(path, &error))
        m_status->setText(error);
}

} // namespace qwm
