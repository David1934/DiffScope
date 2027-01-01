// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "MainWindow.h"

#include "BinaryCompareView.h"
#include "FileCompareDialog.h"
#include "FileCompareView.h"
#include "FolderCompareDialog.h"
#include "FolderCompareView.h"
#include "ImageCompareView.h"
#include "MergeDialog.h"
#include "OptionsDialog.h"
#include "TableCompareView.h"
#include "UiIcons.h"
#include "core/PatchEngine.h"
#include "core/Settings.h"
#include "core/ShellIntegration.h"
#include "core/TextDocument.h"

#include <QAction>
#include <QActionGroup>
#include <QAbstractButton>
#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QEvent>
#include <QEventLoop>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QFrame>
#include <QHBoxLayout>
#include <QImageReader>
#include <QInputDialog>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QMdiArea>
#include <QPointer>
#include <QMdiSubWindow>
#include <QMessageBox>
#include <QMimeData>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPlainTextEdit>
#include <QPrintDialog>
#include <QPrinter>
#include <QPushButton>
#include <QSaveFile>
#include <QSplitter>
#include <QStatusBar>
#include <QSysInfo>
#include <QTabBar>
#include <QTextDocument>
#include <QTimer>
#include <QToolBar>
#include <QUrl>
#include <QVBoxLayout>
#include "core/ReportWriter.h"

namespace qwm {

namespace {

bool isImageFile(const QString& path)
{
    if (!QFileInfo::exists(path))
        return false;
    const QByteArray format = QImageReader::imageFormat(path);
    return !format.isEmpty();
}

bool isTableFile(const QString& path)
{
    const QString suffix = QFileInfo(path).suffix().toLower();
    return suffix == QLatin1String("csv") || suffix == QLatin1String("tsv");
}

QString imageFileFilter()
{
    QStringList patterns;
    const QList<QByteArray> formats = QImageReader::supportedImageFormats();
    for (const QByteArray& format : formats)
        patterns.append(QStringLiteral("*.%1").arg(QString::fromLatin1(format)));
    patterns.removeDuplicates();
    if (patterns.isEmpty())
        return QObject::tr("Image files (*.png *.jpg *.jpeg *.bmp *.gif);;All files (*)");
    return QObject::tr("Image files (%1);;All files (*)").arg(patterns.join(QLatin1Char(' ')));
}

// 判断拖入的路径是否全部为已存在的文件夹。
bool allDirectories(const QStringList& paths)
{
    if (paths.isEmpty())
        return false;
    for (const QString& path : paths) {
        if (!QFileInfo(path).isDir())
            return false;
    }
    return true;
}

// 从拖放数据中提取本地文件路径（忽略非本地 URL）。
QStringList localFilePaths(const QMimeData* mimeData)
{
    QStringList paths;
    if (!mimeData)
        return paths;
    const QList<QUrl> urls = mimeData->urls();
    for (const QUrl& url : urls) {
        if (url.isLocalFile())
            paths.append(url.toLocalFile());
    }
    return paths;
}

} // namespace

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent)
{
    createUi();
    // 应用级事件过滤器：统一处理拖入主窗口/对话框的文件（见 eventFilter）。
    qApp->installEventFilter(this);
    createMenus();
    createStatusBar();
    readSettings();
    rebuildRecentMenu();
}

MainWindow::~MainWindow() = default;

void MainWindow::createUi()
{
    setWindowTitle(QStringLiteral("DiffScope"));
    setAcceptDrops(true);

    m_mdi = new QMdiArea(this);
    m_mdi->setViewMode(QMdiArea::TabbedView);
    m_mdi->setTabsClosable(true);
    m_mdi->setTabsMovable(true);
    m_mdi->setDocumentMode(true);
    if (QTabBar* tabs = m_mdi->findChild<QTabBar*>()) {
        tabs->setElideMode(Qt::ElideLeft);
        // 当前标签用粗体显示，便于在多个比较窗口之间快速识别当前窗口。
        tabs->setStyleSheet(QStringLiteral(
            "QTabBar::tab:selected { font-weight: bold; }"
            "QTabBar::tab:!selected { font-weight: normal; }"));
    }
    setCentralWidget(m_mdi);

    connect(m_mdi, &QMdiArea::subWindowActivated, this,
            [this](QMdiSubWindow*) { updateWindowTitle(); });
}

