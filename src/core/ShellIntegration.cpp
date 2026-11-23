// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "ShellIntegration.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>

#ifdef Q_OS_WIN
#include <QSettings>
#endif

namespace qwm {

namespace {

const QString kMenuKey =
    QStringLiteral("HKEY_CURRENT_USER\\Software\\Classes\\*\\shell\\DiffScope");

} // namespace

bool ShellIntegration::isInstalled()
{
#ifdef Q_OS_WIN
    QSettings settings(kMenuKey, QSettings::NativeFormat);
    return settings.contains(QStringLiteral("command/."));
#else
    return false;
#endif
}

bool ShellIntegration::install(QString* error)
{
#ifdef Q_OS_WIN
    const QString application = QDir::toNativeSeparators(
        QFileInfo(QCoreApplication::applicationFilePath()).absoluteFilePath());

    QSettings menu(kMenuKey, QSettings::NativeFormat);
    menu.setValue(QStringLiteral("."), QCoreApplication::translate(
        "ShellIntegration", "Compare with DiffScope"));
    menu.setValue(QStringLiteral("Icon"), application + QStringLiteral(",0"));
    menu.setValue(QStringLiteral("MultiSelectModel"), QStringLiteral("Player"));
    menu.sync();

    if (menu.status() != QSettings::NoError) {
        if (error)
            *error = QCoreApplication::translate("ShellIntegration",
                                                 "Cannot write the shell registration.");
        return false;
    }

    QSettings command(kMenuKey + QStringLiteral("\\command"), QSettings::NativeFormat);
    command.setValue(QStringLiteral("."),
                     QStringLiteral("\"%1\" \"%2\"").arg(application, QStringLiteral("%1")));
    command.sync();
    if (command.status() != QSettings::NoError) {
        if (error)
            *error = QCoreApplication::translate("ShellIntegration",
                                                 "Cannot write the shell command.");
        return false;
    }
    return true;
#else
    Q_UNUSED(error);
    if (error)
        *error = QCoreApplication::translate(
            "ShellIntegration",
            "Shell integration is only available on Windows.");
    return false;
#endif
}

bool ShellIntegration::remove(QString* error)
{
#ifdef Q_OS_WIN
    QSettings menu(kMenuKey, QSettings::NativeFormat);
    menu.remove(QString());
    menu.sync();
    if (menu.status() != QSettings::NoError) {
        if (error)
            *error = QCoreApplication::translate("ShellIntegration",
                                                 "Cannot remove the shell registration.");
        return false;
    }
    return true;
#else
    Q_UNUSED(error);
    return false;
#endif
}

} // namespace qwm
