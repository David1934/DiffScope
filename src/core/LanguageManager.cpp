// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "LanguageManager.h"
#include "Settings.h"

#include <QCoreApplication>
#include <QLibraryInfo>
#include <QTranslator>

namespace qwm {

QTranslator* LanguageManager::s_translator = nullptr;

QStringList LanguageManager::availableLanguages()
{
    return {QStringLiteral("en"), QStringLiteral("zh_CN"), QStringLiteral("zh_TW")};
}

QString LanguageManager::nativeName(const QString& code)
{
    if (code == QLatin1String("zh_CN"))
        return QStringLiteral("简体中文");
    if (code == QLatin1String("zh_TW"))
        return QStringLiteral("繁體中文");
    return QStringLiteral("English");
}

QString LanguageManager::currentLanguage()
{
    const QString code = Settings::instance().language();
    if (availableLanguages().contains(code))
        return code;
    return QStringLiteral("en");
}

bool LanguageManager::applyLanguage(QCoreApplication& app, const QString& code)
{
    if (s_translator) {
        app.removeTranslator(s_translator);
        delete s_translator;
        s_translator = nullptr;
    }

    if (code.isEmpty() || code == QLatin1String("en"))
        return true;

    auto* translator = new QTranslator(&app);
    const QString name = QStringLiteral("diffscope_%1").arg(code);
    bool loaded = translator->load(QStringLiteral(":/i18n/") + name);
    if (!loaded) {
        // 非嵌入方式构建时的回退：可执行文件旁的 translations 目录。
        const QString dir = QCoreApplication::applicationDirPath()
            + QStringLiteral("/translations");
        loaded = translator->load(name, dir);
    }
    if (!loaded) {
        delete translator;
        return false;
    }

    app.installTranslator(translator);
    s_translator = translator;

    // 可选：加载 Qt 自带的标准对话框翻译。
    auto* qtTranslator = new QTranslator(&app);
    const QString qtName = QStringLiteral("qtbase_%1").arg(code);
    if (qtTranslator->load(qtName, QLibraryInfo::path(QLibraryInfo::TranslationsPath)))
        app.installTranslator(qtTranslator);
    else
        delete qtTranslator;

    return true;
}

} // namespace qwm
