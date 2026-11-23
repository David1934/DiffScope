// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "BinaryCompareView.h"
#include "Theme.h"
#include "core/Settings.h"

#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QFile>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QLabel>
#include <QPalette>
#include <QPushButton>
#include <QScrollBar>
#include <QSplitter>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextEdit>
#include <QVBoxLayout>

namespace qwm {

namespace {

QString hexLine(const QByteArray& data, int offset, int bytesPerRow,
                int radix, bool bigEndian)
{
    QString hex;
    QString ascii;
    hex.reserve(bytesPerRow * 3 + 2);
    ascii.reserve(bytesPerRow);

    for (int i = 0; i < bytesPerRow; ++i) {
        int position = offset + i;
        if (bigEndian && bytesPerRow % 2 == 0) {
            // 以 16 位字为单位交换字节，便于观察大端二进制。
            position = offset + (i - (i % 2)) + (1 - (i % 2));
            if (position >= data.size())
                position = offset + i;
        }
        QString byteText = QStringLiteral("  ");
        if (position < data.size()) {
            const unsigned char value =
                static_cast<unsigned char>(data.at(position));
            byteText = QStringLiteral("%1").arg(value, 2, 16, QLatin1Char('0')).toUpper();
            ascii.append(value >= 0x20 && value <= 0x7e ? QChar(value)
                                                        : QLatin1Char('.'));
        } else {
            ascii.append(QLatin1Char(' '));
        }
        hex.append(byteText);
        hex.append(QLatin1Char(' '));
        if (bytesPerRow > 8 && i == bytesPerRow / 2 - 1)
            hex.append(QLatin1Char(' '));
    }

    return QStringLiteral("%1  %2 |%3|")
        .arg(offset, 8, radix, QLatin1Char('0'))
        .arg(hex)
        .arg(ascii);
}

bool rowsDiffer(const QByteArray& left, const QByteArray& right, int offset,
                int bytesPerRow)
{
    for (int i = 0; i < bytesPerRow; ++i) {
        const int position = offset + i;
        const bool hasLeft = position < left.size();
        const bool hasRight = position < right.size();
        if (hasLeft != hasRight)
            return true;
        if (hasLeft && left.at(position) != right.at(position))
            return true;
    }
    return false;
}

int countDifferentBytes(const QByteArray& left, const QByteArray& right)
{
    const int total = qMax(left.size(), right.size());
    int count = 0;
    for (int i = 0; i < total; ++i) {
        const bool hasLeft = i < left.size();
        const bool hasRight = i < right.size();
        if (!hasLeft || !hasRight || left.at(i) != right.at(i))
            ++count;
    }
    return count;
}

} // namespace

BinaryCompareView::BinaryCompareView(QWidget* parent)
    : QWidget(parent)
{
    buildUi();
}

void BinaryCompareView::buildUi()
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(4);

    auto* bar = new QHBoxLayout;
    auto* previousButton = new QPushButton(tr("Previous Difference"), this);
    auto* nextButton = new QPushButton(tr("Next Difference"), this);
    auto* refreshButton = new QPushButton(tr("Refresh"), this);
    m_info = new QLabel(tr("Select two files for binary comparison."), this);
    bar->addWidget(previousButton);
    bar->addWidget(nextButton);
    bar->addWidget(refreshButton);
    bar->addSpacing(12);

    bar->addWidget(new QLabel(tr("Bytes per row:"), this));
    m_bytesCombo = new QComboBox(this);
    for (int bytes : {8, 16, 24, 32, 48, 64})
        m_bytesCombo->addItem(QString::number(bytes), bytes);
    bar->addWidget(m_bytesCombo);

    bar->addWidget(new QLabel(tr("Offset:"), this));
    m_radixCombo = new QComboBox(this);
    m_radixCombo->addItem(tr("Hex"), 16);
    m_radixCombo->addItem(tr("Decimal"), 10);
    bar->addWidget(m_radixCombo);

    m_bigEndian = new QCheckBox(tr("Big endian"), this);
    bar->addWidget(m_bigEndian);

    bar->addSpacing(12);
    bar->addWidget(m_info, 1);
    layout->addLayout(bar);

