// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "Settings.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QSettings>
#include <QStandardPaths>

namespace qwm {

namespace {

QString key(const QString& group, const QString& name)
{
    return group + QLatin1Char('/') + name;
}

} // namespace

Settings& Settings::instance()
{
    static Settings settings;
    return settings;
}

Settings::Settings()
{
    const QString portablePath = QDir(QCoreApplication::applicationDirPath())
                                     .filePath(QStringLiteral("diffscope.ini"));
    m_portable = QFile::exists(portablePath);
}

Settings::~Settings() = default;

void Settings::setPortableMode(bool portable)
{
    if (m_portable == portable)
        return;
    m_portable = portable;
    m_settings.reset();
}

void Settings::ensureBackend()
{
    if (m_settings)
        return;

    if (m_portable) {
        const QString path = QDir(QCoreApplication::applicationDirPath())
                                 .filePath(QStringLiteral("diffscope.ini"));
        m_settings = std::make_unique<QSettings>(path, QSettings::IniFormat);
    } else {
        const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
        QDir().mkpath(dir);
        const QString path = QDir(dir).filePath(QStringLiteral("diffscope.ini"));
        m_settings = std::make_unique<QSettings>(path, QSettings::IniFormat);
    }
    m_settings->setFallbacksEnabled(false);
}

QSettings* Settings::settings() const
{
    const_cast<Settings*>(this)->ensureBackend();
    return m_settings.get();
}

QString Settings::settingsPath() const
{
    return settings()->fileName();
}

void Settings::sync()
{
    if (m_settings)
        m_settings->sync();
}

QVariant Settings::value(const QString& name, const QVariant& defaultValue) const
{
    return settings()->value(name, defaultValue);
}

void Settings::setValue(const QString& name, const QVariant& value)
{
    settings()->setValue(name, value);
}

void Settings::remove(const QString& name)
{
    settings()->remove(name);
}

bool Settings::contains(const QString& name) const
{
    return settings()->contains(name);
}

DiffEngine::Options Settings::diffOptions() const
{
    DiffEngine::Options options;
    options.ignoreCase = settings()->value(key(QStringLiteral("General"), QStringLiteral("IgnoreCase")), false).toBool();
    options.whitespace = static_cast<DiffEngine::Whitespace>(
        settings()->value(key(QStringLiteral("General"), QStringLiteral("Whitespace")), 0).toInt());
    options.ignoreBlankLines = settings()->value(key(QStringLiteral("General"), QStringLiteral("IgnoreBlankLines")), false).toBool();
    options.ignoreEol = settings()->value(key(QStringLiteral("General"), QStringLiteral("IgnoreEol")), true).toBool();
    options.wordLevel = settings()->value(key(QStringLiteral("General"), QStringLiteral("WordLevel")), true).toBool();
    options.charLevel = settings()->value(key(QStringLiteral("General"), QStringLiteral("CharLevel")), false).toBool();
    options.maxEditDistance = settings()->value(key(QStringLiteral("General"), QStringLiteral("MaxEditDistance")), 2500).toInt();
    options.timeBudgetMs = settings()->value(key(QStringLiteral("General"), QStringLiteral("TimeBudgetMs")), 8000).toInt();
    options.ignoreNumbers = settings()->value(key(QStringLiteral("General"), QStringLiteral("IgnoreNumbers")), false).toBool();
    options.ignoreComments = settings()->value(key(QStringLiteral("General"), QStringLiteral("IgnoreComments")), false).toBool();
    options.commentStyle = static_cast<DiffEngine::CommentStyle>(
        settings()->value(key(QStringLiteral("General"), QStringLiteral("CommentStyle")), 0).toInt());
    options.ignoreMissingEol = settings()->value(key(QStringLiteral("General"), QStringLiteral("IgnoreMissingEol")), false).toBool();
    options.ignoreCodepage = settings()->value(key(QStringLiteral("General"), QStringLiteral("IgnoreCodepage")), true).toBool();
    options.algorithm = static_cast<DiffEngine::Algorithm>(
        settings()->value(key(QStringLiteral("General"), QStringLiteral("Algorithm")), 0).toInt());
    options.detectMovedBlocks = settings()->value(key(QStringLiteral("General"), QStringLiteral("DetectMovedBlocks")), false).toBool();
    return options;
}

void Settings::setDiffOptions(const DiffEngine::Options& options)
{
    settings()->setValue(key(QStringLiteral("General"), QStringLiteral("IgnoreCase")), options.ignoreCase);
    settings()->setValue(key(QStringLiteral("General"), QStringLiteral("Whitespace")), int(options.whitespace));
    settings()->setValue(key(QStringLiteral("General"), QStringLiteral("IgnoreBlankLines")), options.ignoreBlankLines);
    settings()->setValue(key(QStringLiteral("General"), QStringLiteral("IgnoreEol")), options.ignoreEol);
    settings()->setValue(key(QStringLiteral("General"), QStringLiteral("WordLevel")), options.wordLevel);
    settings()->setValue(key(QStringLiteral("General"), QStringLiteral("CharLevel")), options.charLevel);
    settings()->setValue(key(QStringLiteral("General"), QStringLiteral("MaxEditDistance")), options.maxEditDistance);
    settings()->setValue(key(QStringLiteral("General"), QStringLiteral("TimeBudgetMs")), options.timeBudgetMs);
    settings()->setValue(key(QStringLiteral("General"), QStringLiteral("IgnoreNumbers")), options.ignoreNumbers);
    settings()->setValue(key(QStringLiteral("General"), QStringLiteral("IgnoreComments")), options.ignoreComments);
    settings()->setValue(key(QStringLiteral("General"), QStringLiteral("CommentStyle")), int(options.commentStyle));
    settings()->setValue(key(QStringLiteral("General"), QStringLiteral("IgnoreMissingEol")), options.ignoreMissingEol);
    settings()->setValue(key(QStringLiteral("General"), QStringLiteral("IgnoreCodepage")), options.ignoreCodepage);
    settings()->setValue(key(QStringLiteral("General"), QStringLiteral("Algorithm")), int(options.algorithm));
    settings()->setValue(key(QStringLiteral("General"), QStringLiteral("DetectMovedBlocks")), options.detectMovedBlocks);
}

EditorOptions Settings::editorOptions() const
{
    EditorOptions options;
    options.fontFamily = settings()->value(key(QStringLiteral("Editor"), QStringLiteral("FontFamily")),
                                           options.fontFamily).toString();
    options.fontSize = settings()->value(key(QStringLiteral("Editor"), QStringLiteral("FontSize")),
                                         options.fontSize).toInt();
    options.wordWrap = settings()->value(key(QStringLiteral("Editor"), QStringLiteral("WordWrap")),
                                         options.wordWrap).toBool();
    options.showLineNumbers = settings()->value(key(QStringLiteral("Editor"), QStringLiteral("ShowLineNumbers")),
                                                options.showLineNumbers).toBool();
    options.highlightSyntax = settings()->value(key(QStringLiteral("Editor"), QStringLiteral("HighlightSyntax")),
                                                options.highlightSyntax).toBool();
    options.showWhitespace = settings()->value(key(QStringLiteral("Editor"), QStringLiteral("ShowWhitespace")),
                                               options.showWhitespace).toBool();
    options.tabWidth = settings()->value(key(QStringLiteral("Editor"), QStringLiteral("TabWidth")),
                                         options.tabWidth).toInt();
    options.tabUseSpaces = settings()->value(key(QStringLiteral("Editor"), QStringLiteral("TabUseSpaces")),
                                             options.tabUseSpaces).toBool();
    options.autoIndent = settings()->value(key(QStringLiteral("Editor"), QStringLiteral("AutoIndent")),
                                           options.autoIndent).toBool();
    options.highlightCurrentLine = settings()->value(key(QStringLiteral("Editor"), QStringLiteral("HighlightCurrentLine")),
                                                     options.highlightCurrentLine).toBool();
    return options;
}

void Settings::setEditorOptions(const EditorOptions& options)
{
    settings()->setValue(key(QStringLiteral("Editor"), QStringLiteral("FontFamily")), options.fontFamily);
    settings()->setValue(key(QStringLiteral("Editor"), QStringLiteral("FontSize")), options.fontSize);
    settings()->setValue(key(QStringLiteral("Editor"), QStringLiteral("WordWrap")), options.wordWrap);
    settings()->setValue(key(QStringLiteral("Editor"), QStringLiteral("ShowLineNumbers")), options.showLineNumbers);
    settings()->setValue(key(QStringLiteral("Editor"), QStringLiteral("HighlightSyntax")), options.highlightSyntax);
    settings()->setValue(key(QStringLiteral("Editor"), QStringLiteral("ShowWhitespace")), options.showWhitespace);
    settings()->setValue(key(QStringLiteral("Editor"), QStringLiteral("TabWidth")), options.tabWidth);
    settings()->setValue(key(QStringLiteral("Editor"), QStringLiteral("TabUseSpaces")), options.tabUseSpaces);
    settings()->setValue(key(QStringLiteral("Editor"), QStringLiteral("AutoIndent")), options.autoIndent);
    settings()->setValue(key(QStringLiteral("Editor"), QStringLiteral("HighlightCurrentLine")), options.highlightCurrentLine);
}

QStringList Settings::recentFiles() const
{
    return settings()->value(key(QStringLiteral("Recent"), QStringLiteral("Files"))).toStringList();
}

void Settings::addRecentFile(const QString& path)
{
    if (path.isEmpty())
        return;
    QStringList files = recentFiles();
    files.removeAll(path);
    files.prepend(path);
    while (files.size() > maxRecentFiles())
        files.removeLast();
    settings()->setValue(key(QStringLiteral("Recent"), QStringLiteral("Files")), files);
}

void Settings::clearRecentFiles()
{
    settings()->remove(key(QStringLiteral("Recent"), QStringLiteral("Files")));
}

QStringList Settings::recentProjects() const
{
    return settings()->value(key(QStringLiteral("Recent"), QStringLiteral("Projects"))).toStringList();
}

void Settings::addRecentProject(const QString& path)
{
    if (path.isEmpty())
        return;
    QStringList projects = recentProjects();
    projects.removeAll(path);
    projects.prepend(path);
    while (projects.size() > 10)
        projects.removeLast();
    settings()->setValue(key(QStringLiteral("Recent"), QStringLiteral("Projects")), projects);
}

QString Settings::lastDirectory() const
{
    return settings()->value(key(QStringLiteral("Directories"), QStringLiteral("Last"))).toString();
}

void Settings::setLastDirectory(const QString& path)
{
    settings()->setValue(key(QStringLiteral("Directories"), QStringLiteral("Last")), path);
}

QByteArray Settings::windowGeometry() const
{
    return settings()->value(key(QStringLiteral("Window"), QStringLiteral("Geometry"))).toByteArray();
}

void Settings::setWindowGeometry(const QByteArray& data)
{
    settings()->setValue(key(QStringLiteral("Window"), QStringLiteral("Geometry")), data);
}

QByteArray Settings::windowState() const
{
    return settings()->value(key(QStringLiteral("Window"), QStringLiteral("State"))).toByteArray();
}

void Settings::setWindowState(const QByteArray& data)
{
    settings()->setValue(key(QStringLiteral("Window"), QStringLiteral("State")), data);
}

bool Settings::singleInstance() const
{
    return settings()->value(key(QStringLiteral("General"), QStringLiteral("SingleInstance")), true).toBool();
}

bool Settings::confirmExit() const
{
    return settings()->value(key(QStringLiteral("General"), QStringLiteral("ConfirmExit")), true).toBool();
}

QString Settings::language() const
{
    return settings()->value(key(QStringLiteral("General"), QStringLiteral("Language")),
                             QStringLiteral("en")).toString();
}

void Settings::setLanguage(const QString& code)
{
    settings()->setValue(key(QStringLiteral("General"), QStringLiteral("Language")), code);
}

bool Settings::folderRecursive() const
{
    return settings()->value(key(QStringLiteral("Folder"), QStringLiteral("Recursive")), true).toBool();
}

void Settings::setFolderRecursive(bool value)
{
    settings()->setValue(key(QStringLiteral("Folder"), QStringLiteral("Recursive")), value);
}

bool Settings::folderShowSameFiles() const
{
    return settings()->value(key(QStringLiteral("Folder"), QStringLiteral("ShowSameFiles")), false).toBool();
}

void Settings::setFolderShowSameFiles(bool value)
{
    settings()->setValue(key(QStringLiteral("Folder"), QStringLiteral("ShowSameFiles")), value);
}

bool Settings::folderIncludeHidden() const
{
    return settings()->value(key(QStringLiteral("Folder"), QStringLiteral("IncludeHidden")), false).toBool();
}

int Settings::folderCompareMethod() const
{
    return settings()->value(key(QStringLiteral("Folder"), QStringLiteral("Method")), 0).toInt();
}

void Settings::setFolderCompareMethod(int method)
{
    settings()->setValue(key(QStringLiteral("Folder"), QStringLiteral("Method")), method);
}

bool Settings::folderIgnoreCase() const
{
    return settings()->value(key(QStringLiteral("Folder"), QStringLiteral("IgnoreCase")), false).toBool();
}

void Settings::setFolderIgnoreCase(bool value)
{
    settings()->setValue(key(QStringLiteral("Folder"), QStringLiteral("IgnoreCase")), value);
}

QString Settings::folderFilter() const
{
    return settings()->value(key(QStringLiteral("Folder"), QStringLiteral("Filter"))).toString();
}

void Settings::setFolderFilter(const QString& filter)
{
    settings()->setValue(key(QStringLiteral("Folder"), QStringLiteral("Filter")), filter);
}

QStringList Settings::folderExcludedDirectories() const
{
    return settings()->value(key(QStringLiteral("Folder"), QStringLiteral("ExcludedDirectories")))
        .toStringList();
}

void Settings::setFolderExcludedDirectories(const QStringList& names)
{
    settings()->setValue(key(QStringLiteral("Folder"), QStringLiteral("ExcludedDirectories")),
                         names);
}

int Settings::folderMatchScope() const
{
    return settings()->value(key(QStringLiteral("Folder"), QStringLiteral("MatchScope")), 0)
        .toInt();
}

void Settings::setFolderMatchScope(int scope)
{
    settings()->setValue(key(QStringLiteral("Folder"), QStringLiteral("MatchScope")),
                         qBound(0, scope, 3));
}

QString Settings::lastFolderCompareLeft() const
{
    return settings()->value(key(QStringLiteral("Folder"), QStringLiteral("LastLeft")))
        .toString();
}

QString Settings::lastFolderCompareRight() const
{
    return settings()->value(key(QStringLiteral("Folder"), QStringLiteral("LastRight")))
        .toString();
}

void Settings::setLastFolderComparePair(const QString& left, const QString& right)
{
    settings()->setValue(key(QStringLiteral("Folder"), QStringLiteral("LastLeft")), left);
    settings()->setValue(key(QStringLiteral("Folder"), QStringLiteral("LastRight")), right);
}

QStringList Settings::fileCompareLeftHistory() const
{
    return settings()->value(key(QStringLiteral("File"), QStringLiteral("LeftHistory")))
        .toStringList();
}

void Settings::setFileCompareLeftHistory(const QStringList& paths)
{
    settings()->setValue(key(QStringLiteral("File"), QStringLiteral("LeftHistory")), paths);
}

QStringList Settings::fileCompareRightHistory() const
{
    return settings()->value(key(QStringLiteral("File"), QStringLiteral("RightHistory")))
        .toStringList();
}

void Settings::setFileCompareRightHistory(const QStringList& paths)
{
    settings()->setValue(key(QStringLiteral("File"), QStringLiteral("RightHistory")), paths);
}

QStringList Settings::folderCompareLeftHistory() const
{
    return settings()->value(key(QStringLiteral("Folder"), QStringLiteral("LeftHistory")))
        .toStringList();
}

void Settings::setFolderCompareLeftHistory(const QStringList& paths)
{
    settings()->setValue(key(QStringLiteral("Folder"), QStringLiteral("LeftHistory")), paths);
}

QStringList Settings::folderCompareRightHistory() const
{
    return settings()->value(key(QStringLiteral("Folder"), QStringLiteral("RightHistory")))
        .toStringList();
}

void Settings::setFolderCompareRightHistory(const QStringList& paths)
{
    settings()->setValue(key(QStringLiteral("Folder"), QStringLiteral("RightHistory")), paths);
}

BackupOptions Settings::backupOptions() const
{
    BackupOptions options;
    options.enabled = settings()->value(key(QStringLiteral("Backup"), QStringLiteral("Enabled")), false).toBool();
    options.forFileCompare = settings()->value(key(QStringLiteral("Backup"), QStringLiteral("ForFileCompare")), true).toBool();
    options.forFolderCompare = settings()->value(key(QStringLiteral("Backup"), QStringLiteral("ForFolderCompare")), true).toBool();
    options.useGlobalDirectory = settings()->value(key(QStringLiteral("Backup"), QStringLiteral("UseGlobalDirectory")), false).toBool();
    options.globalDirectory = settings()->value(key(QStringLiteral("Backup"), QStringLiteral("GlobalDirectory"))).toString();
    options.useTimestamp = settings()->value(key(QStringLiteral("Backup"), QStringLiteral("UseTimestamp")), false).toBool();
    options.timestampFormat = settings()->value(key(QStringLiteral("Backup"), QStringLiteral("TimestampFormat")),
                                                options.timestampFormat).toString();
    return options;
}

void Settings::setBackupOptions(const BackupOptions& options)
{
    settings()->setValue(key(QStringLiteral("Backup"), QStringLiteral("Enabled")), options.enabled);
    settings()->setValue(key(QStringLiteral("Backup"), QStringLiteral("ForFileCompare")), options.forFileCompare);
    settings()->setValue(key(QStringLiteral("Backup"), QStringLiteral("ForFolderCompare")), options.forFolderCompare);
    settings()->setValue(key(QStringLiteral("Backup"), QStringLiteral("UseGlobalDirectory")), options.useGlobalDirectory);
    settings()->setValue(key(QStringLiteral("Backup"), QStringLiteral("GlobalDirectory")), options.globalDirectory);
    settings()->setValue(key(QStringLiteral("Backup"), QStringLiteral("UseTimestamp")), options.useTimestamp);
    settings()->setValue(key(QStringLiteral("Backup"), QStringLiteral("TimestampFormat")), options.timestampFormat);
}

FolderExtraOptions Settings::folderExtraOptions() const
{
    FolderExtraOptions options;
    options.stopAfterFirstDiff = settings()->value(key(QStringLiteral("Folder"), QStringLiteral("StopAfterFirstDiff")), false).toBool();
    options.timestampToleranceSec = settings()->value(key(QStringLiteral("Folder"), QStringLiteral("TimestampTolerance")), 2).toInt();
    options.ignoreReparsePoints = settings()->value(key(QStringLiteral("Folder"), QStringLiteral("IgnoreReparsePoints")), true).toBool();
    options.bigFileThresholdMB = settings()->value(key(QStringLiteral("Folder"), QStringLiteral("BigFileThresholdMB")), 4).toInt();
    options.threadCount = settings()->value(key(QStringLiteral("Folder"), QStringLiteral("ThreadCount")), 0).toInt();
    options.detectRenames = settings()->value(key(QStringLiteral("Folder"), QStringLiteral("DetectRenames")), false).toBool();
    options.includeUniqueSubdirs = settings()->value(key(QStringLiteral("Folder"), QStringLiteral("IncludeUniqueSubdirs")), false).toBool();
    return options;
}

void Settings::setFolderExtraOptions(const FolderExtraOptions& options)
{
    settings()->setValue(key(QStringLiteral("Folder"), QStringLiteral("StopAfterFirstDiff")), options.stopAfterFirstDiff);
    settings()->setValue(key(QStringLiteral("Folder"), QStringLiteral("TimestampTolerance")), options.timestampToleranceSec);
    settings()->setValue(key(QStringLiteral("Folder"), QStringLiteral("IgnoreReparsePoints")), options.ignoreReparsePoints);
    settings()->setValue(key(QStringLiteral("Folder"), QStringLiteral("BigFileThresholdMB")), options.bigFileThresholdMB);
    settings()->setValue(key(QStringLiteral("Folder"), QStringLiteral("ThreadCount")), options.threadCount);
    settings()->setValue(key(QStringLiteral("Folder"), QStringLiteral("DetectRenames")), options.detectRenames);
    settings()->setValue(key(QStringLiteral("Folder"), QStringLiteral("IncludeUniqueSubdirs")), options.includeUniqueSubdirs);
}

QColor Settings::color(const QString& name, const QColor& fallback) const
{
    const QVariant stored = settings()->value(
        key(QStringLiteral("Appearance/Colors"), name));
    if (!stored.isValid())
        return fallback;
    const QColor color(stored.toString());
    return color.isValid() ? color : fallback;
}

void Settings::setColor(const QString& name, const QColor& color)
{
    settings()->setValue(key(QStringLiteral("Appearance/Colors"), name),
                         color.isValid() ? color.name(QColor::HexRgb) : QString());
}

void Settings::resetColors()
{
    settings()->remove(QStringLiteral("Appearance/Colors"));
}

QStringList Settings::replaceFilters() const
{
    return settings()->value(key(QStringLiteral("Compare"), QStringLiteral("ReplaceFilters"))).toStringList();
}

void Settings::setReplaceFilters(const QStringList& filters)
{
    settings()->setValue(key(QStringLiteral("Compare"), QStringLiteral("ReplaceFilters")), filters);
}

QString Settings::externalEditor() const
{
    return settings()->value(key(QStringLiteral("System"), QStringLiteral("ExternalEditor"))).toString();
}

void Settings::setExternalEditor(const QString& command)
{
    settings()->setValue(key(QStringLiteral("System"), QStringLiteral("ExternalEditor")), command);
}

int Settings::escPolicy() const
{
    return settings()->value(key(QStringLiteral("General"), QStringLiteral("EscPolicy")), 0).toInt();
}

void Settings::setEscPolicy(int policy)
{
    settings()->setValue(key(QStringLiteral("General"), QStringLiteral("EscPolicy")), policy);
}

TextEncoding Settings::fileEncoding() const
{
    const int value = settings()->value(key(QStringLiteral("File"), QStringLiteral("Encoding")),
                                        int(TextEncoding::Auto)).toInt();
    return static_cast<TextEncoding>(value);
}

void Settings::setFileEncoding(TextEncoding encoding)
{
    settings()->setValue(key(QStringLiteral("File"), QStringLiteral("Encoding")),
                         int(encoding));
}

bool Settings::autoReload() const
{
    return settings()->value(key(QStringLiteral("General"), QStringLiteral("AutoReload")), true).toBool();
}

void Settings::setAutoReload(bool value)
{
    settings()->setValue(key(QStringLiteral("General"), QStringLiteral("AutoReload")), value);
}

bool Settings::firstDiffOnOpen() const
{
    return settings()->value(key(QStringLiteral("General"), QStringLiteral("FirstDiffOnOpen")), false).toBool();
}

void Settings::setFirstDiffOnOpen(bool value)
{
    settings()->setValue(key(QStringLiteral("General"), QStringLiteral("FirstDiffOnOpen")), value);
}

bool Settings::preserveTimestamps() const
{
    return settings()->value(key(QStringLiteral("General"), QStringLiteral("PreserveTimestamps")), false).toBool();
}

void Settings::setPreserveTimestamps(bool value)
{
    settings()->setValue(key(QStringLiteral("General"), QStringLiteral("PreserveTimestamps")), value);
}

bool Settings::deleteToTrash() const
{
    return settings()->value(key(QStringLiteral("System"), QStringLiteral("DeleteToTrash")), true).toBool();
}

void Settings::setDeleteToTrash(bool value)
{
    settings()->setValue(key(QStringLiteral("System"), QStringLiteral("DeleteToTrash")), value);
}

int Settings::binaryBytesPerRow() const
{
    return qBound(4, settings()->value(key(QStringLiteral("Binary"), QStringLiteral("BytesPerRow")), 16).toInt(), 64);
}

void Settings::setBinaryBytesPerRow(int value)
{
    settings()->setValue(key(QStringLiteral("Binary"), QStringLiteral("BytesPerRow")), qBound(4, value, 64));
}

int Settings::binaryOffsetRadix() const
{
    const int radix = settings()->value(key(QStringLiteral("Binary"), QStringLiteral("OffsetRadix")), 16).toInt();
    return radix == 10 ? 10 : 16;
}

void Settings::setBinaryOffsetRadix(int radix)
{
    settings()->setValue(key(QStringLiteral("Binary"), QStringLiteral("OffsetRadix")), radix == 10 ? 10 : 16);
}

bool Settings::binaryBigEndianWords() const
{
    return settings()->value(key(QStringLiteral("Binary"), QStringLiteral("BigEndianWords")), false).toBool();
}

void Settings::setBinaryBigEndianWords(bool value)
{
    settings()->setValue(key(QStringLiteral("Binary"), QStringLiteral("BigEndianWords")), value);
}

QString Settings::tableDelimiter() const
{
    return settings()->value(key(QStringLiteral("Table"), QStringLiteral("Delimiter"))).toString();
}

void Settings::setTableDelimiter(const QString& value)
{
    settings()->setValue(key(QStringLiteral("Table"), QStringLiteral("Delimiter")), value);
}

QString Settings::tableQuote() const
{
    return settings()->value(key(QStringLiteral("Table"), QStringLiteral("Quote"))).toString();
}

void Settings::setTableQuote(const QString& value)
{
    settings()->setValue(key(QStringLiteral("Table"), QStringLiteral("Quote")), value);
}

bool Settings::tableHasHeader() const
{
    return settings()->value(key(QStringLiteral("Table"), QStringLiteral("HasHeader")), true).toBool();
}

void Settings::setTableHasHeader(bool value)
{
    settings()->setValue(key(QStringLiteral("Table"), QStringLiteral("HasHeader")), value);
}

int Settings::tableKeyColumn() const
{
    return settings()->value(key(QStringLiteral("Table"), QStringLiteral("KeyColumn")), -1).toInt();
}

void Settings::setTableKeyColumn(int column)
{
    settings()->setValue(key(QStringLiteral("Table"), QStringLiteral("KeyColumn")), column);
}

bool Settings::imageOcrEnabled() const
{
    return settings()->value(key(QStringLiteral("Image"), QStringLiteral("OcrEnabled")), false).toBool();
}

void Settings::setImageOcrEnabled(bool value)
{
    settings()->setValue(key(QStringLiteral("Image"), QStringLiteral("OcrEnabled")), value);
}

bool Settings::backupFiles() const
{
    return settings()->value(key(QStringLiteral("General"), QStringLiteral("BackupFiles")), false).toBool();
}

QString Settings::pluginDirectory() const
{
    return settings()->value(key(QStringLiteral("General"), QStringLiteral("PluginDirectory")),
                            QCoreApplication::applicationDirPath() + QStringLiteral("/plugins")).toString();
}

bool Settings::pluginEnabled(const QString& name) const
{
    return settings()->value(QStringLiteral("Plugins/%1/enabled").arg(name), true).toBool();
}

void Settings::setPluginEnabled(const QString& name, bool enabled)
{
    settings()->setValue(QStringLiteral("Plugins/%1/enabled").arg(name), enabled);
}

} // namespace qwm