void MainWindow::createMenus()
{
    QMenu* fileMenu = menuBar()->addMenu(tr("&File"));

    QAction* action = fileMenu->addAction(tr("Compare Files..."));
    action->setShortcut(QKeySequence::Open);
    connect(action, &QAction::triggered, this, &MainWindow::pickAndCompareFiles);

    action = fileMenu->addAction(tr("Compare Text..."));
    action->setShortcut(QKeySequence(tr("Ctrl+Shift+T")));
    connect(action, &QAction::triggered, this, &MainWindow::openTextCompare);

    action = fileMenu->addAction(tr("Compare Folders..."));
    connect(action, &QAction::triggered, this, &MainWindow::pickAndCompareFolders);

    action = fileMenu->addAction(tr("Compare Images..."));
    connect(action, &QAction::triggered, this, &MainWindow::pickAndCompareImages);

    action = fileMenu->addAction(tr("Binary Comparison..."));
    connect(action, &QAction::triggered, this, &MainWindow::pickAndCompareBinary);

    action = fileMenu->addAction(tr("Table Comparison (CSV/TSV)..."));
    connect(action, &QAction::triggered, this, &MainWindow::pickAndCompareTables);

    action = fileMenu->addAction(tr("Compare Webpages..."));
    connect(action, &QAction::triggered, this, &MainWindow::compareWebpages);

    action = fileMenu->addAction(tr("Three-way Merge..."));
    connect(action, &QAction::triggered, this, &MainWindow::pickAndThreeWayMerge);

    action = fileMenu->addAction(tr("Three-way Folder Comparison..."));
    connect(action, &QAction::triggered, this, &MainWindow::pickAndThreeWayFolders);

    fileMenu->addSeparator();

    action = fileMenu->addAction(tr("Open Project..."));
    action->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+O")));
    connect(action, &QAction::triggered, this, &MainWindow::openProject);

    action = fileMenu->addAction(tr("Save Project..."));
    action->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+P")));
    connect(action, &QAction::triggered, this, &MainWindow::saveProject);

    m_recentMenu = fileMenu->addMenu(tr("Recent Comparisons"));

    fileMenu->addSeparator();

    action = fileMenu->addAction(tr("Generate Patch..."));
    connect(action, &QAction::triggered, this, &MainWindow::generatePatch);

    action = fileMenu->addAction(tr("Apply Patch..."));
    connect(action, &QAction::triggered, this, &MainWindow::applyPatch);

    fileMenu->addSeparator();

    action = fileMenu->addAction(tr("Save"));
    action->setShortcut(QKeySequence::Save);
    connect(action, &QAction::triggered, this, &MainWindow::saveActive);

    action = fileMenu->addAction(tr("Save Comparison Result As..."));
    action->setShortcut(QKeySequence::SaveAs);
    connect(action, &QAction::triggered, this, &MainWindow::saveActiveAs);

    action = fileMenu->addAction(tr("Export Folder Report..."));
    connect(action, &QAction::triggered, this, &MainWindow::exportReport);

    action = fileMenu->addAction(tr("Print..."));
    action->setShortcut(QKeySequence::Print);
    connect(action, &QAction::triggered, this, &MainWindow::printActive);

    fileMenu->addSeparator();

    action = fileMenu->addAction(tr("Quit"));
    action->setShortcut(QKeySequence::Quit);
    connect(action, &QAction::triggered, this, &QWidget::close);

    QMenu* editMenu = menuBar()->addMenu(tr("&Edit"));
    action = editMenu->addAction(tr("Find..."));
    action->setShortcut(QKeySequence::Find);
    connect(action, &QAction::triggered, this, &MainWindow::findInActive);

    action = editMenu->addAction(tr("Find Next"));
    action->setShortcut(QKeySequence(QStringLiteral("F3")));
    connect(action, &QAction::triggered, this, &MainWindow::findNextInActive);

    editMenu->addSeparator();

    action = editMenu->addAction(tr("Next Difference"));
    action->setShortcut(QKeySequence(QStringLiteral("F7")));
    connect(action, &QAction::triggered, this, &MainWindow::navigateNext);

    action = editMenu->addAction(tr("Previous Difference"));
    action->setShortcut(QKeySequence(QStringLiteral("Shift+F7")));
    connect(action, &QAction::triggered, this, &MainWindow::navigatePrevious);

    editMenu->addSeparator();

    action = editMenu->addAction(tr("Copy Left to Right"));
    action->setShortcut(QKeySequence(QStringLiteral("Alt+Right")));
    connect(action, &QAction::triggered, this, &MainWindow::copyLeftToRight);

    action = editMenu->addAction(tr("Copy Right to Left"));
    action->setShortcut(QKeySequence(QStringLiteral("Alt+Left")));
    connect(action, &QAction::triggered, this, &MainWindow::copyRightToLeft);

    // 与 WinMerge 一致的“复制并前进”：复制当前差异块后自动跳到下一个差异。
    action = editMenu->addAction(tr("Copy Left to Right and Advance"));
    action->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+Right")));
    connect(action, &QAction::triggered, this, &MainWindow::copyLeftToRightAndAdvance);

    action = editMenu->addAction(tr("Copy Right to Left and Advance"));
    action->setShortcut(QKeySequence(QStringLiteral("Ctrl+Alt+Left")));
    connect(action, &QAction::triggered, this, &MainWindow::copyRightToLeftAndAdvance);

    editMenu->addSeparator();

    action = editMenu->addAction(tr("Toggle Bookmark"));
    action->setShortcut(QKeySequence(QStringLiteral("F2")));
    connect(action, &QAction::triggered, this, &MainWindow::toggleBookmark);

    action = editMenu->addAction(tr("Next Bookmark"));
    action->setShortcut(QKeySequence(QStringLiteral("Ctrl+F2")));
    connect(action, &QAction::triggered, this, &MainWindow::nextBookmark);

    action = editMenu->addAction(tr("Previous Bookmark"));
    action->setShortcut(QKeySequence(QStringLiteral("Shift+F2")));
    connect(action, &QAction::triggered, this, &MainWindow::previousBookmark);

    action = editMenu->addAction(tr("Open in External Editor"));
    action->setShortcut(QKeySequence(QStringLiteral("Ctrl+E")));
    connect(action, &QAction::triggered, this, &MainWindow::openInExternalEditor);

    QMenu* viewMenu = menuBar()->addMenu(tr("&View"));
    QAction* showSameAction = viewMenu->addAction(tr("Show Same Files"));
    showSameAction->setCheckable(true);
    showSameAction->setChecked(Settings::instance().folderShowSameFiles());
    connect(showSameAction, &QAction::toggled, this, [this](bool show) {
        Settings::instance().setFolderShowSameFiles(show);
        for (QMdiSubWindow* sub : m_mdi->subWindowList()) {
            if (auto* folder = qobject_cast<FolderCompareView*>(sub->widget()))
                folder->setShowSameFiles(show);
        }
    });
    viewMenu->addSeparator();

    action = viewMenu->addAction(tr("Options..."));
    action->setShortcut(QKeySequence(QStringLiteral("Ctrl+,")));
    connect(action, &QAction::triggered, this, &MainWindow::showOptions);

    QMenu* themeMenu = viewMenu->addMenu(tr("Theme"));
    auto* themeGroup = new QActionGroup(this);
    themeGroup->setExclusive(true);
    struct ThemeEntry {
        QString label;
        ThemeMode mode;
    };
    const ThemeEntry themes[] = {
        {tr("Light"), ThemeMode::Light},
        {tr("Dark"), ThemeMode::Dark},
        {tr("Follow system"), ThemeMode::System},
    };
    const QString currentTheme =
        Settings::instance().value(QStringLiteral("Appearance/Theme"),
                                   QStringLiteral("light")).toString();
    for (const ThemeEntry& entry : themes) {
        QAction* themeAction = themeMenu->addAction(entry.label);
        themeAction->setCheckable(true);
        themeGroup->addAction(themeAction);
        themeAction->setChecked(Theme::modeName(entry.mode) == currentTheme);
        const ThemeMode mode = entry.mode;
        connect(themeAction, &QAction::triggered, this, [this, mode] {
            setThemeMode(mode);
        });
    }

    QMenu* shellMenu = viewMenu->addMenu(tr("Shell Integration"));
    action = shellMenu->addAction(tr("Install context menu entry"));
    connect(action, &QAction::triggered, this, &MainWindow::installShellIntegration);
    action = shellMenu->addAction(tr("Remove context menu entry"));
    connect(action, &QAction::triggered, this, &MainWindow::removeShellIntegration);

    QMenu* windowMenu = menuBar()->addMenu(tr("&Window"));
    action = windowMenu->addAction(tr("Cascade"));
    connect(action, &QAction::triggered, m_mdi, &QMdiArea::cascadeSubWindows);
    action = windowMenu->addAction(tr("Tile"));
    connect(action, &QAction::triggered, m_mdi, &QMdiArea::tileSubWindows);
    windowMenu->addSeparator();
    action = windowMenu->addAction(tr("Close Current Tab"));
    action->setShortcut(QKeySequence::Close);
    connect(action, &QAction::triggered, this, [this] {
        if (QMdiSubWindow* sub = m_mdi->activeSubWindow())
            sub->close();
    });
    action = windowMenu->addAction(tr("Close All Tabs"));
    connect(action, &QAction::triggered, this, &MainWindow::closeAllWindows);

    QMenu* helpMenu = menuBar()->addMenu(tr("&Help"));
    action = helpMenu->addAction(tr("About DiffScope"));
    connect(action, &QAction::triggered, this, &MainWindow::showAbout);

    auto* toolbar = addToolBar(tr("Main Toolbar"));
    toolbar->setObjectName(QStringLiteral("MainToolBar"));
    toolbar->setIconSize(QSize(24, 24));
    toolbar->setToolButtonStyle(Qt::ToolButtonIconOnly);

    const auto addIconAction = [toolbar](const QIcon& icon, const QString& text) {
        QAction* iconAction = toolbar->addAction(icon, text);
        iconAction->setToolTip(text);
        iconAction->setStatusTip(text);
        return iconAction;
    };

    QAction* filesAction = addIconAction(UiIcons::icon(UiIcons::OpenFile),
                                         tr("Compare Files"));
    connect(filesAction, &QAction::triggered, this, &MainWindow::pickAndCompareFiles);
    QAction* textAction = addIconAction(UiIcons::icon(UiIcons::NewFile),
                                        tr("Compare Text"));
    connect(textAction, &QAction::triggered, this, &MainWindow::openTextCompare);
    QAction* foldersAction = addIconAction(UiIcons::folderIcon(), tr("Compare Folders"));
    connect(foldersAction, &QAction::triggered, this, &MainWindow::pickAndCompareFolders);
    toolbar->addSeparator();
    QAction* saveAction = addIconAction(UiIcons::icon(UiIcons::Save), tr("Save"));
    connect(saveAction, &QAction::triggered, this, &MainWindow::saveActive);
    QAction* firstAction = addIconAction(UiIcons::icon(UiIcons::FirstDiff),
                                         tr("First Difference"));
    connect(firstAction, &QAction::triggered, this, [this] {
        if (auto* view = activeFileView())
            view->goToFirstDiff();
    });
    QAction* previousAction = addIconAction(UiIcons::icon(UiIcons::PreviousDiff),
                                            tr("Previous Difference"));
    connect(previousAction, &QAction::triggered, this, &MainWindow::navigatePrevious);
    QAction* nextAction = addIconAction(UiIcons::icon(UiIcons::NextDiff),
                                        tr("Next Difference"));
    connect(nextAction, &QAction::triggered, this, &MainWindow::navigateNext);
    QAction* lastAction = addIconAction(UiIcons::icon(UiIcons::LastDiff),
                                        tr("Last Difference"));
    connect(lastAction, &QAction::triggered, this, [this] {
        if (auto* view = activeFileView())
            view->goToLastDiff();
    });
    toolbar->addSeparator();
    QAction* copyRightAction = addIconAction(UiIcons::icon(UiIcons::LeftToRight),
                                             tr("Copy Left to Right"));
    connect(copyRightAction, &QAction::triggered, this, &MainWindow::copyLeftToRight);
    QAction* copyLeftAction = addIconAction(UiIcons::icon(UiIcons::RightToLeft),
                                            tr("Copy Right to Left"));
    connect(copyLeftAction, &QAction::triggered, this, &MainWindow::copyRightToLeft);
    QAction* copyRightNextAction = addIconAction(
        UiIcons::icon(UiIcons::LeftToRightNext), tr("Copy Left to Right and Advance"));
    connect(copyRightNextAction, &QAction::triggered, this,
            &MainWindow::copyLeftToRightAndAdvance);
    QAction* copyLeftNextAction = addIconAction(
        UiIcons::icon(UiIcons::RightToLeftNext), tr("Copy Right to Left and Advance"));
    connect(copyLeftNextAction, &QAction::triggered, this,
            &MainWindow::copyRightToLeftAndAdvance);
    toolbar->addSeparator();
    QAction* refreshAction = addIconAction(UiIcons::icon(UiIcons::Refresh), tr("Refresh"));
    connect(refreshAction, &QAction::triggered, this, &MainWindow::refreshActive);
    QAction* optionsAction = addIconAction(UiIcons::icon(UiIcons::Options), tr("Options"));
    connect(optionsAction, &QAction::triggered, this, &MainWindow::showOptions);
}

