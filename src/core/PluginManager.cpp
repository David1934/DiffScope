// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "PluginManager.h"
#include "BuiltinPlugins.h"

#include <QDir>
#include <QFileInfo>
#include <QLibrary>
#include <QPluginLoader>

namespace qwm {

PluginManager& PluginManager::instance()
{
    static PluginManager manager;
    manager.loadBuiltinPlugins();
    return manager;
}

PluginManager::PluginManager()
    : QObject(nullptr)
{
}

PluginManager::~PluginManager()
{
    qDeleteAll(m_plugins);
    m_plugins.clear();
}

void PluginManager::loadBuiltinPlugins()
{
    if (m_builtinsLoaded)
        return;
    m_builtinsLoaded = true;
    m_plugins.append(createBuiltinPlugins());
}

int PluginManager::loadFromDirectory(const QString& directory)
{
    QDir dir(directory);
    if (!dir.exists())
        return 0;

    int loaded = 0;
    const QFileInfoList entries = dir.entryInfoList(QDir::Files | QDir::NoDotAndDotDot);
    for (const QFileInfo& info : entries) {
        if (!QLibrary::isLibrary(info.absoluteFilePath()))
            continue;

        auto loader = std::make_shared<QPluginLoader>(info.absoluteFilePath());
        if (!loader->load())
            continue;

        QObject* root = loader->instance();
        IFilePlugin* plugin = qobject_cast<IFilePlugin*>(root);
        if (!plugin) {
            loader->unload();
            continue;
        }

        // 与内置插件重名时跳过
        if (find(plugin->name())) {
            loader->unload();
            continue;
        }

        m_plugins.append(plugin);
        m_loaders.append(loader);
        ++loaded;
    }
    return loaded;
}

QStringList PluginManager::pluginNames() const
{
    QStringList names;
    names.reserve(m_plugins.size());
    for (IFilePlugin* plugin : m_plugins)
        names.append(plugin->name());
    return names;
}

IFilePlugin* PluginManager::find(const QString& name) const
{
    for (IFilePlugin* plugin : m_plugins) {
        if (plugin->name().compare(name, Qt::CaseInsensitive) == 0)
            return plugin;
    }
    return nullptr;
}

void PluginManager::setEnabled(const QString& name, bool enabled)
{
    if (IFilePlugin* plugin = find(name))
        plugin->setEnabled(enabled);
}

QStringList PluginManager::enabledPluginNames() const
{
    QStringList names;
    for (IFilePlugin* plugin : m_plugins) {
        if (plugin->isEnabled())
            names.append(plugin->name());
    }
    return names;
}

QStringList PluginManager::applyPlugins(const QStringList& lines, const QString& path) const
{
    QStringList result = lines;
    for (IFilePlugin* plugin : m_plugins) {
        if (!plugin->isEnabled() || !plugin->supportsFile(path))
            continue;
        QStringList working = result;
        QString error;
        if (!plugin->prepareLines(working, path, &error))
            continue;
        if (working.size() != result.size())
            continue; // 插件破坏行号映射，拒绝该结果
        result = working;
    }
    return result;
}

QStringList PluginManager::pluginDescriptions() const
{
    QStringList descriptions;
    for (IFilePlugin* plugin : m_plugins) {
        descriptions.append(QStringLiteral("%1 (%2): %3")
                                .arg(plugin->name(), plugin->version(), plugin->description()));
    }
    return descriptions;
}

} // namespace qwm
