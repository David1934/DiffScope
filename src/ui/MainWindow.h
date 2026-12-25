// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "Theme.h"

#include <QMainWindow>
#include <QStringList>

class QEvent;
class QLabel;
class QMdiArea;
class QMdiSubWindow;
class QMenu;

namespace qwm {

class BinaryCompareView;
class FileCompareView;
class FolderCompareView;
class ImageCompareView;
class TableCompareView;

// 主窗口：MDI 标签式界面、菜单/工具栏、命令行、最近比较、
// JSON 项目文件、单实例通讯入口与状态栏。
class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

    // 命令行参数（不含程序名）。支持文件、文件夹、--folder、--image、
    // --binary、--table、--three-way、--merge、--project 等，详见文档。
    void handleCommandLine(const QStringList& arguments);

protected:
    void closeEvent(QCloseEvent* event) override;
    bool eventFilter(QObject* eventObject, QEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private slots:
    void pickAndCompareFiles();
    void openTextCompare();
    void pickAndCompareFolders();
    void pickAndCompareImages();
    void pickAndCompareBinary();
    void pickAndCompareTables();
    void pickAndThreeWayMerge();
    void pickAndThreeWayFolders();

    void openProject();
    void saveProject();

    void saveActive();
    void saveActiveAs();
    void exportReport();
    void printActive();
    void generatePatch();
    void applyPatch();

    void findInActive();
    void findNextInActive();
    void toggleBookmark();
    void nextBookmark();
    void previousBookmark();
    void openInExternalEditor();
    void refreshActive();
    void compareWebpages();
    void installShellIntegration();
    void removeShellIntegration();
    void navigateNext();
    void navigatePrevious();
    void copyLeftToRight();
    void copyRightToLeft();
    void copyLeftToRightAndAdvance();
    void copyRightToLeftAndAdvance();

    void showOptions();
    void setThemeMode(ThemeMode mode);
    void showAbout();

    void closeAllWindows();
    void onOpenRequested(const QString& leftPath, const QString& rightPath);

private:
    void createUi();
    void createMenus();
    void createStatusBar();
    void readSettings();
    void writeSettings();

    bool openFileCompare(const QString& leftPath, const QString& rightPath);
    bool openFolderCompare(const QString& leftPath, const QString& rightPath);
    bool openFolderCompare3(const QString& leftPath, const QString& middlePath,
                            const QString& rightPath);
    bool openImageCompare(const QString& leftPath, const QString& rightPath);
    bool openBinaryCompare(const QString& leftPath, const QString& rightPath);
    bool openTableCompare(const QString& leftPath, const QString& rightPath);
    void dispatchPaths(const QString& leftPath, const QString& rightPath);

    void addView(QWidget* view, const QString& title);
    void connectView(QWidget* view);
    QWidget* activeView() const;

    FileCompareView* activeFileView() const;
    FolderCompareView* activeFolderView() const;
    BinaryCompareView* activeBinaryView() const;

    void showStatus(const QString& message);
    void updateWindowTitle();
    void rememberPair(const QString& leftPath, const QString& rightPath);
    void rebuildRecentMenu();
    void updatePathLabels(const QString& left, const QString& right);

    void openProjectFile(const QString& path);
    void saveProjectFile(const QString& path);
    void saveActiveSide(bool leftSide);
    // 关闭标签页/退出前若有未保存修改则提示保存；返回 false 表示用户取消。
    bool maybeSaveView(FileCompareView* file);
    bool saveSide(FileCompareView* file, bool leftSide);

    QString pickFile(const QString& title, const QString& filter = QString());
    QString pickDirectory(const QString& title);

    QMdiArea* m_mdi = nullptr;
    QLabel* m_leftLabel = nullptr;
    QLabel* m_rightLabel = nullptr;
    QMenu* m_recentMenu = nullptr;
    QString m_lastPairLeft;
    QString m_lastPairRight;
    bool m_closing = false;
};

} // namespace qwm
