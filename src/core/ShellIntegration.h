// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QString>

namespace qwm {

// Windows 资源管理器右键菜单集成（HKCU，无需管理员权限）。
// 其他平台返回 false 并在 error 中说明。
class ShellIntegration
{
public:
    static bool install(QString* error = nullptr);
    static bool remove(QString* error = nullptr);
    static bool isInstalled();
};

} // namespace qwm
