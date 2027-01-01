// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "core/DiffTypes.h"

#include <QVector>
#include <QWidget>

namespace qwm {

// 差异分布条：在文本比较视图最右侧用粗细不同的彩色横线表示每个差异块，
// 横线粗细随差异块大小变化；当前差异块使用另一种颜色。仅用于显示，不响应鼠标事件。
class OverviewBar : public QWidget
{
    Q_OBJECT

public:
    explicit OverviewBar(QWidget* parent = nullptr);

    void setBlocks(const QVector<DiffBlock>& blocks, int totalLines);
    void setCurrentBlock(int blockIndex);
    // 设置当前视口在文件中的位置：topLine 为顶部显示行，visibleLines 为可见行数。
    void setViewport(int topLine, int visibleLines);

    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QVector<DiffBlock> m_blocks;
    int m_totalLines = 0;
    // 当前差异块在 m_blocks 中的下标，-1 表示没有当前差异。
    int m_currentBlock = -1;
    int m_viewTop = 0;
    int m_viewLines = 0;
};

} // namespace qwm
