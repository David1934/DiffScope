// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QString>
#include <QStringList>

class QCoreApplication;
class QTranslator;

namespace qwm {

// 界面语言管理。语言代码使用 Qt 的命名方式（en、zh_CN、zh_TW）。
// 源字符串为英文，英文无需加载翻译文件；其余语言加载 :/i18n 下嵌入的 .qm。
class LanguageManager
{
public:
    static QStringList availableLanguages();
    // 语言的自称（不翻译），用于语言选择列表。
    static QString nativeName(const QString& code);
    // 读取设置中的语言；无效值回退到英文。
    static QString currentLanguage();

    // 安装/移除翻译器。切换语言后需要重启界面才能完全生效。
    static bool applyLanguage(QCoreApplication& app, const QString& code);

private:
    static QTranslator* s_translator;
};

} // namespace qwm