void MainWindow::createStatusBar()
{
    m_leftLabel = new QLabel(tr("Left: not open"), this);
    m_rightLabel = new QLabel(tr("Right: not open"), this);
    m_leftLabel->setMinimumWidth(220);
    m_rightLabel->setMinimumWidth(220);
    statusBar()->addPermanentWidget(m_leftLabel, 1);
    statusBar()->addPermanentWidget(m_rightLabel, 1);
    statusBar()->showMessage(tr("Ready"));
}

QString MainWindow::pickFile(const QString& title, const QString& filter)
{
    const QString start = Settings::instance().lastDirectory();
    const QString path = QFileDialog::getOpenFileName(
        this, title, start, filter.isEmpty() ? tr("All files (*)") : filter);
    if (!path.isEmpty())
        Settings::instance().setLastDirectory(QFileInfo(path).absolutePath());
    return path;
}

QString MainWindow::pickDirectory(const QString& title)
{
    const QString start = Settings::instance().lastDirectory();
    const QString path = QFileDialog::getExistingDirectory(this, title, start);
    if (!path.isEmpty())
        Settings::instance().setLastDirectory(path);
    return path;
}

void MainWindow::pickAndCompareFiles()
{
    showFileCompareDialog();
}

void MainWindow::showFileCompareDialog(const QStringList& droppedPaths)
{
    if (!m_fileDialog) {
        auto* dialog = new FileCompareDialog(this);
        // 非模态显示：对话框打开时仍可向主窗口拖入文件填充路径。
        connect(dialog, &QDialog::finished, this, [this](int result) {
            FileCompareDialog* finishedDialog = m_fileDialog.data();
            m_fileDialog.clear();
            if (!finishedDialog)
                return;
            const QString left = finishedDialog->leftFile();
            const QString right = finishedDialog->rightFile();
            finishedDialog->deleteLater();
            if (result == QDialog::Accepted)
                openFileCompare(left, right);
        });
        m_fileDialog = dialog;
    }
    if (!droppedPaths.isEmpty())
        m_fileDialog->setFilePaths(droppedPaths);
    m_fileDialog->show();
    m_fileDialog->raise();
    m_fileDialog->activateWindow();
}

void MainWindow::showFolderCompareDialog(const QStringList& droppedPaths)
{
    if (!m_folderDialog) {
        auto* dialog = new FolderCompareDialog(this);
        // 非模态显示：对话框打开时仍可向主窗口拖入文件夹填充路径。
        connect(dialog, &QDialog::finished, this, [this](int result) {
            FolderCompareDialog* finishedDialog = m_folderDialog.data();
            m_folderDialog.clear();
            if (!finishedDialog)
                return;
            const QString left = finishedDialog->leftFolder();
            const QString right = finishedDialog->rightFolder();
            finishedDialog->deleteLater();
            if (result == QDialog::Accepted)
                openFolderCompare(left, right);
        });
        m_folderDialog = dialog;
    }
    if (!droppedPaths.isEmpty())
        m_folderDialog->setFolderPaths(droppedPaths);
    m_folderDialog->show();
    m_folderDialog->raise();
    m_folderDialog->activateWindow();
}

void MainWindow::handleDroppedPaths(const QStringList& paths, int dropSide)
{
    if (paths.isEmpty())
        return;

    // 文件夹拖放：与文件拖放分开处理。
    if (allDirectories(paths)) {
        // 1) Compare Folders 对话框正在显示：只把路径填入对话框，不直接比较。
        if (m_folderDialog && m_folderDialog->isVisible()) {
            m_folderDialog->setFolderPaths(paths.mid(0, 2), dropSide);
            m_folderDialog->raise();
            m_folderDialog->activateWindow();
            return;
        }
        // 2) 拖入两个文件夹：直接比较并记入最近比较历史（openFolderCompare 内 rememberPair）。
        if (paths.size() >= 2) {
            openFolderCompare(paths.at(0), paths.at(1));
            return;
        }
        // 3) 拖入单个文件夹：打开 Compare Folders 对话框并填入路径。
        showFolderCompareDialog(paths.mid(0, 1));
        return;
    }

    // 1) Compare Files 对话框正在显示：只把路径填入对话框，不直接比较。
    if (m_fileDialog && m_fileDialog->isVisible()) {
        m_fileDialog->setFilePaths(paths.mid(0, 2), dropSide);
        m_fileDialog->raise();
        m_fileDialog->activateWindow();
        return;
    }

    // 2) 拖入两个文件：直接比较并记入最近比较历史（openFileCompare 内 rememberPair）。
    if (paths.size() >= 2) {
        dispatchPaths(paths.at(0), paths.at(1));
        return;
    }

    // 3) 拖入单个文件：打开 Compare Files 对话框并填入路径。
    showFileCompareDialog(paths.mid(0, 1));
}

bool MainWindow::isOwnWidget(QWidget* widget) const
{
    if (!widget)
        return false;
    if (widget == this || isAncestorOf(widget))
        return true;
    if (m_fileDialog
        && (widget == m_fileDialog.data() || m_fileDialog->isAncestorOf(widget))) {
        return true;
    }
    if (m_folderDialog
        && (widget == m_folderDialog.data() || m_folderDialog->isAncestorOf(widget))) {
        return true;
    }
    return false;
}

void MainWindow::pickAndCompareFolders()
{
    showFolderCompareDialog();
}

void MainWindow::pickAndCompareImages()
{
    const QString filter = imageFileFilter();
    const QString left = pickFile(tr("Select Left Image"), filter);
    if (left.isEmpty())
        return;
    const QString right = pickFile(tr("Select Right Image"), filter);
    if (right.isEmpty())
        return;
    openImageCompare(left, right);
}

void MainWindow::pickAndCompareBinary()
{
    const QString left = pickFile(tr("Select Left File"));
    if (left.isEmpty())
        return;
    const QString right = pickFile(tr("Select Right File"));
    if (right.isEmpty())
        return;
    openBinaryCompare(left, right);
}

void MainWindow::pickAndCompareTables()
{
    const QString filter = tr("CSV/TSV files (*.csv *.tsv *.txt);;All files (*)");
    const QString left = pickFile(tr("Select Left Table File"), filter);
    if (left.isEmpty())
        return;
    const QString right = pickFile(tr("Select Right Table File"), filter);
    if (right.isEmpty())
        return;
    openTableCompare(left, right);
}

void MainWindow::pickAndThreeWayMerge()
{
    const QString base = pickFile(tr("Select BASE File"));
    if (base.isEmpty())
        return;
    const QString left = pickFile(tr("Select Left File"));
    if (left.isEmpty())
        return;
    const QString right = pickFile(tr("Select Right File"));
    if (right.isEmpty())
        return;

    MergeDialog dialog(this);
    QString error;
    if (!dialog.openFiles(base, left, right, &error)) {
        showStatus(error);
        QMessageBox::warning(this, tr("Three-way Merge"), error);
        return;
    }
    dialog.exec();
}

void MainWindow::pickAndThreeWayFolders()
{
    const QString left = pickDirectory(tr("Select Left Folder"));
    if (left.isEmpty())
        return;
    const QString middle = pickDirectory(tr("Select Middle (Base) Folder"));
    if (middle.isEmpty())
        return;
    const QString right = pickDirectory(tr("Select Right Folder"));
    if (right.isEmpty())
        return;
    openFolderCompare3(left, middle, right);
}

