# ---------------------------------------------------------------------------
# DiffScope - qmake 工程文件
#
# 用法：
#   qmake diffscope.pro "CONFIG+=debug"    -> build/debug/DiffScope
#   qmake diffscope.pro "CONFIG+=release"  -> build/release/DiffScope
#
# 或者在 Qt Creator 中分别选择 Debug / Release 构建套件，工程会自动
# 生成到 build/debug 与 build/release 两个目录，互不覆盖。
# ---------------------------------------------------------------------------

TEMPLATE = app
TARGET   = DiffScope

QT += widgets printsupport network concurrent

CONFIG += c++17 warn_on
CONFIG -= qtquick

VERSION = 1.1.0
DEFINES += QWM_VERSION=\\\"$$VERSION\\\"

INCLUDEPATH += $$PWD/src

# ---------------------------------------------------------------------------
# 源文件（与 CMakeLists.txt 保持同步）
# ---------------------------------------------------------------------------
SOURCES += \
    src/main.cpp \
    src/core/BackupManager.cpp \
    src/core/BuiltinPlugins.cpp \
    src/core/DiffEngine.cpp \
    src/core/FileFilter.cpp \
    src/core/FolderCompareEngine.cpp \
    src/core/LanguageManager.cpp \
    src/core/MergeEngine.cpp \
    src/core/OfficeTextExtractor.cpp \
    src/core/PatchEngine.cpp \
    src/core/PluginManager.cpp \
    src/core/ReportWriter.cpp \
    src/core/Settings.cpp \
    src/core/ShellIntegration.cpp \
    src/core/SyntaxManager.cpp \
    src/core/TableCompareEngine.cpp \
    src/core/TextDocument.cpp \
    src/ui/BinaryCompareView.cpp \
    src/ui/DiffPane.cpp \
    src/ui/FileCompareView.cpp \
    src/ui/FileCompareDialog.cpp \
    src/ui/FolderCompareDialog.cpp \
    src/ui/FolderCompareView.cpp \
    src/ui/ImageCompareView.cpp \
    src/ui/MainWindow.cpp \
    src/ui/MergeDialog.cpp \
    src/ui/OptionsDialog.cpp \
    src/ui/OverviewBar.cpp \
    src/ui/SyntaxHighlighter.cpp \
    src/ui/TableCompareView.cpp \
    src/ui/Theme.cpp \
    src/ui/UiIcons.cpp

HEADERS += \
    src/core/BackupManager.h \
    src/core/BuiltinPlugins.h \
    src/core/DiffEngine.h \
    src/core/DiffTypes.h \
    src/core/FileFilter.h \
    src/core/FolderCompareEngine.h \
    src/core/LanguageManager.h \
    src/core/MergeEngine.h \
    src/core/OfficeTextExtractor.h \
    src/core/PatchEngine.h \
    src/core/PluginInterface.h \
    src/core/PluginManager.h \
    src/core/ReportWriter.h \
    src/core/Settings.h \
    src/core/ShellIntegration.h \
    src/core/SyntaxManager.h \
    src/core/TableCompareEngine.h \
    src/core/TextDocument.h \
    src/ui/BinaryCompareView.h \
    src/ui/DiffPane.h \
    src/ui/FileCompareView.h \
    src/ui/FileCompareDialog.h \
    src/ui/FolderCompareDialog.h \
    src/ui/FolderCompareView.h \
    src/ui/ImageCompareView.h \
    src/ui/MainWindow.h \
    src/ui/MergeDialog.h \
    src/ui/OptionsDialog.h \
    src/ui/OverviewBar.h \
    src/ui/SyntaxHighlighter.h \
    src/ui/TableCompareView.h \
    src/ui/Theme.h \
    src/ui/UiIcons.h

RESOURCES += resources/qwm.qrc

# ---------------------------------------------------------------------------
# 翻译：qmake 在构建时调用 lrelease，并把 .qm 嵌入 :/i18n
# ---------------------------------------------------------------------------
TRANSLATIONS += \
    $$PWD/translations/diffscope_zh_CN.ts \
    $$PWD/translations/diffscope_zh_TW.ts
CONFIG += lrelease embed_translations

# ---------------------------------------------------------------------------
# Debug / Release 输出目录
# ---------------------------------------------------------------------------
CONFIG(debug, debug|release) {
    DESTDIR     = $$PWD/build/debug
    OBJECTS_DIR = $$PWD/build/debug/obj
    MOC_DIR     = $$PWD/build/debug/moc
    RCC_DIR     = $$PWD/build/debug/rcc
    UI_DIR      = $$PWD/build/debug/ui
    DEFINES    += QWM_DEBUG_BUILD
} else {
    DESTDIR     = $$PWD/build/release
    OBJECTS_DIR = $$PWD/build/release/obj
    MOC_DIR     = $$PWD/build/release/moc
    RCC_DIR     = $$PWD/build/release/rcc
    UI_DIR      = $$PWD/build/release/ui
}

# ---------------------------------------------------------------------------
# 平台差异
# ---------------------------------------------------------------------------
win32 {
    # 无控制台窗口；如需查看 qDebug 输出可注释掉下面一行。
    CONFIG += windows
    # 嵌入应用图标等 Windows 资源（任务栏/资源管理器图标）。
    RC_FILE = resources/diffscope.rc
}

# 源文件统一为 UTF-8（无 BOM）。显式指定输入字符集，避免在中文 locale 下
# MinGW g++ 按本地代码页（GBK）误解析，也让编译结果与系统区域设置解耦。
win32-g++ {
    QMAKE_CXXFLAGS += -finput-charset=UTF-8
    QMAKE_CFLAGS   += -finput-charset=UTF-8
}

macx {
    # 使用 Qt 默认 Info.plist；如需自定义可设置 QMAKE_INFO_PLIST。
    CONFIG += app_bundle
}

unix:!macx {
    target.path = /usr/local/bin
    INSTALLS += target
}
