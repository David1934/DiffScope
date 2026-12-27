cmake_minimum_required(VERSION 3.16)

project(DiffScope VERSION 1.1.0 LANGUAGES CXX)

# ---------------------------------------------------------------------------
# 全局设置
# ---------------------------------------------------------------------------
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

find_package(Qt6 6.2 REQUIRED COMPONENTS
    Widgets PrintSupport Network Concurrent)
find_package(Qt6 6.2 QUIET COMPONENTS LinguistTools)

# ---------------------------------------------------------------------------
# 源文件（新增/删除文件时请同步维护本清单与 diffscope.pro）
# ---------------------------------------------------------------------------
set(QWM_CORE_SOURCES
    src/core/BackupManager.cpp
    src/core/BuiltinPlugins.cpp
    src/core/DiffEngine.cpp
    src/core/FileFilter.cpp
    src/core/FolderCompareEngine.cpp
    src/core/LanguageManager.cpp
    src/core/MergeEngine.cpp
    src/core/OfficeTextExtractor.cpp
    src/core/PatchEngine.cpp
    src/core/PluginManager.cpp
    src/core/ReportWriter.cpp
    src/core/Settings.cpp
    src/core/ShellIntegration.cpp
    src/core/SyntaxManager.cpp
    src/core/TableCompareEngine.cpp
    src/core/TextDocument.cpp
)

set(QWM_CORE_HEADERS
    src/core/BackupManager.h
    src/core/BuiltinPlugins.h
    src/core/DiffEngine.h
    src/core/DiffTypes.h
    src/core/FileFilter.h
    src/core/FolderCompareEngine.h
    src/core/LanguageManager.h
    src/core/MergeEngine.h
    src/core/OfficeTextExtractor.h
    src/core/PatchEngine.h
    src/core/PluginInterface.h
    src/core/PluginManager.h
    src/core/ReportWriter.h
    src/core/Settings.h
    src/core/ShellIntegration.h
    src/core/SyntaxManager.h
    src/core/TableCompareEngine.h
    src/core/TextDocument.h
)

set(QWM_UI_SOURCES
    src/ui/BinaryCompareView.cpp
    src/ui/DiffPane.cpp
    src/ui/FileCompareView.cpp
    src/ui/FileCompareDialog.cpp
    src/ui/FolderCompareDialog.cpp
    src/ui/FolderCompareView.cpp
    src/ui/ImageCompareView.cpp
    src/ui/MainWindow.cpp
    src/ui/MergeDialog.cpp
    src/ui/OptionsDialog.cpp
    src/ui/OverviewBar.cpp
    src/ui/SyntaxHighlighter.cpp
    src/ui/TableCompareView.cpp
    src/ui/Theme.cpp
    src/ui/UiIcons.cpp
)

set(QWM_UI_HEADERS
    src/ui/BinaryCompareView.h
    src/ui/DiffPane.h
    src/ui/FileCompareView.h
    src/ui/FileCompareDialog.h
    src/ui/FolderCompareDialog.h
    src/ui/FolderCompareView.h
    src/ui/ImageCompareView.h
    src/ui/MainWindow.h
    src/ui/MergeDialog.h
    src/ui/OptionsDialog.h
    src/ui/OverviewBar.h
    src/ui/SyntaxHighlighter.h
    src/ui/TableCompareView.h
    src/ui/Theme.h
    src/ui/UiIcons.h
)

set(QWM_RESOURCES
    resources/qwm.qrc
)

# ---------------------------------------------------------------------------
# 可执行目标
# ---------------------------------------------------------------------------
add_executable(diffscope
    src/main.cpp
    ${QWM_CORE_SOURCES}
    ${QWM_CORE_HEADERS}
    ${QWM_UI_SOURCES}
    ${QWM_UI_HEADERS}
    ${QWM_RESOURCES}
)

set_target_properties(diffscope PROPERTIES OUTPUT_NAME "DiffScope")

# 版本号统一取自 project(... VERSION x.y.z)，以 QWM_VERSION 宏注入源码。
target_compile_definitions(diffscope PRIVATE "QWM_VERSION=\"${PROJECT_VERSION}\"")
target_include_directories(diffscope PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)

target_link_libraries(diffscope PRIVATE
    Qt6::Widgets
    Qt6::PrintSupport
    Qt6::Network
    Qt6::Concurrent
)

# ---------------------------------------------------------------------------
# 翻译：构建时由 lrelease 生成 .qm 并嵌入 :/i18n（源语言为英文）
# 若安装的 Qt 未带 LinguistTools，则跳过翻译嵌入，程序仍可正常构建运行。
# ---------------------------------------------------------------------------
if(Qt6LinguistTools_FOUND)
    qt_add_translations(diffscope
        TS_FILES
            ${CMAKE_CURRENT_SOURCE_DIR}/translations/diffscope_zh_CN.ts
            ${CMAKE_CURRENT_SOURCE_DIR}/translations/diffscope_zh_TW.ts
        RESOURCE_PREFIX "/i18n"
    )
else()
    message(WARNING "Qt6 LinguistTools not found: Chinese translations will not be embedded.")
endif()

if(MSVC)
    # 源码与注释均为 UTF-8，避免中文在 MSVC 下被误判。
    target_compile_options(diffscope PRIVATE /utf-8)
elseif(MINGW)
    # MinGW g++ 在中文 locale 下可能按本地代码页解析，显式声明 UTF-8 输入。
    target_compile_options(diffscope PRIVATE -finput-charset=UTF-8)
endif()

if(WIN32)
    set_target_properties(diffscope PROPERTIES WIN32_EXECUTABLE TRUE)
    # 嵌入应用图标等 Windows 资源（任务栏/资源管理器图标）。
    target_sources(diffscope PRIVATE resources/diffscope.rc)
elseif(APPLE)
    set_target_properties(diffscope PROPERTIES
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_GUI_IDENTIFIER "org.diffscope.DiffScope"
    )
endif()

# ---------------------------------------------------------------------------
# 安装规则
# ---------------------------------------------------------------------------
include(GNUInstallDirs)
install(TARGETS diffscope
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    BUNDLE DESTINATION .
)
