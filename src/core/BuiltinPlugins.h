// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "PluginInterface.h"

#include <QList>

namespace qwm {

// 创建内置插件（调用方负责释放返回的对象）。
QList<IFilePlugin*> createBuiltinPlugins();

} // namespace qwm