// 打开一对空白可编辑区域，供用户粘贴文本后做临时比较。
void MainWindow::openTextCompare()
{
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Compare Text"));
    dialog.resize(900, 600);

    auto* layout = new QVBoxLayout(&dialog);
    auto* splitter = new QSplitter(Qt::Horizontal, &dialog);
    auto* leftEdit = new QPlainTextEdit(splitter);
    auto* rightEdit = new QPlainTextEdit(splitter);
    leftEdit->setPlaceholderText(tr("Paste or type the text to compare here."));
    rightEdit->setPlaceholderText(tr("Paste or type the text to compare here."));
    splitter->addWidget(leftEdit);
    splitter->addWidget(rightEdit);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 1);
    layout->addWidget(splitter, 1);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, &dialog);
    QPushButton* compareButton = buttons->addButton(tr("&Compare"),
                                                    QDialogButtonBox::AcceptRole);
    compareButton->setDefault(true);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);

    if (dialog.exec() != QDialog::Accepted)
        return;

    auto* view = new FileCompareView;
    view->setTexts(leftEdit->toPlainText(), rightEdit->toPlainText(),
                   tr("Left text"), tr("Right text"));
    connectView(view);
    addView(view, tr("Text Compare"));
    updatePathLabels(tr("(Text)"), tr("(Text)"));
    view->showComparisonResult();
}

bool MainWindow::openFileCompare(const QString& leftPath, const QString& rightPath)
{
    auto* view = new FileCompareView;
    QString error;
    bool ok = false;

    if (leftPath.isEmpty() || rightPath.isEmpty()) {
        const bool leftOnly = rightPath.isEmpty();
        const QString onlyPath = leftOnly ? leftPath : rightPath;
        ok = view->openSingleFile(onlyPath, leftOnly, &error);
    } else {
        ok = view->openFiles(leftPath, rightPath, &error);
    }

    if (!ok) {
        QMessageBox::warning(this, tr("Cannot compare files"),
                             error.isEmpty() ? tr("Unknown error.") : error);
        view->deleteLater();
        return false;
    }

    connectView(view);
    addView(view, view->leftName() + QStringLiteral(" ↔ ") + view->rightName());
    updatePathLabels(leftPath.isEmpty() ? tr("(Empty)") : leftPath,
                     rightPath.isEmpty() ? tr("(Empty)") : rightPath);
    if (!leftPath.isEmpty() && !rightPath.isEmpty()) {
        rememberPair(leftPath, rightPath);
        view->showComparisonResult();
    }
    return true;
}

bool MainWindow::openFolderCompare(const QString& leftPath, const QString& rightPath)
{
    if (!QFileInfo(leftPath).isDir() || !QFileInfo(rightPath).isDir()) {
        QMessageBox::warning(this, tr("Cannot compare folders"),
                             tr("Select two valid folders."));
        return false;
    }
    auto* view = new FolderCompareView;
    connectView(view);
    addView(view, QDir::toNativeSeparators(leftPath) + QStringLiteral(" ↔ ")
                     + QDir::toNativeSeparators(rightPath));
    view->compare(leftPath, rightPath);
    updatePathLabels(leftPath, rightPath);
    rememberPair(leftPath, rightPath);
    Settings::instance().setLastFolderComparePair(leftPath, rightPath);
    return true;
}

bool MainWindow::openFolderCompare3(const QString& leftPath, const QString& middlePath,
                                    const QString& rightPath)
{
    if (!QFileInfo(leftPath).isDir() || !QFileInfo(middlePath).isDir()
        || !QFileInfo(rightPath).isDir()) {
        QMessageBox::warning(this, tr("Cannot compare folders"),
                             tr("Select three valid folders."));
        return false;
    }
    auto* view = new FolderCompareView;
    connectView(view);
    addView(view, QDir::toNativeSeparators(leftPath) + QStringLiteral(" ↔ ")
                     + QDir::toNativeSeparators(middlePath) + QStringLiteral(" ↔ ")
                     + QDir::toNativeSeparators(rightPath));
    view->compare3(leftPath, middlePath, rightPath);
    updatePathLabels(leftPath, rightPath);
    showStatus(tr("Three-way folder comparison: %1, %2, %3")
                   .arg(leftPath)
                   .arg(middlePath)
                   .arg(rightPath));
    return true;
}

bool MainWindow::openImageCompare(const QString& leftPath, const QString& rightPath)
{
    auto* view = new ImageCompareView;
    QString error;
    if (!view->openFiles(leftPath, rightPath, &error)) {
        QMessageBox::warning(this, tr("Cannot compare images"), error);
        view->deleteLater();
        return false;
    }
    connectView(view);
    addView(view, QFileInfo(leftPath).fileName() + QStringLiteral(" ↔ ")
                     + QFileInfo(rightPath).fileName());
    updatePathLabels(leftPath, rightPath);
    rememberPair(leftPath, rightPath);
    return true;
}

bool MainWindow::openBinaryCompare(const QString& leftPath, const QString& rightPath)
{
    auto* view = new BinaryCompareView;
    QString error;
    if (!view->openFiles(leftPath, rightPath, &error)) {
        QMessageBox::warning(this, tr("Cannot compare binary files"), error);
        view->deleteLater();
        return false;
    }
    connectView(view);
    addView(view, QFileInfo(leftPath).fileName() + QStringLiteral(" ↔ ")
                     + QFileInfo(rightPath).fileName());
    updatePathLabels(leftPath, rightPath);
    rememberPair(leftPath, rightPath);
    return true;
}

bool MainWindow::openTableCompare(const QString& leftPath, const QString& rightPath)
{
    auto* view = new TableCompareView;
    QString error;
    if (!view->openFiles(leftPath, rightPath, &error)) {
        QMessageBox::warning(this, tr("Cannot compare tables"), error);
        view->deleteLater();
        return false;
    }
    connectView(view);
    addView(view, QFileInfo(leftPath).fileName() + QStringLiteral(" ↔ ")
                     + QFileInfo(rightPath).fileName());
    updatePathLabels(leftPath, rightPath);
    rememberPair(leftPath, rightPath);
    return true;
}

void MainWindow::dispatchPaths(const QString& leftPath, const QString& rightPath)
{
    if (leftPath.isEmpty() && rightPath.isEmpty())
        return;

    const QFileInfo leftInfo(leftPath);
    const QFileInfo rightInfo(rightPath);

    if ((leftInfo.exists() && leftInfo.isDir())
        || (rightInfo.exists() && rightInfo.isDir())) {
        openFolderCompare(leftPath, rightPath);
        return;
    }

    if (isImageFile(leftPath) && isImageFile(rightPath)) {
        openImageCompare(leftPath, rightPath);
        return;
    }

    if (isTableFile(leftPath) && isTableFile(rightPath)) {
        openTableCompare(leftPath, rightPath);
        return;
    }

    openFileCompare(leftPath, rightPath);
}

void MainWindow::addView(QWidget* view, const QString& title)
{
    // 记录打开前处于激活状态的子窗口：新视图关闭后应回到这个视图，
    // 而不是 QMdiArea 默认切换到的第一个标签页。
    QPointer<QMdiSubWindow> previous = m_mdi->activeSubWindow();

    QMdiSubWindow* sub = m_mdi->addSubWindow(view);
    sub->setAttribute(Qt::WA_DeleteOnClose);
    sub->setWindowTitle(title);
    view->setWindowTitle(title);
    sub->resize(qMax(640, width() - 120), qMax(420, height() - 160));
    sub->show();
    m_mdi->setActiveSubWindow(sub);

    if (previous && previous != sub) {
        connect(sub, &QObject::destroyed, this, [this, previous]() {
            if (previous && m_mdi->subWindowList().contains(previous.data()))
                m_mdi->setActiveSubWindow(previous.data());
        });
    }

    connect(sub, &QObject::destroyed, this, &MainWindow::updateWindowTitle);
    updateWindowTitle();
}

void MainWindow::connectView(QWidget* view)
{
    if (auto* file = qobject_cast<FileCompareView*>(view)) {
        connect(file, &FileCompareView::statusMessage, this, &MainWindow::showStatus);
        connect(file, &FileCompareView::modifiedChanged, this,
                [this](bool) { updateWindowTitle(); });
        // 双击文件比较视图顶部图标：打开 Compare Files 对话框并带入当前左右路径。
        connect(file, &FileCompareView::compareFilesRequested, this,
                [this](const QString& leftPath, const QString& rightPath) {
                    if (leftPath.isEmpty() && rightPath.isEmpty())
                        return;
                    showFileCompareDialog({ leftPath, rightPath });
                });
        return;
    }
    if (auto* folder = qobject_cast<FolderCompareView*>(view)) {
        connect(folder, &FolderCompareView::statusMessage, this,
                &MainWindow::showStatus);
        connect(folder, &FolderCompareView::openRequested, this,
                &MainWindow::onOpenRequested);
        return;
    }
    if (auto* table = qobject_cast<TableCompareView*>(view)) {
        connect(table, &TableCompareView::statusMessage, this,
                &MainWindow::showStatus);
        return;
    }
    if (auto* image = qobject_cast<ImageCompareView*>(view)) {
        connect(image, &ImageCompareView::statusMessage, this,
                &MainWindow::showStatus);
        return;
    }
    if (auto* binary = qobject_cast<BinaryCompareView*>(view)) {
        connect(binary, &BinaryCompareView::statusMessage, this,
                &MainWindow::showStatus);
    }
}

