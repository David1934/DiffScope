// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QColor>
#include <QDialog>
#include <QHash>

class QCheckBox;
class QComboBox;
class QFontComboBox;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QTabWidget;

namespace qwm {

// 选项对话框：常规 / 比较 / 编辑器 / 文件夹 / 备份 / 颜色 / 表格与二进制 / 插件 / 外观。
// 点击“确定”后写入 Settings，由主窗口负责应用主题等即时生效项。
class OptionsDialog : public QDialog
{
    Q_OBJECT

public:
    explicit OptionsDialog(QWidget* parent = nullptr);

private slots:
    void accept() override;

private:
    void buildUi();
    void loadFromSettings();
    void saveToSettings();
    void pickColor(const QString& key);
    void updateColorButton(const QString& key);

    QTabWidget* m_tabs = nullptr;

    QCheckBox* m_singleInstance = nullptr;
    QCheckBox* m_confirmExit = nullptr;
    QCheckBox* m_firstDiffOnOpen = nullptr;
    QCheckBox* m_autoReload = nullptr;
    QCheckBox* m_preserveTimestamps = nullptr;
    QCheckBox* m_deleteToTrash = nullptr;
    QComboBox* m_escPolicy = nullptr;
    QComboBox* m_theme = nullptr;
    QComboBox* m_language = nullptr;
    QLineEdit* m_externalEditor = nullptr;
    QPlainTextEdit* m_replaceFilters = nullptr;

    QCheckBox* m_ignoreCase = nullptr;
    QComboBox* m_whitespace = nullptr;
    QCheckBox* m_ignoreBlankLines = nullptr;
    QCheckBox* m_ignoreEol = nullptr;
    QCheckBox* m_ignoreNumbers = nullptr;
    QCheckBox* m_ignoreComments = nullptr;
    QCheckBox* m_ignoreMissingEol = nullptr;
    QCheckBox* m_detectMovedBlocks = nullptr;
    QCheckBox* m_wordLevel = nullptr;
    QCheckBox* m_charLevel = nullptr;
    QComboBox* m_commentStyle = nullptr;
    QComboBox* m_algorithm = nullptr;
    QSpinBox* m_maxEditDistance = nullptr;

    QFontComboBox* m_fontFamily = nullptr;
    QSpinBox* m_fontSize = nullptr;
    QCheckBox* m_wordWrap = nullptr;
    QCheckBox* m_lineNumbers = nullptr;
    QCheckBox* m_syntaxHighlight = nullptr;
    QCheckBox* m_showWhitespace = nullptr;
    QCheckBox* m_autoIndent = nullptr;
    QCheckBox* m_currentLine = nullptr;
    QSpinBox* m_tabWidth = nullptr;
    QComboBox* m_fileEncoding = nullptr;
    QCheckBox* m_tabUseSpaces = nullptr;

    QCheckBox* m_folderRecursive = nullptr;
    QCheckBox* m_folderHidden = nullptr;
    QCheckBox* m_folderIgnoreCase = nullptr;
    QCheckBox* m_stopAfterFirstDiff = nullptr;
    QCheckBox* m_ignoreReparsePoints = nullptr;
    QCheckBox* m_detectRenames = nullptr;
    QComboBox* m_folderMethod = nullptr;
    QLineEdit* m_folderFilter = nullptr;
    QSpinBox* m_timestampTolerance = nullptr;
    QSpinBox* m_bigFileThreshold = nullptr;
    QSpinBox* m_threadCount = nullptr;

    QCheckBox* m_backupEnabled = nullptr;
    QCheckBox* m_backupForFiles = nullptr;
    QCheckBox* m_backupForFolders = nullptr;
    QCheckBox* m_backupUseGlobal = nullptr;
    QLineEdit* m_backupDirectory = nullptr;
    QCheckBox* m_backupUseTimestamp = nullptr;
    QLineEdit* m_backupTimestampFormat = nullptr;

    QCheckBox* m_binaryBigEndian = nullptr;
    QComboBox* m_binaryOffsetRadix = nullptr;
    QSpinBox* m_binaryBytesPerRow = nullptr;
    QLineEdit* m_tableDelimiter = nullptr;
    QLineEdit* m_tableQuote = nullptr;
    QCheckBox* m_tableHasHeader = nullptr;
    QSpinBox* m_tableKeyColumn = nullptr;
    QCheckBox* m_ocrEnabled = nullptr;

    QHash<QString, QPushButton*> m_colorButtons;
    QHash<QString, QColor> m_pendingColors;

    QListWidget* m_plugins = nullptr;
};

} // namespace qwm