    const Settings& settings = Settings::instance();
    m_bytesCombo->setCurrentIndex(
        qMax(0, m_bytesCombo->findData(settings.binaryBytesPerRow())));
    m_radixCombo->setCurrentIndex(
        qMax(0, m_radixCombo->findData(settings.binaryOffsetRadix())));
    m_bigEndian->setChecked(settings.binaryBigEndianWords());
    m_bytesPerRow = m_bytesCombo->currentData().toInt();
    m_offsetRadix = m_radixCombo->currentData().toInt();
    m_useBigEndian = m_bigEndian->isChecked();

    auto* splitter = new QSplitter(Qt::Horizontal, this);
    m_left = new QPlainTextEdit(splitter);
    m_right = new QPlainTextEdit(splitter);
    const QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    for (QPlainTextEdit* pane : {m_left, m_right}) {
        pane->setReadOnly(true);
        pane->setLineWrapMode(QPlainTextEdit::NoWrap);
        pane->setUndoRedoEnabled(false);
        pane->setFont(mono);
    }
    splitter->addWidget(m_left);
    splitter->addWidget(m_right);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 1);
    layout->addWidget(splitter, 1);

    connect(previousButton, &QPushButton::clicked, this,
            &BinaryCompareView::goToPreviousDiff);
    connect(nextButton, &QPushButton::clicked, this,
            &BinaryCompareView::goToNextDiff);
    connect(refreshButton, &QPushButton::clicked, this,
            &BinaryCompareView::refresh);
    connect(m_bytesCombo, &QComboBox::currentIndexChanged, this,
            [this](int) { applyViewOptions(); });
    connect(m_radixCombo, &QComboBox::currentIndexChanged, this,
            [this](int) { applyViewOptions(); });
    connect(m_bigEndian, &QCheckBox::toggled, this,
            [this](bool) { applyViewOptions(); });

    connect(m_left->verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int value) {
        if (m_syncing)
            return;
        m_syncing = true;
        m_right->verticalScrollBar()->setValue(value);
        m_syncing = false;
    });
    connect(m_right->verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int value) {
        if (m_syncing)
            return;
        m_syncing = true;
        m_left->verticalScrollBar()->setValue(value);
        m_syncing = false;
    });
}

bool BinaryCompareView::openFiles(const QString& leftPath, const QString& rightPath,
                                  QString* error)
{
    QFile leftFile(leftPath);
    if (!leftFile.open(QIODevice::ReadOnly)) {
        if (error)
            *error = tr("Cannot open file %1: %2").arg(leftPath, leftFile.errorString());
        return false;
    }
    QFile rightFile(rightPath);
    if (!rightFile.open(QIODevice::ReadOnly)) {
        if (error)
            *error = tr("Cannot open file %1: %2").arg(rightPath, rightFile.errorString());
        return false;
    }

    m_leftPath = leftPath;
    m_rightPath = rightPath;
    m_leftData = leftFile.readAll();
    m_rightData = rightFile.readAll();
    m_currentRow = -1;
    populate();
    return true;
}

void BinaryCompareView::refresh()
{
    if (m_leftPath.isEmpty() || m_rightPath.isEmpty())
        return;
    QFile leftFile(m_leftPath);
    QFile rightFile(m_rightPath);
    if (leftFile.open(QIODevice::ReadOnly))
        m_leftData = leftFile.readAll();
    if (rightFile.open(QIODevice::ReadOnly))
        m_rightData = rightFile.readAll();
    m_currentRow = -1;
    populate();
}

void BinaryCompareView::applyViewOptions()
{
    if (m_bytesCombo && m_radixCombo && m_bigEndian) {
        m_bytesPerRow = m_bytesCombo->currentData().toInt();
        m_offsetRadix = m_radixCombo->currentData().toInt();
        m_useBigEndian = m_bigEndian->isChecked();

        Settings& settings = Settings::instance();
        settings.setBinaryBytesPerRow(m_bytesPerRow);
        settings.setBinaryOffsetRadix(m_offsetRadix);
        settings.setBinaryBigEndianWords(m_useBigEndian);
    }
    m_currentRow = -1;
    if (!m_leftPath.isEmpty() || !m_rightPath.isEmpty())
        populate();
}

