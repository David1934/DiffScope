// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QColor>
#include <QList>
#include <QPair>
#include <QString>

class QApplication;

namespace qwm {

enum class ThemeMode {
    Light,
    Dark,
    System
};

// 应用全局外观（Fusion 风格 + 调色板 + 样式表）。
// 所有平台使用同一套样式，避免各平台默认样式差异导致界面错位。
class Theme
{
public:
    static void apply(QApplication& app, ThemeMode mode = ThemeMode::Light);
    static ThemeMode currentMode();
    static ThemeMode modeFromString(const QString& name);
    static QString modeName(ThemeMode mode);

    // 颜色细项。key 取值见 colorEntries()；用户可在选项对话框中覆盖。
    static QColor color(const QString& key);
    static QColor defaultColor(const QString& key);
    // (key, 英文标签) 列表，供选项对话框生成颜色按钮。
    static QList<QPair<QString, QString>> colorEntries();
};

} // namespace qwm