void MainWindow::onOpenRequested(const QString& leftPath, const QString& rightPath)
{
    dispatchPaths(leftPath, rightPath);
}

QWidget* MainWindow::activeView() const
{
    if (QMdiSubWindow* sub = m_mdi->activeSubWindow())
        return sub->widget();
    return nullptr;
}

FileCompareView* MainWindow::activeFileView() const
{
    return qobject_cast<FileCompareView*>(activeView());
}

FolderCompareView* MainWindow::activeFolderView() const
{
    return qobject_cast<FolderCompareView*>(activeView());
}

BinaryCompareView* MainWindow::activeBinaryView() const
{
    return qobject_cast<BinaryCompareView*>(activeView());
}

void MainWindow::showStatus(const QString& message)
{
    statusBar()->showMessage(message, 12000);
}

void MainWindow::updateWindowTitle()
{
    QString title = QStringLiteral("DiffScope");
    if (QMdiSubWindow* sub = m_mdi->activeSubWindow()) {
        QString subTitle = sub->windowTitle();
        if (auto* file = qobject_cast<FileCompareView*>(sub->widget())) {
            if (file->isModified())
                subTitle.prepend(QStringLiteral("*"));
        }
        if (!subTitle.isEmpty())
            title = subTitle + QStringLiteral(" - DiffScope");
    }
    setWindowTitle(title);
}

void MainWindow::updatePathLabels(const QString& left, const QString& right)
{
    m_leftLabel->setText(tr("Left: %1").arg(left.isEmpty() ? tr("(Empty)") : left));
    m_rightLabel->setText(tr("Right: %1").arg(right.isEmpty() ? tr("(Empty)") : right));
}

void MainWindow::rememberPair(const QString& leftPath, const QString& rightPath)
{
    Settings& settings = Settings::instance();
    QStringList pairs = settings.value(QStringLiteral("History/RecentPairs")).toStringList();
    for (int i = pairs.size() - 2; i >= 0; i -= 2) {
        if (pairs.at(i) == leftPath && pairs.value(i + 1) == rightPath) {
            pairs.removeAt(i + 1);
            pairs.removeAt(i);
        }
    }
    pairs.prepend(rightPath);
    pairs.prepend(leftPath);
    while (pairs.size() > 16)
        pairs.removeLast();
    settings.setValue(QStringLiteral("History/RecentPairs"), pairs);
    settings.sync();
    rebuildRecentMenu();
}

void MainWindow::rebuildRecentMenu()
{
    if (!m_recentMenu)
        return;
    m_recentMenu->clear();

    const QStringList pairs =
        Settings::instance().value(QStringLiteral("History/RecentPairs")).toStringList();
    if (pairs.size() < 2) {
        QAction* empty = m_recentMenu->addAction(tr("(None)"));
        empty->setEnabled(false);
        return;
    }

    for (int i = 0; i + 1 < pairs.size(); i += 2) {
        const QString left = pairs.at(i);
        const QString right = pairs.at(i + 1);
        QAction* action = m_recentMenu->addAction(
            left + QStringLiteral("  ↔  ") + right);
        connect(action, &QAction::triggered, this, [this, left, right] {
            dispatchPaths(left, right);
        });
    }
}

void MainWindow::saveActive()
{
    FileCompareView* file = activeFileView();
    if (!file) {
        showStatus(tr("The current tab has no text file to save."));
        return;
    }
    if (file->leftModified())
        saveActiveSide(true);
    if (file->rightModified())
        saveActiveSide(false);
    if (!file->isModified())
        showStatus(tr("There are no changes to save."));
}

bool MainWindow::saveSide(FileCompareView* file, bool leftSide)
{
    if (!file)
        return false;

    QString error;
    bool ok = false;
    const bool hasFile = leftSide ? file->leftHasFile() : file->rightHasFile();
    const QString currentPath = leftSide ? file->leftPath() : file->rightPath();

    if (hasFile && !currentPath.isEmpty()) {
        ok = leftSide ? file->saveLeft(&error) : file->saveRight(&error);
    } else {
        const QString path = QFileDialog::getSaveFileName(
            this, leftSide ? tr("Save Left As") : tr("Save Right As"),
            Settings::instance().lastDirectory(), tr("All files (*)"));
        if (path.isEmpty())
            return false;
        Settings::instance().setLastDirectory(QFileInfo(path).absolutePath());
        ok = leftSide ? file->saveLeftAs(path, &error)
                      : file->saveRightAs(path, &error);
    }

    if (!ok && !error.isEmpty())
        QMessageBox::warning(this, tr("Save Failed"), error);
    updateWindowTitle();
    return ok;
}

void MainWindow::saveActiveSide(bool leftSide)
{
    saveSide(activeFileView(), leftSide);
}

bool MainWindow::maybeSaveView(FileCompareView* file)
{
    if (!file || !file->isModified())
        return true;

    QMessageBox box(this);
    box.setIcon(QMessageBox::Warning);
    box.setWindowTitle(tr("Unsaved Changes"));
    box.setText(tr("%1 has unsaved changes. Do you want to save them?")
                    .arg(file->windowTitle()));
    QAbstractButton* saveButton = box.addButton(tr("Save"), QMessageBox::AcceptRole);
    QAbstractButton* discardButton = box.addButton(tr("Don't Save"),
                                                   QMessageBox::DestructiveRole);
    box.addButton(QMessageBox::Cancel);
    box.setDefaultButton(qobject_cast<QPushButton*>(saveButton));
    box.exec();

    if (box.clickedButton() == saveButton) {
        if (file->leftModified() && !saveSide(file, true))
            return false;
        if (file->rightModified() && !saveSide(file, false))
            return false;
        return !file->isModified();
    }
    return box.clickedButton() == discardButton;
}

void MainWindow::saveActiveAs()
{
    FileCompareView* file = activeFileView();
    if (!file) {
        showStatus(tr("The current tab has no text file to save."));
        return;
    }

    QMessageBox box(this);
    box.setWindowTitle(tr("Save As"));
    box.setText(tr("Choose which side to save:"));
    QAbstractButton* leftButton = box.addButton(tr("Left"), QMessageBox::AcceptRole);
    QAbstractButton* rightButton = box.addButton(tr("Right"), QMessageBox::AcceptRole);
    box.addButton(QMessageBox::Cancel);
    box.exec();
    if (box.clickedButton() == leftButton)
        saveActiveSide(true);
    else if (box.clickedButton() == rightButton)
        saveActiveSide(false);
}

void MainWindow::exportReport()
{
    FolderCompareView* folder = activeFolderView();
    if (!folder) {
        showStatus(tr("Switch to a folder comparison tab first."));
        return;
    }

    bool ok = false;
    const QStringList formats{tr("Plain Text"), tr("CSV"), tr("HTML"), tr("XML")};
    const QString chosen = QInputDialog::getItem(this, tr("Export Report"), tr("Report format:"),
                                                 formats, 0, false, &ok);
    if (!ok)
        return;

    ReportFormat format = ReportFormat::Text;
    if (chosen == formats.at(1))
        format = ReportFormat::Csv;
    else if (chosen == formats.at(2))
        format = ReportFormat::Html;
    else if (chosen == formats.at(3))
        format = ReportFormat::Xml;

    const QString path = QFileDialog::getSaveFileName(
        this, tr("Export Report"), Settings::instance().lastDirectory(),
        ReportWriter::fileFilterFor(format));
    if (path.isEmpty())
        return;
    Settings::instance().setLastDirectory(QFileInfo(path).absolutePath());

    QString error;
    if (!folder->exportReport(format, path, &error)) {
        QMessageBox::warning(this, tr("Export Failed"), error);
        return;
    }
    showStatus(tr("Report saved: %1").arg(path));
}

