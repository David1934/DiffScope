// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "OverviewBar.h"

#include "Theme.h"

#include <QMouseEvent>
#include <QPainter>

namespace qwm {

OverviewBar::OverviewBar(QWidget* parent)
    : QWidget(parent)
{
    setCursor(Qt::PointingHandCursor);
    setMinimumWidth(14);
    setMaximumWidth(22);
    setToolTip(tr("Difference map (click to jump)"));
}

void OverviewBar::setBlocks(const QVector<DiffBlock>& blocks, int totalLines)
{
    m_blocks = blocks;
    m_totalLines = qMax(1, totalLines);
    update();
}

QSize OverviewBar::sizeHint() const
{
    return QSize(16, 200);
}

int OverviewBar::lineAt(int y) const
{
    if (m_totalLines <= 0 || height() <= 0)
        return 0;
    return qBound(0, y * m_totalLines / height(), m_totalLines - 1);
}

void OverviewBar::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);
    QPainter painter(this);
    painter.fillRect(rect(), palette().color(QPalette::AlternateBase));

    if (m_totalLines <= 0 || m_blocks.isEmpty())
        return;

    const QColor removed = Theme::color(QStringLiteral("folderLeftOnly"));
    const QColor added = Theme::color(QStringLiteral("folderRightOnly"));
    const QColor changed = Theme::color(QStringLiteral("folderDifferent"));
    const QColor moved = Theme::color(QStringLiteral("moved"));

    const int h = qMax(1, height());
    for (const DiffBlock& block : m_blocks) {
        if (block.equal)
            continue;
        const int start = block.leftCount > 0 ? block.leftStart : block.rightStart;
        const int count = qMax(block.leftCount, block.rightCount);
        const int y = start * h / m_totalLines;
        const int blockHeight = qMax(2, count * h / m_totalLines);
        QColor color = changed;
        if (block.moved)
            color = moved;
        else if (block.isLeftOnly())
            color = removed;
        else if (block.isRightOnly())
            color = added;
        painter.fillRect(QRect(2, y, width() - 4, blockHeight), color);
    }
}

void OverviewBar::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton)
        emit lineClicked(lineAt(int(event->position().y())));
    QWidget::mousePressEvent(event);
}

} // namespace qwm
