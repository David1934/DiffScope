// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QString>
#include <QStringList>
#include <QtPlugin>

namespace qwm {

#define QWM_PLUGIN_IID "org.diffscope.IFilePlugin/1.0"

// 文件预处理插件：在比较前对行内容做规范化（忽略注释、空白、列等）。
// 插件必须保证行数不变，否则会破坏行号映射。
class IFilePlugin
{
public:
    virtual ~IFilePlugin() = default;

    virtual QString name() const = 0;
    virtual QString description() const = 0;
    virtual QString version() const { return QStringLiteral("1.0"); }

    virtual bool isEnabled() const = 0;
    virtual void setEnabled(bool enabled) = 0;

    // 文件类型是否适用（默认全部适用）。
    virtual bool supportsFile(const QString& path) const
    {
        Q_UNUSED(path);
        return true;
    }

    // 就地修改 lines；返回 false 表示处理失败。
    virtual bool prepareLines(QStringList& lines, const QString& path,
                              QString* error = nullptr) = 0;
};

} // namespace qwm

Q_DECLARE_INTERFACE(qwm::IFilePlugin, QWM_PLUGIN_IID)
