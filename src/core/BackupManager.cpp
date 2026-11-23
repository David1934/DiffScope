// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "BackupManager.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QObject>

namespace qwm {

namespace {

QString suffixFor(const BackupOptions& options)
{
    if (options.useTimestamp) {
        QString format = options.timestampFormat.trimmed();
        if (format.isEmpty())
            format = QStringLiteral("yyyyMMdd-HHmmss");
        return QStringLiteral(".") + QDateTime::currentDateTime().toString(format)
            + QStringLiteral(".bak");
    }
    return QStringLiteral(".bak");
}

} // namespace

QString BackupManager::backupPath(const QString& path,
                                  const QString& root,
                                  const BackupOptions& options)
{
    if (path.isEmpty())
        return QString();

    const QFileInfo info(path);
    const QString suffix = suffixFor(options);

    if (options.useGlobalDirectory && !options.globalDirectory.trimmed().isEmpty()) {
        QString relative = info.fileName();
        if (!root.isEmpty()) {
            QDir rootDir(root);
            const QString candidate = rootDir.relativeFilePath(info.absoluteFilePath());
            if (!candidate.startsWith(QLatin1String("..")))
                relative = candidate;
        }
        return QDir(options.globalDirectory).filePath(relative + suffix);
    }

    return info.absoluteFilePath() + suffix;
}

bool BackupManager::backupFile(const QString& path,
                               const QString& root,
                               const BackupOptions& options,
                               QString* error)
{
    if (!options.enabled)
        return true;

    const QFileInfo info(path);
    if (!info.exists() || !info.isFile())
        return true;

    QString destination = backupPath(path, root, options);
    if (destination.isEmpty())
        return true;

    const QString directory = QFileInfo(destination).absolutePath();
    if (!QDir().mkpath(directory)) {
        if (error)
            *error = QObject::tr("Cannot create backup directory: %1").arg(directory);
        return false;
    }

    // 避免同一秒内多次保存覆盖已有备份。
    if (QFile::exists(destination)) {
        const QString base = destination;
        int counter = 1;
        while (QFile::exists(destination)) {
            destination = QStringLiteral("%1.%2").arg(base).arg(counter);
            ++counter;
            if (counter > 999)
                break;
        }
    }

    if (!QFile::copy(path, destination)) {
        if (error)
            *error = QObject::tr("Cannot create backup: %1").arg(destination);
        return false;
    }

    // 保留原文件时间戳，便于后续比较。
    const QDateTime modified = info.lastModified();
    if (modified.isValid()) {
        QFile backupFile(destination);
        if (backupFile.open(QIODevice::ReadWrite))
            backupFile.setFileTime(modified, QFileDevice::FileModificationTime);
    }
    return true;
}

} // namespace qwm