void MainWindow::printActive()
{
    FileCompareView* file = activeFileView();
    if (!file) {
        showStatus(tr("The current tab has no printable text."));
        return;
    }

    QPrinter printer(QPrinter::HighResolution);
    QPrintDialog dialog(&printer, this);
    dialog.setWindowTitle(tr("Print Comparison Result"));
    if (dialog.exec() != QDialog::Accepted)
        return;

    QTextDocument document;
    document.setPlainText(tr("Left: %1\n\n%2\n\n========== Right: %3 ==========\n\n%4")
                              .arg(file->leftName())
                              .arg(file->leftText())
                              .arg(file->rightName())
                              .arg(file->rightText()));
    document.print(&printer);
}

void MainWindow::generatePatch()
{
    const QString oldPath = pickFile(tr("Select the Original File for the Patch"));
    if (oldPath.isEmpty())
        return;
    const QString newPath = pickFile(tr("Select the Target File for the Patch"));
    if (newPath.isEmpty())
        return;

    TextDocument oldDoc;
    TextDocument newDoc;
    QString error;
    if (!oldDoc.load(oldPath, &error) || !newDoc.load(newPath, &error)) {
        QMessageBox::warning(this, tr("Generate Patch"), error);
        return;
    }
    if (oldDoc.isBinary() || newDoc.isBinary()) {
        QMessageBox::warning(this, tr("Generate Patch"), tr("Cannot generate a text patch for binary files."));
        return;
    }

    const QString start = Settings::instance().lastDirectory() + QLatin1Char('/')
        + QFileInfo(newPath).completeBaseName() + QStringLiteral(".patch");
    const QString target = QFileDialog::getSaveFileName(
        this, tr("Save Patch"), start,
        tr("Patch files (*.patch *.diff);;All files (*)"));
    if (target.isEmpty())
        return;

    PatchEngine::Options options;
    options.format = PatchFormat::Unified;
    const QString patch = PatchEngine::makePatch(
        oldDoc.plainLines(), newDoc.plainLines(),
        QFileInfo(oldPath).fileName(), QFileInfo(newPath).fileName(),
        Settings::instance().diffOptions(), options);

    QSaveFile file(target);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::warning(this, tr("Generate Patch"),
                             tr("Cannot write patch file: %1").arg(file.errorString()));
        return;
    }
    file.write(patch.toUtf8());
    if (!file.commit()) {
        QMessageBox::warning(this, tr("Generate Patch"),
                             tr("Failed to save patch: %1").arg(file.errorString()));
        return;
    }
    showStatus(tr("Patch saved to %1").arg(target));
}

void MainWindow::applyPatch()
{
    const QString targetPath = pickFile(tr("Select the File to Apply the Patch To"));
    if (targetPath.isEmpty())
        return;
    const QString patchPath = pickFile(
        tr("Select Patch File"), tr("Patch files (*.patch *.diff);;All files (*)"));
    if (patchPath.isEmpty())
        return;

    QFile patchFile(patchPath);
    if (!patchFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QMessageBox::warning(this, tr("Apply Patch"),
                             tr("Cannot read patch file: %1").arg(patchFile.errorString()));
        return;
    }
    const QString patchText = QString::fromUtf8(patchFile.readAll());
    patchFile.close();

    QString error;
    if (!PatchEngine::applyToFile(targetPath, patchText, &error,
                                  Settings::instance().backupFiles())) {
        QMessageBox::warning(this, tr("Apply Patch"), error);
        return;
    }
    showStatus(tr("Patch applied to %1").arg(targetPath));
    QMessageBox::information(this, tr("Apply Patch"),
                             tr("Patch successfully applied to:\n%1").arg(targetPath));
}

void MainWindow::findInActive()
{
    if (FileCompareView* file = activeFileView())
        file->find();
    else
        showStatus(tr("Find is only available in text comparison tabs."));
}

void MainWindow::findNextInActive()
{
    if (FileCompareView* file = activeFileView())
        file->findNext();
}

void MainWindow::navigateNext()
{
    if (FileCompareView* file = activeFileView())
        file->goToNextDiff();
    else if (BinaryCompareView* binary = activeBinaryView())
        binary->goToNextDiff();
    else
        showStatus(tr("The current tab does not support difference navigation."));
}

void MainWindow::navigatePrevious()
{
    if (FileCompareView* file = activeFileView())
        file->goToPreviousDiff();
    else if (BinaryCompareView* binary = activeBinaryView())
        binary->goToPreviousDiff();
    else
        showStatus(tr("The current tab does not support difference navigation."));
}

void MainWindow::copyLeftToRight()
{
    if (FileCompareView* file = activeFileView())
        file->copyLeftToRight();
    else
        showStatus(tr("Copy operations are only available for text comparisons."));
}

void MainWindow::copyRightToLeft()
{
    if (FileCompareView* file = activeFileView())
        file->copyRightToLeft();
    else
        showStatus(tr("Copy operations are only available for text comparisons."));
}

void MainWindow::copyLeftToRightAndAdvance()
{
    if (FileCompareView* file = activeFileView())
        file->copyLeftToRightAndAdvance();
    else
        showStatus(tr("Copy operations are only available for text comparisons."));
}

void MainWindow::copyRightToLeftAndAdvance()
{
    if (FileCompareView* file = activeFileView())
        file->copyRightToLeftAndAdvance();
    else
        showStatus(tr("Copy operations are only available for text comparisons."));
}

void MainWindow::toggleBookmark()
{
    if (FileCompareView* file = activeFileView())
        file->toggleBookmark();
    else
        showStatus(tr("Bookmarks are only available for text comparisons."));
}

void MainWindow::nextBookmark()
{
    if (FileCompareView* file = activeFileView())
        file->goToNextBookmark();
}

void MainWindow::previousBookmark()
{
    if (FileCompareView* file = activeFileView())
        file->goToPreviousBookmark();
}

void MainWindow::openInExternalEditor()
{
    if (FileCompareView* file = activeFileView())
        file->openInExternalEditor(true);
    else
        showStatus(tr("Open a text comparison first."));
}

void MainWindow::refreshActive()
{
    if (FileCompareView* file = activeFileView())
        file->refresh();
    else if (FolderCompareView* folder = activeFolderView())
        folder->refresh();
    else
        showStatus(tr("The current tab cannot be refreshed."));
}

void MainWindow::compareWebpages()
{
    bool ok = false;
    const QString leftUrl = QInputDialog::getText(
        this, tr("Compare Webpages"), tr("Left URL:"), QLineEdit::Normal,
        QStringLiteral("https://"), &ok);
    if (!ok || leftUrl.trimmed().isEmpty())
        return;
    const QString rightUrl = QInputDialog::getText(
        this, tr("Compare Webpages"), tr("Right URL:"), QLineEdit::Normal,
        QStringLiteral("https://"), &ok);
    if (!ok || rightUrl.trimmed().isEmpty())
        return;

    const auto download = [](const QString& address, QByteArray* data,
                             QString* error) -> bool {
        const QUrl url(address.trimmed());
        if (!url.isValid()) {
            *error = tr("Invalid URL: %1").arg(address);
            return false;
        }
        QNetworkAccessManager manager;
        QNetworkRequest request(url);
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                             QNetworkRequest::NoLessSafeRedirectPolicy);
        QNetworkReply* reply = manager.get(request);
        QEventLoop loop;
        QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
        loop.exec();
        if (reply->error() != QNetworkReply::NoError) {
            *error = reply->errorString();
            reply->deleteLater();
            return false;
        }
        *data = reply->readAll();
        reply->deleteLater();
        return true;
    };

    QByteArray leftData;
    QByteArray rightData;
    QString error;
    if (!download(leftUrl, &leftData, &error)
        || !download(rightUrl, &rightData, &error)) {
        QMessageBox::warning(this, tr("Compare Webpages"),
                             tr("Cannot download the page: %1").arg(error));
        return;
    }

    bool bom = false;
    const QString leftText = TextDocument::decode(
        leftData, TextDocument::detectEncoding(leftData, &bom));
    const QString rightText = TextDocument::decode(
        rightData, TextDocument::detectEncoding(rightData, &bom));

    auto* view = new FileCompareView;
    view->setDiffOptions(Settings::instance().diffOptions());
    view->setTexts(leftText, rightText, leftUrl, rightUrl);
    addView(view, tr("Webpage comparison"));
    view->showComparisonResult();
    showStatus(tr("Compared HTML source of %1 and %2").arg(leftUrl, rightUrl));
}

void MainWindow::installShellIntegration()
{
    QString error;
    if (!ShellIntegration::install(&error)) {
        QMessageBox::warning(this, tr("Shell Integration"), error);
        return;
    }
    QMessageBox::information(
        this, tr("Shell Integration"),
        tr("A \"Compare with DiffScope\" entry was added to the Explorer context menu."));
}

