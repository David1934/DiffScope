// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "core/DiffTypes.h"

#include <QVector>
#include <QWidget>

namespace qwm {

// 位置窗格（minimap）：在右侧窄条中显示差异块分布，点击可跳转。
class OverviewBar : public QWidget
{
    Q_OBJECT

public:
    explicit OverviewBar(QWidget* parent = nullptr);

    void setBlocks(const QVector<DiffBlock>& blocks, int totalLines);

    QSize sizeHint() const override;

signals:
    void lineClicked(int line);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;

private:
    int lineAt(int y) const;

    QVector<DiffBlock> m_blocks;
    int m_totalLines = 0;
};

} // namespace qwm
