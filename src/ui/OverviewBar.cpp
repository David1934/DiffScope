// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "OverviewBar.h"

#include "Theme.h"

#include <QPainter>

namespace qwm {

namespace {

// 主题里的差异底色较浅，用于窄条横线时提高饱和度与对比度，保证清晰可见。
QColor lineColor(const QColor& base, bool dark)
{
    QColor color = base.toHsv();
    if (dark) {
        color.setHsv(color.hue(), qMin(255, color.saturation() + 60),
                     qMin(255, color.value() + 70));
    } else {
        color.setHsv(color.hue(), qMin(255, color.saturation() + 80),
                     qMax(0, color.value() - 35));
    }
    return color;
}

} // namespace

OverviewBar::OverviewBar(QWidget* parent)
    : QWidget(parent)
{
    // 仅用于显示差异分布，不响应鼠标点击。
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    setMinimumWidth(14);
    setMaximumWidth(22);
}

void OverviewBar::setBlocks(const QVector<DiffBlock>& blocks, int totalLines)
{
    m_blocks = blocks;
    m_totalLines = qMax(1, totalLines);
    if (m_currentBlock >= m_blocks.size())
        m_currentBlock = -1;
    update();
}

void OverviewBar::setCurrentBlock(int blockIndex)
{
    if (m_currentBlock == blockIndex)
        return;
    m_currentBlock = blockIndex;
    update();
}

void OverviewBar::setViewport(int topLine, int visibleLines)
{
    const int top = qMax(0, topLine);
    const int visible = qMax(1, visibleLines);
    if (m_viewTop == top && m_viewLines == visible)
        return;
    m_viewTop = top;
    m_viewLines = visible;
    update();
}

QSize OverviewBar::sizeHint() const
{
    return QSize(16, 200);
}

void OverviewBar::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);
    QPainter painter(this);
    painter.fillRect(rect(), palette().color(QPalette::AlternateBase));

    const int h = qMax(1, height());
    // 当前视口位置：黄色背景条，高度由当前窗口可见行数占文件总行数的比例决定。
    if (m_totalLines > 0 && m_viewLines > 0) {
        const int visible = qBound(1, m_viewLines, m_totalLines);
        const int top = qBound(0, m_viewTop, qMax(0, m_totalLines - 1));
        const int bandHeight = qBound(qMin(4, h),
                                      qRound(double(visible) * h / m_totalLines), h);
        const int bandY = qBound(0, qRound(double(top) * h / m_totalLines),
                                 qMax(0, h - bandHeight));
        painter.fillRect(QRect(0, bandY, width(), bandHeight),
                         QColor(255, 214, 0, 140));
    }

    if (m_totalLines <= 0 || m_blocks.isEmpty())
        return;

    const bool dark = palette().color(QPalette::Window).lightness() < 128;
    const QColor removed = lineColor(Theme::color(QStringLiteral("folderLeftOnly")), dark);
    const QColor added = lineColor(Theme::color(QStringLiteral("folderRightOnly")), dark);
    const QColor changed = lineColor(Theme::color(QStringLiteral("folderDifferent")), dark);
    const QColor moved = lineColor(Theme::color(QStringLiteral("moved")), dark);
    const QColor currentColor = lineColor(Theme::color(QStringLiteral("diffCurrent")), dark);

    int maxRows = 1;
    for (const DiffBlock& block : m_blocks) {
        if (block.equal)
            continue;
        maxRows = qMax(maxRows, qMax(block.leftCount, block.rightCount));
    }

    const int margin = qMin(3, width() / 4);
    const int x1 = margin;
    const int x2 = qMax(x1, width() - 1 - margin);
    constexpr int kMinThickness = 2;
    constexpr int kMaxThickness = 12;

    painter.setRenderHint(QPainter::Antialiasing, true);
    const auto drawBlock = [&](int index) {
        const DiffBlock& block = m_blocks.at(index);
        if (block.equal)
            return;
        const int count = qMax(1, qMax(block.leftCount, block.rightCount));
        const int start = block.leftStart;
        // 横线粗细由差异块大小决定：最小块用最细线，最大块用最粗线。
        int thickness = kMinThickness;
        if (maxRows > 1) {
            thickness = kMinThickness
                        + qRound(double(count - 1) * (kMaxThickness - kMinThickness)
                                 / double(maxRows - 1));
        }
        thickness = qBound(kMinThickness, thickness,
                           qMin(kMaxThickness, qMax(kMinThickness, h)));
        const int centerY = qRound((start + count / 2.0) * h / m_totalLines);
        const int y = qBound(thickness / 2, centerY,
                             qMax(thickness / 2, h - 1 - thickness / 2));
        QColor color = changed;
        if (block.moved)
            color = moved;
        else if (block.isLeftOnly())
            color = removed;
        else if (block.isRightOnly())
            color = added;
        const bool isCurrent = (index == m_currentBlock);
        painter.setPen(QPen(isCurrent ? currentColor : color, thickness,
                            Qt::SolidLine, Qt::RoundCap));
        painter.drawLine(QPoint(x1, y), QPoint(x2, y));
    };

    // 当前差异最后绘制，避免被相邻差异的横线遮挡。
    for (int i = 0; i < m_blocks.size(); ++i) {
        if (i != m_currentBlock)
            drawBlock(i);
    }
    if (m_currentBlock >= 0 && m_currentBlock < m_blocks.size())
        drawBlock(m_currentBlock);
}

} // namespace qwm
