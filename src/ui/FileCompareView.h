// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "core/DiffEngine.h"
#include "core/TextDocument.h"

#include <QSet>
#include <QWidget>
#include <QVector>

class QLabel;
class QLineEdit;
class QSplitter;
class QFileSystemWatcher;
class QToolButton;

namespace qwm {

class DiffPane;
class OverviewBar;

// 文本文件比较视图：左右两个 DiffPane，滚动同步、差异导航、
// 行/选区复制合并、保存、行过滤器、书签、位置窗格与自动重载。
class FileCompareView : public QWidget
{
    Q_OBJECT

public:
    explicit FileCompareView(QWidget* parent = nullptr);

    bool openFiles(const QString& leftPath, const QString& rightPath,
                   QString* error = nullptr);
    // 单侧打开一个真实文件：保留文件路径，允许编辑后直接保存。
    bool openSingleFile(const QString& path, bool leftSide, QString* error = nullptr);
    bool setTexts(const QString& leftText, const QString& rightText,
                  const QString& leftName = QStringLiteral("Left"),
                  const QString& rightName = QStringLiteral("Right"));

    bool saveLeft(QString* error = nullptr);
    bool saveRight(QString* error = nullptr);
    bool saveLeftAs(const QString& path, QString* error = nullptr);
    bool saveRightAs(const QString& path, QString* error = nullptr);

    bool isModified() const { return m_leftModified || m_rightModified; }
    bool leftModified() const { return m_leftModified; }
    bool rightModified() const { return m_rightModified; }
    QString leftText() const { return m_leftLines.join(QLatin1Char('\n')); }
    QString rightText() const { return m_rightLines.join(QLatin1Char('\n')); }
    QString leftPath() const { return m_leftDoc.path(); }
    QString rightPath() const { return m_rightDoc.path(); }
    bool leftHasFile() const { return m_leftIsFile; }
    bool rightHasFile() const { return m_rightIsFile; }
    QString leftName() const;
    QString rightName() const;

    void setDiffOptions(const DiffEngine::Options& options);
    DiffEngine::Options diffOptions() const { return m_options; }
    void refresh();
    // 首次比较完成后（视图已加入主窗口并显示）调用：
    // 有差异时定位到第一个差异块，无差异时弹出内容相同的提示对话框。
    void showComparisonResult();
    void applyEditorOptionsFromSettings();

    // 行过滤器（le: 前缀表示正则，其余按子串匹配）。
    void setLineFilter(const QString& filter);
    QString lineFilter() const;

    // 在外部编辑器中打开某一侧文件。
    void openInExternalEditor(bool leftSide);

    // 文件被外部修改时重新载入（受设置中的自动重载开关控制）。
    void reloadFromDisk();

    int diffCount() const;
    int currentDiffIndex() const { return m_currentDiffIndex; }

public slots:
    void goToNextDiff();
    void goToPreviousDiff();
    void goToFirstDiff();
    void goToLastDiff();

    void copyLeftToRight();
    void copyRightToLeft();
    // WinMerge 风格的 Copy and Advance：复制当前差异块后跳到下一个差异。
    void copyLeftToRightAndAdvance();
    void copyRightToLeftAndAdvance();
    void copyLeftSelectionToRight();
    void copyRightSelectionToLeft();

    void toggleBookmark();
    void goToNextBookmark();
    void goToPreviousBookmark();

