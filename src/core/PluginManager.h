// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "PluginInterface.h"

#include <QList>
#include <QObject>
#include <QStringList>

#include <memory>

class QPluginLoader;

namespace qwm {

class PluginManager : public QObject
{
    Q_OBJECT

public:
    static PluginManager& instance();

    void loadBuiltinPlugins();
    int loadFromDirectory(const QString& directory);

    QList<IFilePlugin*> plugins() const { return m_plugins; }
    QStringList pluginNames() const;
    IFilePlugin* find(const QString& name) const;

    void setEnabled(const QString& name, bool enabled);
    QStringList enabledPluginNames() const;

    // 对一份行数据依次应用启用的插件（行数必须保持不变）。
    QStringList applyPlugins(const QStringList& lines, const QString& path) const;

    // 返回 "名称 v版本 - 描述" 形式的说明文本列表。
    QStringList pluginDescriptions() const;

private:
    PluginManager();
    ~PluginManager() override;
    PluginManager(const PluginManager&) = delete;
    PluginManager& operator=(const PluginManager&) = delete;

    QList<IFilePlugin*> m_plugins;
    QList<std::shared_ptr<QPluginLoader>> m_loaders;
    bool m_builtinsLoaded = false;
};

} // namespace qwm
