// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "OptionsDialog.h"
#include "Theme.h"
#include "core/LanguageManager.h"
#include "core/PluginInterface.h"
#include "core/PluginManager.h"
#include "core/Settings.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFont>
#include <QFontComboBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QVBoxLayout>

namespace qwm {

namespace {

QCheckBox* makeCheck(const QString& text, QWidget* parent)
{
    return new QCheckBox(text, parent);
}

} // namespace

OptionsDialog::OptionsDialog(QWidget* parent)
    : QDialog(parent)
{
    buildUi();
    loadFromSettings();
}

void OptionsDialog::buildUi()
{
    setWindowTitle(tr("Options"));
    resize(700, 620);

    auto* layout = new QVBoxLayout(this);
    m_tabs = new QTabWidget(this);
    layout->addWidget(m_tabs, 1);

    // ------------------------------------------------------------------
    // 常规
    // ------------------------------------------------------------------
    auto* generalTab = new QWidget(m_tabs);
    auto* generalLayout = new QVBoxLayout(generalTab);

    auto* startupGroup = new QGroupBox(tr("Startup and Exit"), generalTab);
    auto* startupLayout = new QVBoxLayout(startupGroup);
    m_singleInstance = makeCheck(tr("Allow only one instance (forward new command lines to the running instance)"),
                                 startupGroup);
    m_confirmExit = makeCheck(tr("Confirm on exit"), startupGroup);
    m_firstDiffOnOpen = makeCheck(tr("Scroll to the first difference when a comparison opens"),
                                  startupGroup);
    m_autoReload = makeCheck(tr("Reload files automatically when they change on disk"),
                             startupGroup);
    m_preserveTimestamps = makeCheck(tr("Preserve file timestamps when saving"), startupGroup);
    m_deleteToTrash = makeCheck(tr("Move deleted files to the recycle bin"), startupGroup);
    startupLayout->addWidget(m_singleInstance);
    startupLayout->addWidget(m_confirmExit);
    startupLayout->addWidget(m_firstDiffOnOpen);
    startupLayout->addWidget(m_autoReload);
    startupLayout->addWidget(m_preserveTimestamps);
    startupLayout->addWidget(m_deleteToTrash);

    auto* escForm = new QFormLayout;
    m_escPolicy = new QComboBox(startupGroup);
    m_escPolicy->addItem(tr("Close the current tab"), 0);
    m_escPolicy->addItem(tr("Close the comparison window"), 1);
    m_escPolicy->addItem(tr("Disabled"), 2);
    escForm->addRow(tr("Esc key:"), m_escPolicy);
    startupLayout->addLayout(escForm);
    generalLayout->addWidget(startupGroup);

    auto* appearanceGroup = new QGroupBox(tr("Appearance"), generalTab);
    auto* appearanceLayout = new QFormLayout(appearanceGroup);
    m_theme = new QComboBox(appearanceGroup);
    m_theme->addItem(tr("Light"), QStringLiteral("light"));
    m_theme->addItem(tr("Dark"), QStringLiteral("dark"));
    m_theme->addItem(tr("Follow system"), QStringLiteral("system"));
    appearanceLayout->addRow(tr("Theme:"), m_theme);

    m_language = new QComboBox(appearanceGroup);
    for (const QString& code : LanguageManager::availableLanguages())
        m_language->addItem(LanguageManager::nativeName(code), code);
    appearanceLayout->addRow(tr("Language:"), m_language);
    auto* languageHint = new QLabel(
        tr("Language changes take effect after restarting DiffScope."), appearanceGroup);
    languageHint->setWordWrap(true);
    appearanceLayout->addRow(QString(), languageHint);
    generalLayout->addWidget(appearanceGroup);

    auto* systemGroup = new QGroupBox(tr("External Tools"), generalTab);
    auto* systemForm = new QFormLayout(systemGroup);
    m_externalEditor = new QLineEdit(systemGroup);
    m_externalEditor->setPlaceholderText(
        tr("e.g. notepad.exe \"$file\" or code -g \"$file\":$linenum"));
    systemForm->addRow(tr("External editor:"), m_externalEditor);

    m_replaceFilters = new QPlainTextEdit(systemGroup);
    m_replaceFilters->setPlaceholderText(tr("One regular expression per line; matches are removed before comparison."));
    m_replaceFilters->setMaximumHeight(80);
    systemForm->addRow(tr("Replace filters:"), m_replaceFilters);
    generalLayout->addWidget(systemGroup);
    generalLayout->addStretch(1);
    m_tabs->addTab(generalTab, tr("General"));

    // ------------------------------------------------------------------
    // 比较
    // ------------------------------------------------------------------
    auto* compareTab = new QWidget(m_tabs);
    auto* compareLayout = new QVBoxLayout(compareTab);

    auto* whitespaceGroup = new QGroupBox(tr("Text Comparison"), compareTab);
    auto* whitespaceLayout = new QFormLayout(whitespaceGroup);
    m_whitespace = new QComboBox(whitespaceGroup);
    m_whitespace->addItem(tr("Whitespace is significant"), int(DiffEngine::Whitespace::Compare));
    m_whitespace->addItem(tr("Ignore all whitespace"), int(DiffEngine::Whitespace::IgnoreAll));
    m_whitespace->addItem(tr("Ignore whitespace amount changes"),
                          int(DiffEngine::Whitespace::IgnoreChangeAmount));
    m_whitespace->addItem(tr("Ignore leading whitespace"), int(DiffEngine::Whitespace::IgnoreLeading));
    m_whitespace->addItem(tr("Ignore trailing whitespace"), int(DiffEngine::Whitespace::IgnoreTrailing));
    whitespaceLayout->addRow(tr("Whitespace:"), m_whitespace);

    m_ignoreCase = makeCheck(tr("Ignore case"), whitespaceGroup);
    m_ignoreBlankLines = makeCheck(tr("Ignore blank lines"), whitespaceGroup);
    m_ignoreEol = makeCheck(tr("Ignore EOL differences (CRLF/LF)"), whitespaceGroup);
    m_ignoreMissingEol = makeCheck(tr("Ignore missing EOL at end of file"), whitespaceGroup);
    m_ignoreNumbers = makeCheck(tr("Ignore numbers"), whitespaceGroup);
    m_ignoreComments = makeCheck(tr("Ignore comments"), whitespaceGroup);
    whitespaceLayout->addRow(m_ignoreCase);
    whitespaceLayout->addRow(m_ignoreBlankLines);
    whitespaceLayout->addRow(m_ignoreEol);
    whitespaceLayout->addRow(m_ignoreMissingEol);
    whitespaceLayout->addRow(m_ignoreNumbers);
    whitespaceLayout->addRow(m_ignoreComments);

    m_commentStyle = new QComboBox(whitespaceGroup);
    m_commentStyle->addItem(tr("C/C++/JavaScript"), int(DiffEngine::CommentStyle::Cpp));
    m_commentStyle->addItem(tr("HTML/XML"), int(DiffEngine::CommentStyle::Html));
    m_commentStyle->addItem(tr("Hash (#)"), int(DiffEngine::CommentStyle::Hash));
    m_commentStyle->addItem(tr("Semicolon (;)"), int(DiffEngine::CommentStyle::Semicolon));
    whitespaceLayout->addRow(tr("Comment style:"), m_commentStyle);

    m_wordLevel = makeCheck(tr("Highlight changed lines at word level"), whitespaceGroup);
    m_charLevel = makeCheck(tr("Highlight changed lines at character level"), whitespaceGroup);
    whitespaceLayout->addRow(m_wordLevel);
    whitespaceLayout->addRow(m_charLevel);
    compareLayout->addWidget(whitespaceGroup);

    auto* algorithmGroup = new QGroupBox(tr("Algorithm"), compareTab);
    auto* algorithmLayout = new QFormLayout(algorithmGroup);
    m_algorithm = new QComboBox(algorithmGroup);
    m_algorithm->addItem(tr("Myers (default)"), int(DiffEngine::Algorithm::Myers));
    m_algorithm->addItem(tr("Patience"), int(DiffEngine::Algorithm::Patience));
    m_algorithm->addItem(tr("Histogram"), int(DiffEngine::Algorithm::Histogram));
    m_algorithm->addItem(tr("None (line by line)"), int(DiffEngine::Algorithm::None));
    algorithmLayout->addRow(tr("Diff algorithm:"), m_algorithm);

    m_maxEditDistance = new QSpinBox(algorithmGroup);
    m_maxEditDistance->setRange(100, 100000);
    m_maxEditDistance->setSingleStep(100);
    m_maxEditDistance->setToolTip(tr("Beyond this edit distance a faster fallback algorithm is used to keep large files responsive."));
    algorithmLayout->addRow(tr("Maximum edit distance:"), m_maxEditDistance);

    m_detectMovedBlocks = makeCheck(tr("Detect moved blocks"), algorithmGroup);
    algorithmLayout->addRow(m_detectMovedBlocks);
    compareLayout->addWidget(algorithmGroup);
    compareLayout->addStretch(1);
    m_tabs->addTab(compareTab, tr("Compare"));

    // ------------------------------------------------------------------
    // 编辑器
    // ------------------------------------------------------------------
    auto* editorTab = new QWidget(m_tabs);
    auto* editorLayout = new QVBoxLayout(editorTab);

    auto* fontGroup = new QGroupBox(tr("Font and Display"), editorTab);
    auto* fontLayout = new QFormLayout(fontGroup);
    m_fontFamily = new QFontComboBox(fontGroup);
    m_fontSize = new QSpinBox(fontGroup);
    m_fontSize->setRange(6, 72);
    m_tabWidth = new QSpinBox(fontGroup);
    m_tabWidth->setRange(1, 16);
    fontLayout->addRow(tr("Font:"), m_fontFamily);
    fontLayout->addRow(tr("Font size:"), m_fontSize);
    fontLayout->addRow(tr("Tab width:"), m_tabWidth);

    m_wordWrap = makeCheck(tr("Word wrap"), fontGroup);
    m_lineNumbers = makeCheck(tr("Show line numbers"), fontGroup);
    m_syntaxHighlight = makeCheck(tr("Syntax highlighting"), fontGroup);
    m_showWhitespace = makeCheck(tr("Show whitespace characters"), fontGroup);
    m_autoIndent = makeCheck(tr("Auto indent"), fontGroup);
    m_currentLine = makeCheck(tr("Highlight current line"), fontGroup);
    m_tabUseSpaces = makeCheck(tr("Use spaces instead of tabs"), fontGroup);
    fontLayout->addRow(m_wordWrap);
    fontLayout->addRow(m_lineNumbers);
    fontLayout->addRow(m_syntaxHighlight);
    fontLayout->addRow(m_showWhitespace);
    fontLayout->addRow(m_autoIndent);
    fontLayout->addRow(m_currentLine);
    fontLayout->addRow(m_tabUseSpaces);
    editorLayout->addWidget(fontGroup);

    auto* encodingGroup = new QGroupBox(tr("Encoding"), editorTab);
    auto* encodingLayout = new QFormLayout(encodingGroup);
    m_fileEncoding = new QComboBox(encodingGroup);
    m_fileEncoding->addItem(tr("Auto detect"), int(TextEncoding::Auto));
    const TextEncoding encodings[] = {
        TextEncoding::Utf8,    TextEncoding::Utf8Bom, TextEncoding::Utf16LE,
        TextEncoding::Utf16BE, TextEncoding::Utf32LE, TextEncoding::Utf32BE,
        TextEncoding::Gb18030, TextEncoding::Latin1,  TextEncoding::System,
    };
    for (const TextEncoding encoding : encodings)
        m_fileEncoding->addItem(encodingName(encoding), int(encoding));
    encodingLayout->addRow(tr("File encoding:"), m_fileEncoding);
    auto* encodingHint = new QLabel(
        tr("Used when opening text files. Auto detect normally works; "
           "choose GB18030 for legacy Chinese files."),
        encodingGroup);
    encodingHint->setWordWrap(true);
    encodingLayout->addRow(QString(), encodingHint);
    editorLayout->addWidget(encodingGroup);
    editorLayout->addStretch(1);
    m_tabs->addTab(editorTab, tr("Editor"));

    // ------------------------------------------------------------------
    // 文件夹
    // ------------------------------------------------------------------
    auto* folderTab = new QWidget(m_tabs);
    auto* folderLayout = new QVBoxLayout(folderTab);

    auto* folderGroup = new QGroupBox(tr("Folder Comparison"), folderTab);
    auto* folderForm = new QFormLayout(folderGroup);
    m_folderRecursive = makeCheck(tr("Compare subdirectories recursively"), folderGroup);
    m_folderHidden = makeCheck(tr("Include hidden files"), folderGroup);
    m_folderIgnoreCase = makeCheck(tr("File names are case-insensitive"), folderGroup);
    m_stopAfterFirstDiff = makeCheck(tr("Stop after the first difference"), folderGroup);
    m_ignoreReparsePoints = makeCheck(tr("Ignore symbolic links and reparse points"), folderGroup);
    m_detectRenames = makeCheck(tr("Detect renamed files by content"), folderGroup);
    m_folderMethod = new QComboBox(folderGroup);
    m_folderMethod->addItem(tr("Fast (size + timestamp)"), 0);
    m_folderMethod->addItem(tr("Size Only"), 1);
    m_folderMethod->addItem(tr("By content (auto)"), 2);
    m_folderMethod->addItem(tr("By text content"), 3);
    m_folderMethod->addItem(tr("Time only"), 4);
    m_folderMethod->addItem(tr("Time and size"), 5);
    m_folderMethod->addItem(tr("Existence only"), 6);
    m_folderFilter = new QLineEdit(folderGroup);
    m_folderFilter->setPlaceholderText(
        tr("e.g. f:*.cpp;f:!*.obj;d:!.git (leave empty for all)"));

    m_timestampTolerance = new QSpinBox(folderGroup);
    m_timestampTolerance->setRange(0, 60);
    m_timestampTolerance->setSuffix(tr(" s"));
    m_bigFileThreshold = new QSpinBox(folderGroup);
    m_bigFileThreshold->setRange(0, 4096);
    m_bigFileThreshold->setSuffix(tr(" MB"));
    m_threadCount = new QSpinBox(folderGroup);
    m_threadCount->setRange(0, 64);
    m_threadCount->setSpecialValueText(tr("Automatic"));

    folderForm->addRow(m_folderRecursive);
    folderForm->addRow(m_folderHidden);
    folderForm->addRow(m_folderIgnoreCase);
    folderForm->addRow(tr("Comparison method:"), m_folderMethod);
    folderForm->addRow(tr("Filter:"), m_folderFilter);
    folderForm->addRow(m_stopAfterFirstDiff);
    folderForm->addRow(m_ignoreReparsePoints);
    folderForm->addRow(m_detectRenames);
    folderForm->addRow(tr("Timestamp tolerance:"), m_timestampTolerance);
    folderForm->addRow(tr("Text comparison limit:"), m_bigFileThreshold);
    folderForm->addRow(tr("Comparison threads:"), m_threadCount);
    folderLayout->addWidget(folderGroup);
    folderLayout->addStretch(1);
    m_tabs->addTab(folderTab, tr("Folders"));

    // ------------------------------------------------------------------
    // 备份
    // ------------------------------------------------------------------
    auto* backupTab = new QWidget(m_tabs);
    auto* backupLayout = new QVBoxLayout(backupTab);
    auto* backupGroup = new QGroupBox(tr("Backup Files"), backupTab);
    auto* backupForm = new QFormLayout(backupGroup);
    m_backupEnabled = makeCheck(tr("Enable backups"), backupGroup);
    m_backupForFiles = makeCheck(tr("Before saving files"), backupGroup);
    m_backupForFolders = makeCheck(tr("Before overwriting or deleting folder items"), backupGroup);
    m_backupUseGlobal = makeCheck(tr("Store backups in a global directory"), backupGroup);
    m_backupDirectory = new QLineEdit(backupGroup);
    m_backupUseTimestamp = makeCheck(tr("Append a timestamp instead of overwriting .bak"), backupGroup);
    m_backupTimestampFormat = new QLineEdit(backupGroup);
    m_backupTimestampFormat->setPlaceholderText(QStringLiteral("yyyyMMdd-HHmmss"));

    auto* directoryRow = new QHBoxLayout;
    directoryRow->addWidget(m_backupDirectory, 1);
    auto* browseButton = new QPushButton(tr("Browse..."), backupGroup);
    directoryRow->addWidget(browseButton);
    auto* directoryWidget = new QWidget(backupGroup);
    directoryWidget->setLayout(directoryRow);
    directoryRow->setContentsMargins(0, 0, 0, 0);
    connect(browseButton, &QPushButton::clicked, this, [this]() {
        const QString directory = QFileDialog::getExistingDirectory(
            this, tr("Backup Directory"), m_backupDirectory->text());
        if (!directory.isEmpty())
            m_backupDirectory->setText(directory);
    });

    backupForm->addRow(m_backupEnabled);
    backupForm->addRow(m_backupForFiles);
    backupForm->addRow(m_backupForFolders);
    backupForm->addRow(m_backupUseGlobal);
    backupForm->addRow(tr("Backup directory:"), directoryWidget);
    backupForm->addRow(m_backupUseTimestamp);
    backupForm->addRow(tr("Timestamp format:"), m_backupTimestampFormat);
    backupLayout->addWidget(backupGroup);
    backupLayout->addStretch(1);
    m_tabs->addTab(backupTab, tr("Backup"));

    // ------------------------------------------------------------------
    // 颜色
    // ------------------------------------------------------------------
    auto* colorTab = new QWidget(m_tabs);
    auto* colorLayout = new QVBoxLayout(colorTab);
    auto* colorGroup = new QGroupBox(tr("Colors"), colorTab);
    auto* colorGrid = new QGridLayout(colorGroup);
    int row = 0;
    for (const QPair<QString, QString>& entry : Theme::colorEntries()) {
        auto* label = new QLabel(tr(entry.second.toUtf8().constData()), colorGroup);
        auto* button = new QPushButton(colorGroup);
        button->setMinimumWidth(120);
        connect(button, &QPushButton::clicked, this, [this, key = entry.first]() {
            pickColor(key);
        });
        m_colorButtons.insert(entry.first, button);
        colorGrid->addWidget(label, row / 2, (row % 2) * 2);
        colorGrid->addWidget(button, row / 2, (row % 2) * 2 + 1);
        ++row;
    }
    colorLayout->addWidget(colorGroup);
    auto* resetColors = new QPushButton(tr("Reset colors to defaults"), colorTab);
    connect(resetColors, &QPushButton::clicked, this, [this]() {
        for (const QPair<QString, QString>& entry : Theme::colorEntries()) {
            m_pendingColors.insert(entry.first, Theme::defaultColor(entry.first));
            updateColorButton(entry.first);
        }
    });
    colorLayout->addWidget(resetColors, 0, Qt::AlignLeft);
    colorLayout->addStretch(1);
    m_tabs->addTab(colorTab, tr("Colors"));

    // ------------------------------------------------------------------
    // 表格与二进制
    // ------------------------------------------------------------------
    auto* binaryTab = new QWidget(m_tabs);
    auto* binaryLayout = new QVBoxLayout(binaryTab);

    auto* tableGroup = new QGroupBox(tr("Table Comparison"), binaryTab);
    auto* tableForm = new QFormLayout(tableGroup);
    m_tableDelimiter = new QLineEdit(tableGroup);
    m_tableDelimiter->setPlaceholderText(tr("Leave empty for automatic detection"));
    m_tableDelimiter->setMaximumWidth(80);
    m_tableQuote = new QLineEdit(tableGroup);
    m_tableQuote->setPlaceholderText(QStringLiteral("\""));
    m_tableQuote->setMaximumWidth(80);
    m_tableHasHeader = makeCheck(tr("First row contains column names"), tableGroup);
    m_tableKeyColumn = new QSpinBox(tableGroup);
    m_tableKeyColumn->setRange(-1, 999);
    m_tableKeyColumn->setSpecialValueText(tr("None"));
    tableForm->addRow(tr("Delimiter:"), m_tableDelimiter);
    tableForm->addRow(tr("Quote character:"), m_tableQuote);
    tableForm->addRow(m_tableHasHeader);
    tableForm->addRow(tr("Key column:"), m_tableKeyColumn);
    binaryLayout->addWidget(tableGroup);

    auto* binaryGroup = new QGroupBox(tr("Binary Comparison"), binaryTab);
    auto* binaryForm = new QFormLayout(binaryGroup);
    m_binaryBytesPerRow = new QSpinBox(binaryGroup);
    m_binaryBytesPerRow->setRange(4, 64);
    m_binaryOffsetRadix = new QComboBox(binaryGroup);
    m_binaryOffsetRadix->addItem(tr("Hexadecimal"), 16);
    m_binaryOffsetRadix->addItem(tr("Decimal"), 10);
    m_binaryBigEndian = makeCheck(tr("Interpret 16-bit words as big endian"), binaryGroup);
    binaryForm->addRow(tr("Bytes per row:"), m_binaryBytesPerRow);
    binaryForm->addRow(tr("Offset radix:"), m_binaryOffsetRadix);
    binaryForm->addRow(m_binaryBigEndian);
    binaryLayout->addWidget(binaryGroup);

    auto* ocrGroup = new QGroupBox(tr("Image Comparison"), binaryTab);
    auto* ocrLayout = new QVBoxLayout(ocrGroup);
    m_ocrEnabled = makeCheck(tr("Enable OCR text extraction (requires tesseract in PATH)"), ocrGroup);
    ocrLayout->addWidget(m_ocrEnabled);
    binaryLayout->addWidget(ocrGroup);
    binaryLayout->addStretch(1);
    m_tabs->addTab(binaryTab, tr("Tables & Binary"));

    // ------------------------------------------------------------------
    // 插件
    // ------------------------------------------------------------------
    auto* pluginTab = new QWidget(m_tabs);
    auto* pluginLayout = new QVBoxLayout(pluginTab);
    auto* pluginHint = new QLabel(
        tr("Plugins can transform line contents before comparison (the line count must stay the same)."), pluginTab);
    pluginHint->setWordWrap(true);
    pluginLayout->addWidget(pluginHint);
    m_plugins = new QListWidget(pluginTab);
    pluginLayout->addWidget(m_plugins, 1);
    m_tabs->addTab(pluginTab, tr("Plugins"));

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                         this);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &OptionsDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

void OptionsDialog::pickColor(const QString& key)
{
    const QColor current = m_pendingColors.value(key, Theme::color(key));
    const QColor chosen = QColorDialog::getColor(current, this, tr("Select color"));
    if (!chosen.isValid())
        return;
    m_pendingColors.insert(key, chosen);
    updateColorButton(key);
}

void OptionsDialog::updateColorButton(const QString& key)
{
    QPushButton* button = m_colorButtons.value(key, nullptr);
    if (!button)
        return;
    const QColor color = m_pendingColors.value(key, Theme::defaultColor(key));
    const QString foreground = color.lightness() < 128
        ? QStringLiteral("#ffffff") : QStringLiteral("#000000");
    button->setText(color.name(QColor::HexRgb));
    button->setStyleSheet(QStringLiteral("background-color: %1; color: %2;")
                              .arg(color.name(QColor::HexRgb), foreground));
}

void OptionsDialog::loadFromSettings()
{
    Settings& settings = Settings::instance();

    m_singleInstance->setChecked(settings.singleInstance());
    m_confirmExit->setChecked(settings.confirmExit());
    m_firstDiffOnOpen->setChecked(settings.firstDiffOnOpen());
    m_autoReload->setChecked(settings.autoReload());
    m_preserveTimestamps->setChecked(settings.preserveTimestamps());
    m_deleteToTrash->setChecked(settings.deleteToTrash());
    m_escPolicy->setCurrentIndex(qMax(0, m_escPolicy->findData(settings.escPolicy())));
    m_externalEditor->setText(settings.externalEditor());
    m_replaceFilters->setPlainText(settings.replaceFilters().join(QLatin1Char('\n')));

    const QString theme = settings.value(QStringLiteral("Appearance/Theme"),
                                         QStringLiteral("light")).toString();
    for (int i = 0; i < m_theme->count(); ++i) {
        if (m_theme->itemData(i).toString() == theme) {
            m_theme->setCurrentIndex(i);
            break;
        }
    }
    m_language->setCurrentIndex(qMax(0, m_language->findData(settings.language())));

    const DiffEngine::Options diff = settings.diffOptions();
    m_ignoreCase->setChecked(diff.ignoreCase);
    m_whitespace->setCurrentIndex(
        qMax(0, m_whitespace->findData(int(diff.whitespace))));
    m_ignoreBlankLines->setChecked(diff.ignoreBlankLines);
    m_ignoreEol->setChecked(diff.ignoreEol);
    m_ignoreMissingEol->setChecked(diff.ignoreMissingEol);
    m_ignoreNumbers->setChecked(diff.ignoreNumbers);
    m_ignoreComments->setChecked(diff.ignoreComments);
    m_commentStyle->setCurrentIndex(
        qMax(0, m_commentStyle->findData(int(diff.commentStyle))));
    m_wordLevel->setChecked(diff.wordLevel);
    m_charLevel->setChecked(diff.charLevel);
    m_algorithm->setCurrentIndex(qMax(0, m_algorithm->findData(int(diff.algorithm))));
    m_maxEditDistance->setValue(diff.maxEditDistance);
    m_detectMovedBlocks->setChecked(diff.detectMovedBlocks);

    const EditorOptions editor = settings.editorOptions();
    m_fontFamily->setCurrentFont(QFont(editor.fontFamily));
    m_fontSize->setValue(editor.fontSize);
    m_wordWrap->setChecked(editor.wordWrap);
    m_lineNumbers->setChecked(editor.showLineNumbers);
    m_syntaxHighlight->setChecked(editor.highlightSyntax);
    m_showWhitespace->setChecked(editor.showWhitespace);
    m_autoIndent->setChecked(editor.autoIndent);
    m_currentLine->setChecked(editor.highlightCurrentLine);
    m_tabWidth->setValue(editor.tabWidth);
    m_tabUseSpaces->setChecked(editor.tabUseSpaces);
    m_fileEncoding->setCurrentIndex(
        qMax(0, m_fileEncoding->findData(int(settings.fileEncoding()))));

    m_folderRecursive->setChecked(settings.folderRecursive());
    m_folderHidden->setChecked(settings.folderIncludeHidden());
    m_folderIgnoreCase->setChecked(settings.folderIgnoreCase());
    m_folderMethod->setCurrentIndex(
        qMax(0, m_folderMethod->findData(settings.folderCompareMethod())));
    m_folderFilter->setText(settings.folderFilter());

    const FolderExtraOptions extra = settings.folderExtraOptions();
    m_stopAfterFirstDiff->setChecked(extra.stopAfterFirstDiff);
    m_ignoreReparsePoints->setChecked(extra.ignoreReparsePoints);
    m_detectRenames->setChecked(extra.detectRenames);
    m_timestampTolerance->setValue(extra.timestampToleranceSec);
    m_bigFileThreshold->setValue(extra.bigFileThresholdMB);
    m_threadCount->setValue(extra.threadCount);

    const BackupOptions backup = settings.backupOptions();
    m_backupEnabled->setChecked(backup.enabled);
    m_backupForFiles->setChecked(backup.forFileCompare);
    m_backupForFolders->setChecked(backup.forFolderCompare);
    m_backupUseGlobal->setChecked(backup.useGlobalDirectory);
    m_backupDirectory->setText(backup.globalDirectory);
    m_backupUseTimestamp->setChecked(backup.useTimestamp);
    m_backupTimestampFormat->setText(backup.timestampFormat);

    m_binaryBytesPerRow->setValue(settings.binaryBytesPerRow());
    m_binaryOffsetRadix->setCurrentIndex(
        qMax(0, m_binaryOffsetRadix->findData(settings.binaryOffsetRadix())));
    m_binaryBigEndian->setChecked(settings.binaryBigEndianWords());
    m_tableDelimiter->setText(settings.tableDelimiter());
    m_tableQuote->setText(settings.tableQuote());
    m_tableHasHeader->setChecked(settings.tableHasHeader());
    m_tableKeyColumn->setValue(settings.tableKeyColumn());
    m_ocrEnabled->setChecked(settings.imageOcrEnabled());

    m_pendingColors.clear();
    for (const QPair<QString, QString>& entry : Theme::colorEntries()) {
        m_pendingColors.insert(entry.first, Theme::color(entry.first));
        updateColorButton(entry.first);
    }

    m_plugins->clear();
    const QList<IFilePlugin*> plugins = PluginManager::instance().plugins();
    for (IFilePlugin* plugin : plugins) {
        auto* item = new QListWidgetItem(
            QStringLiteral("%1 v%2 - %3")
                .arg(plugin->name(), plugin->version(), plugin->description()),
            m_plugins);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(plugin->isEnabled() ? Qt::Checked : Qt::Unchecked);
        item->setData(Qt::UserRole, plugin->name());
    }
}

void OptionsDialog::saveToSettings()
{
    Settings& settings = Settings::instance();

    settings.setValue(QStringLiteral("General/SingleInstance"),
                      m_singleInstance->isChecked());
    settings.setValue(QStringLiteral("General/ConfirmExit"),
                      m_confirmExit->isChecked());
    settings.setFirstDiffOnOpen(m_firstDiffOnOpen->isChecked());
    settings.setAutoReload(m_autoReload->isChecked());
    settings.setPreserveTimestamps(m_preserveTimestamps->isChecked());
    settings.setDeleteToTrash(m_deleteToTrash->isChecked());
    settings.setEscPolicy(m_escPolicy->currentData().toInt());
    settings.setExternalEditor(m_externalEditor->text());
    settings.setReplaceFilters(m_replaceFilters->toPlainText().split(
        QLatin1Char('\n'), Qt::SkipEmptyParts));

    settings.setValue(QStringLiteral("Appearance/Theme"),
                      m_theme->currentData().toString());
    settings.setLanguage(m_language->currentData().toString());

    DiffEngine::Options diff = settings.diffOptions();
    diff.ignoreCase = m_ignoreCase->isChecked();
    diff.whitespace = static_cast<DiffEngine::Whitespace>(
        m_whitespace->currentData().toInt());
    diff.ignoreBlankLines = m_ignoreBlankLines->isChecked();
    diff.ignoreEol = m_ignoreEol->isChecked();
    diff.ignoreMissingEol = m_ignoreMissingEol->isChecked();
    diff.ignoreNumbers = m_ignoreNumbers->isChecked();
    diff.ignoreComments = m_ignoreComments->isChecked();
    diff.commentStyle = static_cast<DiffEngine::CommentStyle>(
        m_commentStyle->currentData().toInt());
    diff.wordLevel = m_wordLevel->isChecked();
    diff.charLevel = m_charLevel->isChecked();
    diff.algorithm = static_cast<DiffEngine::Algorithm>(
        m_algorithm->currentData().toInt());
    diff.maxEditDistance = m_maxEditDistance->value();
    diff.detectMovedBlocks = m_detectMovedBlocks->isChecked();
    settings.setDiffOptions(diff);

    EditorOptions editor = settings.editorOptions();
    editor.fontFamily = m_fontFamily->currentFont().family();
    editor.fontSize = m_fontSize->value();
    editor.wordWrap = m_wordWrap->isChecked();
    editor.showLineNumbers = m_lineNumbers->isChecked();
    editor.highlightSyntax = m_syntaxHighlight->isChecked();
    editor.showWhitespace = m_showWhitespace->isChecked();
    editor.autoIndent = m_autoIndent->isChecked();
    editor.highlightCurrentLine = m_currentLine->isChecked();
    editor.tabWidth = m_tabWidth->value();
    editor.tabUseSpaces = m_tabUseSpaces->isChecked();
    settings.setEditorOptions(editor);
    settings.setFileEncoding(
        static_cast<TextEncoding>(m_fileEncoding->currentData().toInt()));

    settings.setFolderRecursive(m_folderRecursive->isChecked());
    settings.setValue(QStringLiteral("Folder/IncludeHidden"),
                      m_folderHidden->isChecked());
    settings.setFolderCompareMethod(m_folderMethod->currentData().toInt());
    settings.setFolderIgnoreCase(m_folderIgnoreCase->isChecked());
    settings.setFolderFilter(m_folderFilter->text());

    FolderExtraOptions extra = settings.folderExtraOptions();
    extra.stopAfterFirstDiff = m_stopAfterFirstDiff->isChecked();
    extra.ignoreReparsePoints = m_ignoreReparsePoints->isChecked();
    extra.detectRenames = m_detectRenames->isChecked();
    extra.timestampToleranceSec = m_timestampTolerance->value();
    extra.bigFileThresholdMB = m_bigFileThreshold->value();
    extra.threadCount = m_threadCount->value();
    settings.setFolderExtraOptions(extra);

    BackupOptions backup;
    backup.enabled = m_backupEnabled->isChecked();
    backup.forFileCompare = m_backupForFiles->isChecked();
    backup.forFolderCompare = m_backupForFolders->isChecked();
    backup.useGlobalDirectory = m_backupUseGlobal->isChecked();
    backup.globalDirectory = m_backupDirectory->text();
    backup.useTimestamp = m_backupUseTimestamp->isChecked();
    backup.timestampFormat = m_backupTimestampFormat->text().trimmed();
    settings.setBackupOptions(backup);

    settings.setBinaryBytesPerRow(m_binaryBytesPerRow->value());
    settings.setBinaryOffsetRadix(m_binaryOffsetRadix->currentData().toInt());
    settings.setBinaryBigEndianWords(m_binaryBigEndian->isChecked());
    settings.setTableDelimiter(m_tableDelimiter->text());
    settings.setTableQuote(m_tableQuote->text());
    settings.setTableHasHeader(m_tableHasHeader->isChecked());
    settings.setTableKeyColumn(m_tableKeyColumn->value());
    settings.setImageOcrEnabled(m_ocrEnabled->isChecked());

    for (auto it = m_pendingColors.constBegin(); it != m_pendingColors.constEnd(); ++it)
        settings.setColor(it.key(), it.value());

    for (int i = 0; i < m_plugins->count(); ++i) {
        QListWidgetItem* item = m_plugins->item(i);
        const QString name = item->data(Qt::UserRole).toString();
        const bool enabled = item->checkState() == Qt::Checked;
        if (IFilePlugin* plugin = PluginManager::instance().find(name))
            plugin->setEnabled(enabled);
        settings.setPluginEnabled(name, enabled);
    }

    settings.sync();
}

void OptionsDialog::accept()
{
    saveToSettings();
    QDialog::accept();
}

} // namespace qwm