void MainWindow::removeShellIntegration()
{
    QString error;
    if (!ShellIntegration::remove(&error)) {
        QMessageBox::warning(this, tr("Shell Integration"), error);
        return;
    }
    QMessageBox::information(this, tr("Shell Integration"),
                             tr("The context menu entry was removed."));
}

void MainWindow::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Escape) {
        const int policy = Settings::instance().escPolicy();
        if (policy == 0 || policy == 1) {
            if (QMdiSubWindow* sub = m_mdi->activeSubWindow())
                sub->close();
            event->accept();
            return;
        }
        if (policy == 2) {
            event->accept();
            return;
        }
    }
    QMainWindow::keyPressEvent(event);
}

void MainWindow::showOptions()
{
    const TextEncoding oldEncoding = Settings::instance().fileEncoding();
    OptionsDialog dialog(this);
    if (dialog.exec() != QDialog::Accepted)
        return;

    const bool encodingChanged = Settings::instance().fileEncoding() != oldEncoding;
    const QString theme = Settings::instance()
                              .value(QStringLiteral("Appearance/Theme"),
                                     QStringLiteral("light"))
                              .toString();
    setThemeMode(Theme::modeFromString(theme));

    for (QMdiSubWindow* sub : m_mdi->subWindowList()) {
        if (auto* file = qobject_cast<FileCompareView*>(sub->widget())) {
            file->setDiffOptions(Settings::instance().diffOptions());
            file->applyEditorOptionsFromSettings();
            if (encodingChanged)
                file->reloadFromDisk();
        } else if (auto* folder = qobject_cast<FolderCompareView*>(sub->widget())) {
            folder->refresh();
        }
    }
}

void MainWindow::setThemeMode(ThemeMode mode)
{
    Theme::apply(*qApp, mode);
    Settings::instance().setValue(QStringLiteral("Appearance/Theme"),
                                  Theme::modeName(mode));
    Settings::instance().sync();
}

void MainWindow::showAbout()
{
    // 经典双栏布局：左侧图标 + 产品信息，右侧竖排按钮，下方项目主页分组，
    // 底部为许可证与致谢说明。颜色尽量取自调色板，以便适配深色主题。
    QDialog dialog(this);
    dialog.setWindowTitle(tr("About DiffScope"));
    dialog.setWindowIcon(windowIcon());
    dialog.resize(560, 360);

    // 平台信息：Qt 版本 + 操作系统 + CPU 架构，用于界面展示与“复制版本信息”。
    QString architecture = QSysInfo::currentCpuArchitecture();
    if (architecture == QLatin1String("x86_64"))
        architecture = QStringLiteral("x64");
    else if (architecture == QLatin1String("i386"))
        architecture = QStringLiteral("x86");
    else if (architecture == QLatin1String("arm64"))
        architecture = QStringLiteral("ARM64");
    const QString qtVersion = QString::fromLatin1(qVersion());
    const QString platformText =
        QStringLiteral("%1 %2").arg(QSysInfo::prettyProductName(), architecture);

    auto* layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(16, 16, 16, 12);
    layout->setSpacing(10);

    auto* header = new QHBoxLayout;
    header->setSpacing(16);

    auto* logo = new QLabel(&dialog);
    QIcon logoIcon(QStringLiteral(":/icons/app.ico"));
    if (logoIcon.isNull())
        logoIcon = QIcon(QStringLiteral(":/icons/app.svg"));
    logo->setPixmap(logoIcon.pixmap(72, 72));
    logo->setFixedSize(72, 72);
    logo->setAlignment(Qt::AlignCenter);
    header->addWidget(logo, 0, Qt::AlignVCenter);

    auto* info = new QVBoxLayout;
    info->setSpacing(2);

    auto* name = new QLabel(QStringLiteral("DiffScope"), &dialog);
    QFont nameFont = name->font();
    nameFont.setPixelSize(23);
    nameFont.setBold(true);
    name->setFont(nameFont);
    info->addWidget(name);

    auto* tagline = new QLabel(
        tr("A cross-platform file and folder comparison tool based on Qt"), &dialog);
    tagline->setWordWrap(true);
    QPalette secondaryPalette = tagline->palette();
    secondaryPalette.setColor(QPalette::WindowText,
                              secondaryPalette.color(QPalette::PlaceholderText));
    tagline->setPalette(secondaryPalette);
    info->addWidget(tagline);

    info->addSpacing(7);
    info->addWidget(new QLabel(
        tr("Version %1").arg(QApplication::applicationVersion()), &dialog));
    info->addWidget(new QLabel(tr("Qt %1 · %2").arg(qtVersion, platformText), &dialog));
    info->addWidget(new QLabel(QStringLiteral("(C) 2026 David Chen"), &dialog));
    header->addLayout(info, 1);

    auto* buttons = new QVBoxLayout;
    buttons->setSpacing(7);
    auto* okButton = new QPushButton(tr("OK"), &dialog);
    okButton->setDefault(true);
    okButton->setMinimumWidth(104);
    auto* copyButton = new QPushButton(tr("Copy Version Info"), &dialog);
    copyButton->setMinimumWidth(104);
    buttons->addWidget(okButton);
    buttons->addWidget(copyButton);
    buttons->addStretch(1);
    header->addLayout(buttons);

    layout->addLayout(header);

    // 项目主页：带边框分组，链接交给系统默认浏览器打开。
    auto* homeBox = new QFrame(&dialog);
    homeBox->setFrameShape(QFrame::StyledPanel);
    homeBox->setFrameShadow(QFrame::Plain);
    auto* homeLayout = new QVBoxLayout(homeBox);
    homeLayout->setContentsMargins(10, 7, 10, 7);
    homeLayout->setSpacing(3);
    homeLayout->addWidget(new QLabel(tr("Project homepage:"), homeBox));
    auto* linkLabel = new QLabel(
        QStringLiteral("<a href=\"https://github.com/David1934/DiffScope\">"
                       "github.com/David1934/DiffScope</a>"),
        homeBox);
    linkLabel->setOpenExternalLinks(true);
    linkLabel->setTextInteractionFlags(Qt::TextBrowserInteraction);
    homeLayout->addWidget(linkLabel);
    layout->addWidget(homeBox);

    auto* note = new QLabel(
        tr("License GPL-2.0-or-later · Thanks to the WinMerge and Qt projects.")
            + QLatin1Char('\n')
            + tr("This program is free software; you can redistribute it and/or modify it "
                 "under the terms of the GNU General Public License version 2 or later, "
                 "without any warranty."),
        &dialog);
    note->setWordWrap(true);
    QFont noteFont = note->font();
    noteFont.setPixelSize(11);
    note->setFont(noteFont);
    QPalette notePalette = note->palette();
    notePalette.setColor(QPalette::WindowText,
                         notePalette.color(QPalette::PlaceholderText));
    note->setPalette(notePalette);
    layout->addWidget(note);

    connect(okButton, &QPushButton::clicked, &dialog, &QDialog::accept);
    connect(copyButton, &QPushButton::clicked, &dialog,
            [this, copyButton, qtVersion, platformText]() {
                const QString text =
                    QStringLiteral("DiffScope %1\nQt %2\n%3\nGPL-2.0-or-later\n"
                                   "https://github.com/David1934/DiffScope")
                        .arg(QApplication::applicationVersion(), qtVersion, platformText);
                QApplication::clipboard()->setText(text);
                // 短暂反馈，避免用户不确定是否复制成功。
                copyButton->setText(tr("Copied"));
                QTimer::singleShot(1500, copyButton, [this, copyButton]() {
                    copyButton->setText(tr("Copy Version Info"));
                });
            });

    dialog.exec();
}

void MainWindow::closeAllWindows()
{
    m_mdi->closeAllSubWindows();
    updateWindowTitle();
}

void MainWindow::openProject()
{
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Open Project"), Settings::instance().lastDirectory(),
        tr("DiffScope projects (*.qwmproj *.json);;All files (*)"));
    if (!path.isEmpty())
        openProjectFile(path);
}

void MainWindow::saveProject()
{
    const QString path = QFileDialog::getSaveFileName(
        this, tr("Save Project"), Settings::instance().lastDirectory(),
        tr("DiffScope projects (*.qwmproj);;All files (*)"));
    if (!path.isEmpty())
        saveProjectFile(path);
}