    void find();
    void findNext();

signals:
    void statusMessage(const QString& message);
    void modifiedChanged(bool modified);
    // 请求打开“文件比较”对话框并带入当前左右完整路径。
    void compareFilesRequested(const QString& leftPath, const QString& rightPath);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void buildUi();
    // 更新顶部路径栏（显示左右完整路径，过长时中间省略）。
    void updateHeaderPaths();
    void updatePathLabelElision(QLabel* label, const QString& fullText);
    void applyEditorOptions();
    void updatePanesFromModel(bool resetText);
    // 重建差异块、显示行模型与高亮（WinMerge 风格：短边补 filler 行）。
    void updateHighlights(bool forceDisplayReset = false);
    void rebuildDisplayModel();
    void applyDisplayModel(bool force = false);
    void updateHighlightSelections();
    // 同步右侧分布条的当前视口位置（顶部显示行与可见行数）。
    void updateOverviewViewport();
    void applyEdit(bool leftSide);
    // 用户手动编辑：把窗格文本同步回行模型并重新计算差异。
    void onPaneTextChanged(bool leftSide);
    bool syncEditedSide(bool leftSide);
    void refreshAfterEdit(bool leftSide);
    // 整块复制：把当前差异块从一侧复制到另一侧（leftToRight 决定方向），
    // 返回被复制块在源文档中的结束行号；没有可复制的差异时返回 -1。
    int copyDiffBlock(bool leftToRight);
    // 复制后前进：在重新计算出的差异块中定位到被复制块之后的第一个差异。
    void advanceAfterCopy(int sourceEnd, bool leftSide);
    void navigateToBlock(int blockIndex);
    int blockIndexForDisplayLine(int displayLine) const;
    // 解析整块复制的目标差异块：优先光标所在块，其次当前差异块，
    // 最后回退到第一个差异块（光标停在相同行时箭头按钮仍可用）。
    int targetDiffBlock(DiffPane* pane) const;
    int displayLineForRealLine(int realLine) const;
    int realLineForDisplayLine(int displayLine, bool leftSide) const;
    int realInsertIndexForDisplayLine(int displayLine, bool leftSide) const;
    QStringList selectedLines(DiffPane* pane) const;
    QStringList diffInputLines(bool leftSide) const;
    void applyLineFilter();
    void updateBookmarks();
    void scrollToBookmark(int line);
    void setupWatcher();
    bool backupBeforeSave(const QString& path);

    QSplitter* m_splitter = nullptr;
    DiffPane* m_leftPane = nullptr;
    DiffPane* m_rightPane = nullptr;
    OverviewBar* m_overview = nullptr;
    QLineEdit* m_filterEdit = nullptr;
    QLabel* m_leftPathLabel = nullptr;
    QLabel* m_rightPathLabel = nullptr;
    QToolButton* m_compareButton = nullptr;
    QFileSystemWatcher* m_watcher = nullptr;
    QString m_leftPathText;
    QString m_rightPathText;

    TextDocument m_leftDoc;
    TextDocument m_rightDoc;
    QStringList m_leftLines;
    QStringList m_rightLines;

    DiffEngine::Options m_options;
    QVector<DiffBlock> m_blocks;
    int m_currentDiffIndex = -1;

    // 显示行模型：差异块在显示上占 max(左行数, 右行数) 行，
    // 较短一侧补空白 filler 行（真实行号为 -1），保证两侧后续行对齐。
    QStringList m_leftDisplayLines;
    QStringList m_rightDisplayLines;
    QVector<int> m_leftDisplayNumbers;
    QVector<int> m_rightDisplayNumbers;
    QVector<int> m_blockDisplayStart;
    QVector<DiffBlock> m_displayBlocks;
    QStringList m_shownLeftDisplay;
    QStringList m_shownRightDisplay;
    QVector<int> m_shownLeftNumbers;
    QVector<int> m_shownRightNumbers;

    bool m_leftModified = false;
    bool m_rightModified = false;
    bool m_leftIsFile = false;
    bool m_rightIsFile = false;
    bool m_syncing = false;
    // 程序化加载/刷新期间为 true：抑制窗格 textChanged 被误判为用户编辑。
    bool m_editSuppressed = false;
    // 延迟滚动校正的代数标记：新的导航/刷新会作废尚未执行的回调。
    int m_viewAnchorGeneration = 0;

    QSet<int> m_bookmarks;
    QString m_lastSearch;
};

} // namespace qwm