void BinaryCompareView::populate()
{
    const int rowCount = (qMax(m_leftData.size(), m_rightData.size())
                          + m_bytesPerRow - 1)
                         / m_bytesPerRow;

    QStringList leftLines;
    QStringList rightLines;
    m_rows.clear();
    m_diffRows.clear();

    leftLines.reserve(rowCount);
    rightLines.reserve(rowCount);

    for (int row = 0; row < rowCount; ++row) {
        const int offset = row * m_bytesPerRow;
        const QString leftLine = hexLine(m_leftData, offset, m_bytesPerRow,
                                         m_offsetRadix, m_useBigEndian);
        const QString rightLine = hexLine(m_rightData, offset, m_bytesPerRow,
                                          m_offsetRadix, m_useBigEndian);
        leftLines.append(leftLine);
        rightLines.append(rightLine);
        m_rows.append(leftLine);
        if (rowsDiffer(m_leftData, m_rightData, offset, m_bytesPerRow))
            m_diffRows.append(row);
    }

    m_syncing = true;
    m_left->setPlainText(leftLines.join(QLatin1Char('\n')));
    m_right->setPlainText(rightLines.join(QLatin1Char('\n')));
    m_left->verticalScrollBar()->setValue(0);
    m_right->verticalScrollBar()->setValue(0);
    m_syncing = false;

    updateHighlights();

    const int differentBytes =
        countDifferentBytes(m_leftData, m_rightData);
    const QString message =
        tr("Left %1 bytes, right %2 bytes; %3 bytes differ, %4 differing lines")
            .arg(m_leftData.size())
            .arg(m_rightData.size())
            .arg(differentBytes)
            .arg(m_diffRows.size());
    m_info->setText(message);
    emit statusMessage(message);
}

void BinaryCompareView::updateHighlights()
{
    const QColor color = Theme::color(QStringLiteral("diffModified"));

    QList<QTextEdit::ExtraSelection> leftSelections;
    QList<QTextEdit::ExtraSelection> rightSelections;
    for (int row : m_diffRows) {
        const QTextBlock leftBlock = m_left->document()->findBlockByNumber(row);
        const QTextBlock rightBlock = m_right->document()->findBlockByNumber(row);
        if (!leftBlock.isValid() || !rightBlock.isValid())
            continue;

        QTextEdit::ExtraSelection leftSelection;
        leftSelection.cursor = QTextCursor(leftBlock);
        leftSelection.format.setBackground(color);
        leftSelection.format.setProperty(QTextFormat::FullWidthSelection, true);
        leftSelections.append(leftSelection);

        QTextEdit::ExtraSelection rightSelection;
        rightSelection.cursor = QTextCursor(rightBlock);
        rightSelection.format.setBackground(color);
        rightSelection.format.setProperty(QTextFormat::FullWidthSelection, true);
        rightSelections.append(rightSelection);
    }

    m_left->setExtraSelections(leftSelections);
    m_right->setExtraSelections(rightSelections);
}

void BinaryCompareView::navigate(int rowIndex)
{
    if (rowIndex < 0 || rowIndex >= m_rows.size())
        return;

    m_currentRow = rowIndex;
    m_syncing = true;
    QTextCursor leftCursor(m_left->document()->findBlockByNumber(rowIndex));
    m_left->setTextCursor(leftCursor);
    m_left->centerCursor();
    QTextCursor rightCursor(m_right->document()->findBlockByNumber(rowIndex));
    m_right->setTextCursor(rightCursor);
    m_right->centerCursor();
    m_syncing = false;

    emit statusMessage(tr("Differing row %1, offset %2")
                           .arg(rowIndex + 1)
                           .arg(rowIndex * m_bytesPerRow, 8, m_offsetRadix,
                                QLatin1Char('0')));
}

void BinaryCompareView::goToNextDiff()
{
    if (m_diffRows.isEmpty()) {
        emit statusMessage(tr("The two files are identical."));
        return;
    }
    if (m_currentRow < 0) {
        navigate(m_diffRows.first());
        return;
    }
    // 到最后一个差异后不再绕回第一个。
    for (int row : m_diffRows) {
        if (row > m_currentRow) {
            navigate(row);
            return;
        }
    }
    emit statusMessage(tr("Already at the last difference."));
}

void BinaryCompareView::goToPreviousDiff()
{
    if (m_diffRows.isEmpty()) {
        emit statusMessage(tr("The two files are identical."));
        return;
    }
    if (m_currentRow < 0) {
        navigate(m_diffRows.last());
        return;
    }
    // 到第一个差异后不再绕回最后一个。
    for (int i = int(m_diffRows.size()) - 1; i >= 0; --i) {
        if (m_diffRows.at(i) < m_currentRow) {
            navigate(m_diffRows.at(i));
            return;
        }
    }
    emit statusMessage(tr("Already at the first difference."));
}

} // namespace qwm