void MainWindow::openProjectFile(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, tr("Failed to open project"),
                             tr("Cannot read %1: %2").arg(path, file.errorString()));
        return;
    }
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        QMessageBox::warning(this, tr("Failed to open project"),
                             tr("Invalid project file format: %1").arg(parseError.errorString()));
        return;
    }

    const QJsonObject object = document.object();
    const QString mode = object.value(QStringLiteral("mode")).toString();
    const QString left = object.value(QStringLiteral("left")).toString();
    const QString right = object.value(QStringLiteral("right")).toString();

    if (mode == QLatin1String("folder"))
        openFolderCompare(left, right);
    else if (mode == QLatin1String("image"))
        openImageCompare(left, right);
    else if (mode == QLatin1String("binary"))
        openBinaryCompare(left, right);
    else if (mode == QLatin1String("table"))
        openTableCompare(left, right);
    else
        openFileCompare(left, right);

    Settings::instance().addRecentProject(path);
}

void MainWindow::saveProjectFile(const QString& path)
{
    QString mode;
    QString left;
    QString right;

    if (auto* folder = activeFolderView()) {
        mode = QStringLiteral("folder");
        left = folder->leftRoot();
        right = folder->rightRoot();
    } else if (auto* file = activeFileView()) {
        mode = QStringLiteral("file");
        left = file->leftPath();
        right = file->rightPath();
    } else if (auto* image = qobject_cast<ImageCompareView*>(activeView())) {
        mode = QStringLiteral("image");
        left = image->leftPath();
        right = image->rightPath();
    } else if (auto* binary = qobject_cast<BinaryCompareView*>(activeView())) {
        mode = QStringLiteral("binary");
        left = binary->leftPath();
        right = binary->rightPath();
    } else if (auto* table = qobject_cast<TableCompareView*>(activeView())) {
        mode = QStringLiteral("table");
        left = table->leftPath();
        right = table->rightPath();
    }

    if (mode.isEmpty()) {
        showStatus(tr("There is no comparison tab that can be saved as a project."));
        return;
    }

    QJsonObject object;
    object.insert(QStringLiteral("version"), 1);
    object.insert(QStringLiteral("mode"), mode);
    object.insert(QStringLiteral("left"), left);
    object.insert(QStringLiteral("right"), right);

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)
        || file.write(QJsonDocument(object).toJson(QJsonDocument::Indented)) < 0
        || !file.commit()) {
        QMessageBox::warning(this, tr("Failed to save project"),
                             tr("Cannot write %1: %2").arg(path, file.errorString()));
        return;
    }
    Settings::instance().addRecentProject(path);
    showStatus(tr("Project saved: %1").arg(path));
}

void MainWindow::handleCommandLine(const QStringList& arguments)
{
    QString projectPath;
    QStringList positional;
    bool folderFlag = false;
    bool imageFlag = false;
    bool binaryFlag = false;
    bool tableFlag = false;
    bool mergeFlag = false;

    for (int i = 0; i < arguments.size(); ++i) {
        const QString arg = arguments.at(i);
        if (arg == QLatin1String("--project") && i + 1 < arguments.size()) {
            projectPath = arguments.at(++i);
        } else if (arg == QLatin1String("--folder") || arg == QLatin1String("--dir")) {
            folderFlag = true;
        } else if (arg == QLatin1String("--image")) {
            imageFlag = true;
        } else if (arg == QLatin1String("--binary")) {
            binaryFlag = true;
        } else if (arg == QLatin1String("--table") || arg == QLatin1String("--csv")) {
            tableFlag = true;
        } else if (arg == QLatin1String("--merge") || arg == QLatin1String("--three-way")) {
            mergeFlag = true;
        } else if (arg == QLatin1String("--ignore-case")) {
            DiffEngine::Options options = Settings::instance().diffOptions();
            options.ignoreCase = true;
            Settings::instance().setDiffOptions(options);
        } else if (arg == QLatin1String("--recursive")) {
            Settings::instance().setFolderRecursive(true);
        } else if (arg.startsWith(QLatin1String("--filter:"))) {
            Settings::instance().setFolderFilter(arg.mid(9));
        } else if (arg.startsWith(QLatin1Char('-'))) {
            // 未知选项忽略，保持向后兼容。
        } else {
            positional.append(arg);
        }
    }

    if (!projectPath.isEmpty()) {
        openProjectFile(projectPath);
        return;
    }

    if (mergeFlag && positional.size() >= 3) {
        MergeDialog dialog(this);
        QString error;
        if (!dialog.openFiles(positional.at(0), positional.at(1), positional.at(2),
                              &error)) {
            QMessageBox::warning(this, tr("Three-way Merge"), error);
            return;
        }
        dialog.exec();
        return;
    }

    if (positional.size() >= 2) {
        if (folderFlag)
            openFolderCompare(positional.at(0), positional.at(1));
        else if (imageFlag)
            openImageCompare(positional.at(0), positional.at(1));
        else if (binaryFlag)
            openBinaryCompare(positional.at(0), positional.at(1));
        else if (tableFlag)
            openTableCompare(positional.at(0), positional.at(1));
        else
            dispatchPaths(positional.at(0), positional.at(1));
        return;
    }

    if (positional.size() == 1)
        openFileCompare(positional.at(0), QString());
}

void MainWindow::readSettings()
{
    Settings& settings = Settings::instance();
    const QByteArray geometry = settings.windowGeometry();
    if (!geometry.isEmpty())
        restoreGeometry(geometry);
    const QByteArray state = settings.windowState();
    if (!state.isEmpty())
        restoreState(state);
}

void MainWindow::writeSettings()
{
    Settings& settings = Settings::instance();
    settings.setWindowGeometry(saveGeometry());
    settings.setWindowState(saveState());
    settings.sync();
}

bool MainWindow::eventFilter(QObject* eventObject, QEvent* event)
{
    // 关闭标签页时，若文本比较存在未保存的修改则提示保存。
    if (event->type() == QEvent::Close && !m_closing) {
        if (auto* sub = qobject_cast<QMdiSubWindow*>(eventObject)) {
            if (auto* file = qobject_cast<FileCompareView*>(sub->widget())) {
                if (!maybeSaveView(file)) {
                    event->ignore();
                    return true;
                }
            }
        }
    }

    // 文件拖放：统一拦截拖入主窗口/Compare Files 对话框的本地文件 URL，
    // 避免被子控件（如 QPlainTextEdit）当成文本内容处理。
    if (event->type() == QEvent::DragEnter || event->type() == QEvent::DragMove
        || event->type() == QEvent::Drop) {
        QWidget* target = qobject_cast<QWidget*>(eventObject);
        auto* dropEvent = static_cast<QDropEvent*>(event);
        if (isOwnWidget(target) && dropEvent->mimeData()->hasUrls()) {
            if (event->type() == QEvent::Drop) {
                int dropSide = -1;
                // 落在 Compare Files / Compare Folders 对话框上时，
                // 按落点判断覆盖左侧还是右侧输入框。
                if (target) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
                    const QPoint pos = dropEvent->position().toPoint();
#else
                    const QPoint pos = dropEvent->pos();
#endif
                    const QPoint globalPos = target->mapToGlobal(pos);
                    if (m_fileDialog && m_fileDialog->isVisible()
                        && (target == m_fileDialog.data()
                            || m_fileDialog->isAncestorOf(target))) {
                        dropSide = m_fileDialog->dropSideAt(globalPos);
                    } else if (m_folderDialog && m_folderDialog->isVisible()
                               && (target == m_folderDialog.data()
                                   || m_folderDialog->isAncestorOf(target))) {
                        dropSide = m_folderDialog->dropSideAt(globalPos);
                    }
                }
                handleDroppedPaths(localFilePaths(dropEvent->mimeData()), dropSide);
            } else {
                dropEvent->acceptProposedAction();
            }
            return true;
        }
    }

    return QMainWindow::eventFilter(eventObject, event);
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    if (!m_closing && Settings::instance().confirmExit()) {
        const QList<QMdiSubWindow*> subs = m_mdi->subWindowList();
        for (QMdiSubWindow* sub : subs) {
            if (auto* file = qobject_cast<FileCompareView*>(sub->widget())) {
                if (!maybeSaveView(file)) {
                    event->ignore();
                    return;
                }
            }
        }
    }

    m_closing = true;
    writeSettings();
    QMainWindow::closeEvent(event);
}

void MainWindow::dragEnterEvent(QDragEnterEvent* event)
{
    if (event->mimeData()->hasUrls())
        event->acceptProposedAction();
}

void MainWindow::dropEvent(QDropEvent* event)
{
    handleDroppedPaths(localFilePaths(event->mimeData()));
    event->acceptProposedAction();
}

} // namespace qwm
