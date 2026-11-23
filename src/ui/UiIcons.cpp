// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "UiIcons.h"

#include <QHash>
#include <QPainter>

namespace qwm {
namespace UiIcons {
namespace {

constexpr int kCellSize = 32;
constexpr int kCellHeight = 31;
constexpr int kCellCount = 29;

QPixmap sheet()
{
    static QPixmap sheetPixmap;
    if (sheetPixmap.isNull()) {
        sheetPixmap.load(QStringLiteral(":/icons/toolbar32.png"));
        if (!sheetPixmap.isNull())
            sheetPixmap.setDevicePixelRatio(1.0);
    }
    return sheetPixmap;
}

} // namespace

QPixmap pixmap(int index, int size)
{
    const QPixmap all = sheet();
    if (all.isNull() || index < 0 || index >= kCellCount)
        return QPixmap();

    const QPixmap cell = all.copy(index * kCellSize, 0, kCellSize, kCellHeight);
    if (size <= 0 || size == kCellSize)
        return cell;
    return cell.scaled(size, size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
}

QIcon icon(int index)
{
    static QHash<int, QIcon> cache;
    const auto it = cache.constFind(index);
    if (it != cache.constEnd())
        return it.value();

    QIcon result;
    const QPixmap large = pixmap(index, 32);
    if (!large.isNull()) {
        result.addPixmap(large, QIcon::Normal, QIcon::Off);
        result.addPixmap(pixmap(index, 24), QIcon::Normal, QIcon::Off);
        QPixmap disabled = large;
        // 禁用态用半透明版本，避免额外依赖。
        QPixmap faded(large.size());
        faded.fill(Qt::transparent);
        {
            QPainter painter(&faded);
            painter.setOpacity(0.4);
            painter.drawPixmap(0, 0, large);
        }
        result.addPixmap(faded, QIcon::Disabled, QIcon::Off);
    }
    cache.insert(index, result);
    return result;
}

QIcon folderIcon()
{
    QIcon result;
    const QPixmap large(QStringLiteral(":/icons/folder_32.png"));
    const QPixmap small(QStringLiteral(":/icons/folder_24.png"));
    if (!large.isNull())
        result.addPixmap(large);
    if (!small.isNull())
        result.addPixmap(small);
    return result;
}

} // namespace UiIcons
} // namespace qwm
