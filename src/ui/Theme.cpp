// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "Theme.h"

#include "core/Settings.h"

#include <QApplication>
#include <QPalette>
#include <QStyleFactory>

namespace qwm {

namespace {

ThemeMode g_mode = ThemeMode::Light;

QPalette lightPalette()
{
    QPalette pal;
    pal.setColor(QPalette::Window, QColor(0xf5, 0xf5, 0xf5));
    pal.setColor(QPalette::WindowText, QColor(0x1e, 0x1e, 0x1e));
    pal.setColor(QPalette::Base, QColor(0xff, 0xff, 0xff));
    pal.setColor(QPalette::AlternateBase, QColor(0xf0, 0xf4, 0xf8));
    pal.setColor(QPalette::ToolTipBase, QColor(0xff, 0xff, 0xdc));
    pal.setColor(QPalette::ToolTipText, QColor(0x1e, 0x1e, 0x1e));
    pal.setColor(QPalette::Text, QColor(0x1e, 0x1e, 0x1e));
    pal.setColor(QPalette::Button, QColor(0xf0, 0xf0, 0xf0));
    pal.setColor(QPalette::ButtonText, QColor(0x1e, 0x1e, 0x1e));
    pal.setColor(QPalette::BrightText, Qt::red);
    pal.setColor(QPalette::Link, QColor(0x0b, 0x5c, 0xab));
    pal.setColor(QPalette::Highlight, QColor(0x2a, 0x76, 0xd2));
    pal.setColor(QPalette::HighlightedText, Qt::white);
    pal.setColor(QPalette::Disabled, QPalette::Text, QColor(0x9a, 0x9a, 0x9a));
    pal.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(0x9a, 0x9a, 0x9a));
    return pal;
}

QPalette darkPalette()
{
    QPalette pal;
    pal.setColor(QPalette::Window, QColor(0x2b, 0x2b, 0x2b));
    pal.setColor(QPalette::WindowText, QColor(0xdc, 0xdc, 0xdc));
    pal.setColor(QPalette::Base, QColor(0x1e, 0x1e, 0x1e));
    pal.setColor(QPalette::AlternateBase, QColor(0x26, 0x2b, 0x30));
    pal.setColor(QPalette::ToolTipBase, QColor(0x3c, 0x3c, 0x3c));
    pal.setColor(QPalette::ToolTipText, QColor(0xdc, 0xdc, 0xdc));
    pal.setColor(QPalette::Text, QColor(0xdc, 0xdc, 0xdc));
    pal.setColor(QPalette::Button, QColor(0x35, 0x35, 0x35));
    pal.setColor(QPalette::ButtonText, QColor(0xdc, 0xdc, 0xdc));
    pal.setColor(QPalette::BrightText, Qt::red);
    pal.setColor(QPalette::Link, QColor(0x64, 0xb5, 0xf6));
    pal.setColor(QPalette::Highlight, QColor(0x2a, 0x76, 0xd2));
    pal.setColor(QPalette::HighlightedText, Qt::white);
    pal.setColor(QPalette::Disabled, QPalette::Text, QColor(0x80, 0x80, 0x80));
    pal.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(0x80, 0x80, 0x80));
    return pal;
}

