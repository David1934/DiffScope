// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "DiffEngine.h"

#include <QByteArray>
#include <QColor>
#include <QString>
#include <QStringList>
#include <QVariant>

#include <memory>

class QSettings;

namespace qwm {

struct EditorOptions {
    QString fontFamily = QStringLiteral("Consolas");
    int fontSize = 10;
    bool wordWrap = false;
    bool showLineNumbers = true;
    bool highlightSyntax = true;
    bool showWhitespace = false;
    int tabWidth = 4;
    bool tabUseSpaces = true;
    bool autoIndent = true;
    bool highlightCurrentLine = true;
};

// 备份策略（对应 WinMerge 的 Backup Files 页）。
struct BackupOptions {
    bool enabled = false;
    bool forFileCompare = true;
    bool forFolderCompare = true;
    bool useGlobalDirectory = false;
    QString globalDirectory;
    bool useTimestamp = false;
    QString timestampFormat = QStringLiteral("yyyyMMdd-HHmmss");
};

// 文件夹比较的补充选项（WinMerge Compare>Folder 细项）。
struct FolderExtraOptions {
    bool stopAfterFirstDiff = false;
    int timestampToleranceSec = 2;
    bool ignoreReparsePoints = true;
    int bigFileThresholdMB = 4;
    int threadCount = 0;                 // 0 表示自动
    bool detectRenames = false;
    bool includeUniqueSubdirs = false;
};

// 全局设置（INI 格式）。portable 模式下配置保存在可执行文件同级目录。
class Settings
{
public:
    static Settings& instance();

    void setPortableMode(bool portable);
    bool portableMode() const { return m_portable; }
    QString settingsPath() const;
    void sync();

    QVariant value(const QString& key, const QVariant& defaultValue = QVariant()) const;
    void setValue(const QString& key, const QVariant& value);
    void remove(const QString& key);
    bool contains(const QString& key) const;

    DiffEngine::Options diffOptions() const;
    void setDiffOptions(const DiffEngine::Options& options);

    EditorOptions editorOptions() const;
    void setEditorOptions(const EditorOptions& options);

    BackupOptions backupOptions() const;
    void setBackupOptions(const BackupOptions& options);

    FolderExtraOptions folderExtraOptions() const;
    void setFolderExtraOptions(const FolderExtraOptions& options);

    // 可配置颜色。key 见 Theme::colorKeys()，如 "diffAdded"。
    QColor color(const QString& key, const QColor& fallback) const;
    void setColor(const QString& key, const QColor& color);
    void resetColors();

    // 行过滤器（显示）与替换过滤器（比较前替换）。
    QStringList replaceFilters() const;
    void setReplaceFilters(const QStringList& filters);

    // 外部编辑器命令行，支持 $file 与 $linenum。
    QString externalEditor() const;
    void setExternalEditor(const QString& command);

    // Esc 关闭策略：0 关闭标签，1 关闭比较窗口，2 禁用。
    int escPolicy() const;
    void setEscPolicy(int policy);

    // 打开文本文件时使用的编码；Auto 表示自动探测。
    TextEncoding fileEncoding() const;
    void setFileEncoding(TextEncoding encoding);

    bool autoReload() const;
    void setAutoReload(bool value);
    bool firstDiffOnOpen() const;
    void setFirstDiffOnOpen(bool value);
    bool preserveTimestamps() const;
    void setPreserveTimestamps(bool value);
    bool deleteToTrash() const;
    void setDeleteToTrash(bool value);

    // 二进制比较视图选项。
    int binaryBytesPerRow() const;
    void setBinaryBytesPerRow(int value);
    int binaryOffsetRadix() const;        // 16 或 10
    void setBinaryOffsetRadix(int radix);
    bool binaryBigEndianWords() const;
    void setBinaryBigEndianWords(bool value);

    // 表格比较视图选项。
    QString tableDelimiter() const;       // 空表示自动
    void setTableDelimiter(const QString& value);
    QString tableQuote() const;
    void setTableQuote(const QString& value);
    bool tableHasHeader() const;
    void setTableHasHeader(bool value);
    int tableKeyColumn() const;
    void setTableKeyColumn(int column);

    // 图像 OCR（外部 tesseract）。
    bool imageOcrEnabled() const;
    void setImageOcrEnabled(bool value);

    QStringList recentFiles() const;
    void addRecentFile(const QString& path);
    void clearRecentFiles();
    int maxRecentFiles() const { return 20; }

    QStringList recentProjects() const;
    void addRecentProject(const QString& path);

    QString lastDirectory() const;
    void setLastDirectory(const QString& path);

    QByteArray windowGeometry() const;
    void setWindowGeometry(const QByteArray& data);
    QByteArray windowState() const;
    void setWindowState(const QByteArray& data);

    bool singleInstance() const;
    bool confirmExit() const;
    QString language() const;
    void setLanguage(const QString& code);
    bool folderRecursive() const;
    bool folderShowSameFiles() const;
    void setFolderShowSameFiles(bool value);
    void setFolderRecursive(bool value);
    bool folderIncludeHidden() const;
    int folderCompareMethod() const;
    void setFolderCompareMethod(int method);
    bool folderIgnoreCase() const;
    void setFolderIgnoreCase(bool value);
    QString folderFilter() const;
    void setFolderFilter(const QString& filter);
    QStringList folderExcludedDirectories() const;
    void setFolderExcludedDirectories(const QStringList& names);
    // 文件夹比较的文件匹配范围：0 全部，1 仅左侧，2 仅右侧。
    int folderMatchScope() const;
    void setFolderMatchScope(int scope);

    // 上一次“比较文件夹”使用的左右目录，用于下次打开对话框时回填。
    QString lastFolderCompareLeft() const;
    QString lastFolderCompareRight() const;
    void setLastFolderComparePair(const QString& left, const QString& right);
    // 最近打开的文件历史（最近优先），用于 Compare Files 对话框下拉选择。
    QStringList fileCompareLeftHistory() const;
    void setFileCompareLeftHistory(const QStringList& paths);
    QStringList fileCompareRightHistory() const;
    void setFileCompareRightHistory(const QStringList& paths);
    // 最近使用的文件夹历史（最近优先），用于对话框下拉选择。
    QStringList folderCompareLeftHistory() const;
    void setFolderCompareLeftHistory(const QStringList& paths);
    QStringList folderCompareRightHistory() const;
    void setFolderCompareRightHistory(const QStringList& paths);
    bool backupFiles() const;
    QString pluginDirectory() const;
    bool pluginEnabled(const QString& name) const;
    void setPluginEnabled(const QString& name, bool enabled);

private:
    Settings();
    ~Settings();
    Settings(const Settings&) = delete;
    Settings& operator=(const Settings&) = delete;

    QSettings* settings() const;
    void ensureBackend();

    bool m_portable = false;
    mutable std::unique_ptr<QSettings> m_settings;
};

} // namespace qwm
