// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "Settings.h"

#include <QString>

namespace qwm {

// 备份文件管理：在保存或覆盖前按 Settings::BackupOptions 生成备份。
class BackupManager
{
public:
    // 把 path 备份为 .bak 或带时间戳的副本。root 用于在全局目录中
    // 还原相对路径（可为空）。返回 false 时 error 包含原因。
    static bool backupFile(const QString& path,
                           const QString& root,
                           const BackupOptions& options,
                           QString* error = nullptr);

    // 仅计算备份路径，不执行复制。
    static QString backupPath(const QString& path,
                              const QString& root,
                              const BackupOptions& options);
};

} // namespace qwm