QString lightStyleSheet()
{
    return QStringLiteral(R"(
QMainWindow, QDialog { background: #f5f5f5; }
QToolBar { border: none; spacing: 4px; padding: 3px; }
QStatusBar QLabel { padding: 0 8px; }
QTreeView, QTableView, QListView {
    alternate-background-color: #f0f4f8;
    selection-background-color: #2a76d2;
    selection-color: white;
}
QMdiArea { background: #d9d9d9; }
QTabBar::tab { padding: 4px 12px; }
QPlainTextEdit, QTextEdit { border: 1px solid #c0c0c0; }
QSplitter::handle { background: #d0d0d0; }
QPushButton { padding: 4px 14px; }
)");
}

QString darkStyleSheet()
{
    return QStringLiteral(R"(
QMainWindow, QDialog { background: #2b2b2b; }
QToolBar { border: none; spacing: 4px; padding: 3px; }
QStatusBar QLabel { padding: 0 8px; color: #dcdcdc; }
QTreeView, QTableView, QListView {
    alternate-background-color: #262b30;
    selection-background-color: #2a76d2;
    selection-color: white;
}
QMdiArea { background: #1e1e1e; }
QTabBar::tab { padding: 4px 12px; }
QPlainTextEdit, QTextEdit { border: 1px solid #444; }
QSplitter::handle { background: #3a3a3a; }
QPushButton { padding: 4px 14px; }
)");
}

} // namespace

void Theme::apply(QApplication& app, ThemeMode mode)
{
    g_mode = mode;
    if (mode == ThemeMode::System) {
        // 跟随系统调色板，仅统一控件风格。
        app.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
        app.setStyleSheet(app.palette().color(QPalette::Window).lightness() < 128
                              ? darkStyleSheet()
                              : lightStyleSheet());
        return;
    }
    app.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    const bool dark = (mode == ThemeMode::Dark);
    app.setPalette(dark ? darkPalette() : lightPalette());
    app.setStyleSheet(dark ? darkStyleSheet() : lightStyleSheet());
}

ThemeMode Theme::currentMode()
{
    return g_mode;
}

ThemeMode Theme::modeFromString(const QString& name)
{
    const QString n = name.trimmed().toLower();
    if (n == QLatin1String("dark"))
        return ThemeMode::Dark;
    if (n == QLatin1String("system"))
        return ThemeMode::System;
    return ThemeMode::Light;
}

QString Theme::modeName(ThemeMode mode)
{
    switch (mode) {
    case ThemeMode::Dark:   return QStringLiteral("dark");
    case ThemeMode::System: return QStringLiteral("system");
    case ThemeMode::Light:  break;
    }
    return QStringLiteral("light");
}

namespace {

bool darkNow()
{
    if (g_mode == ThemeMode::Dark)
        return true;
    if (g_mode == ThemeMode::Light)
        return false;
    return qApp && qApp->palette().color(QPalette::Window).lightness() < 128;
}

} // namespace

QColor Theme::defaultColor(const QString& key)
{
    const bool dark = darkNow();
    if (key == QLatin1String("diffAdded"))
        return dark ? QColor(0x24, 0x4a, 0x24) : QColor(0xd6, 0xff, 0xd6);
    if (key == QLatin1String("diffRemoved"))
        return dark ? QColor(0x5a, 0x2a, 0x2a) : QColor(0xff, 0xd6, 0xd6);
    if (key == QLatin1String("diffModified"))
        return dark ? QColor(0x4a, 0x42, 0x20) : QColor(0xff, 0xf0, 0xb3);
    if (key == QLatin1String("inlineDiff"))
        // 左侧行内差异使用纯黄色底：与黑色文字对比度高，避免红底黑字难以辨识。
        return dark ? QColor(0x7a, 0x6a, 0x00) : QColor(0xff, 0xff, 0x00);
    if (key == QLatin1String("moved"))
        return dark ? QColor(0x2f, 0x3f, 0x55) : QColor(0xdb, 0xe8, 0xff);
    if (key == QLatin1String("diffFiller"))
        return dark ? QColor(0x38, 0x38, 0x38) : QColor(0xe0, 0xe0, 0xe0);
    if (key == QLatin1String("diffCurrent"))
        return dark ? QColor(0x6b, 0x4a, 0x28) : QColor(0xff, 0xc9, 0x8f);
    if (key == QLatin1String("whitespace"))
        return dark ? QColor(0x7a, 0x8a, 0x9a) : QColor(0xa0, 0xb8, 0xd0);
    if (key == QLatin1String("margin"))
        return dark ? QColor(0x9a, 0x9a, 0x9a) : QColor(0x60, 0x60, 0x60);
    if (key == QLatin1String("folderSame"))
        return dark ? QColor(0x2b, 0x2b, 0x2b) : QColor(0xff, 0xff, 0xff);
    if (key == QLatin1String("folderDifferent"))
        return dark ? QColor(0x4a, 0x42, 0x20) : QColor(0xff, 0xf0, 0xb3);
    if (key == QLatin1String("folderLeftOnly"))
        return dark ? QColor(0x5a, 0x2a, 0x2a) : QColor(0xff, 0xd6, 0xd6);
    if (key == QLatin1String("folderRightOnly"))
        return dark ? QColor(0x24, 0x4a, 0x24) : QColor(0xd6, 0xff, 0xd6);
    if (key == QLatin1String("folderMiddleOnly"))
        return dark ? QColor(0x25, 0x3a, 0x55) : QColor(0xd6, 0xe8, 0xff);
    if (key == QLatin1String("folderConflict"))
        return dark ? QColor(0x5a, 0x3a, 0x20) : QColor(0xff, 0xd0, 0xa0);
    return QColor();
}

QColor Theme::color(const QString& key)
{
    return Settings::instance().color(key, defaultColor(key));
}

QList<QPair<QString, QString>> Theme::colorEntries()
{
    return {
        {QStringLiteral("diffAdded"), QStringLiteral("Added lines")},
        {QStringLiteral("diffRemoved"), QStringLiteral("Removed lines")},
        {QStringLiteral("diffModified"), QStringLiteral("Changed lines")},
        {QStringLiteral("inlineDiff"), QStringLiteral("Inline differences")},
        {QStringLiteral("moved"), QStringLiteral("Moved blocks")},
        {QStringLiteral("diffFiller"), QStringLiteral("Filler lines")},
        {QStringLiteral("diffCurrent"), QStringLiteral("Current difference")},
        {QStringLiteral("whitespace"), QStringLiteral("Whitespace characters")},
        {QStringLiteral("margin"), QStringLiteral("Line number margin")},
        {QStringLiteral("folderDifferent"), QStringLiteral("Folder: different")},
        {QStringLiteral("folderLeftOnly"), QStringLiteral("Folder: left only")},
        {QStringLiteral("folderRightOnly"), QStringLiteral("Folder: right only")},
        {QStringLiteral("folderMiddleOnly"), QStringLiteral("Folder: middle only")},
        {QStringLiteral("folderConflict"), QStringLiteral("Folder: conflict")},
    };
}

} // namespace qwm
