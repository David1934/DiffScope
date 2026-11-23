// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QIcon>
#include <QPixmap>

namespace qwm {

// 工具栏图标。位图取自 WinMerge 官方资源
// (Src/res/ToolbarEnabled32.png, GPL-2.0-or-later)，按 32 像素单元切分。
// 资源中仅有一张精灵图，UiIcons 负责按索引裁切并生成 24/32 像素版本。
namespace UiIcons {

enum SpriteIndex {
    NewFile = 0,
    OpenFile,
    Save,
    Undo,
    Redo,
    SelectLineDiff,
    NextDiff,
    PreviousDiff,
    NextConflict,
    PreviousConflict,
    FirstDiff,
    CurrentDiff,
    LastDiff,
    LeftToRight,
    RightToLeft,
    LeftToRightNext,
    RightToLeftNext,
    AllRight,
    AllLeft,
    AutoMerge,
    FirstFile,
    PreviousFile,
    NextFile,
    LastFile,
    Options,
    Refresh,
    MergeResult1,
    MergeResult2,
    MergeResult3
};

// 返回指定索引的图标（同时包含 32px 原图与 24px 缩放图）。
QIcon icon(int index);

// 文件夹比较使用的目录图标。
QIcon folderIcon();

// 直接取某个单元的位图，供自定义绘制使用。
QPixmap pixmap(int index, int size = 32);

} // namespace UiIcons
} // namespace qwm
