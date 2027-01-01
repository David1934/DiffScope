// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "core/FolderCompareEngine.h"
#include "core/ReportWriter.h"

#include <QHash>
#include <QLabel>
#include <QSet>
#include <QWidget>
#include <QVector>

class QComboBox;
class QEvent;
class QProgressBar;
class QTreeWidget;
class QTreeWidgetItem;
class QAction;
class QTimer;
class QHideEvent;
class QResizeEvent;
class QShowEvent;
template <typename T> class QFutureWatcher;

namespace qwm {

// 工具条中的状态文字：空间不足时右侧省略显示，悬停可查看全文。
class ElidedLabel : public QLabel
{
public:
    explicit ElidedLabel(QWidget* parent = nullptr);

    void setFullText(const QString& text);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    void updateElidedText();

    QString m_fullText;
};

// 文件夹同步方向：None 表示无需处理；Delete 表示删除两侧同名文件；
// Equal 表示用户已执行同步拷贝、两侧内容一致（方向列显示等号）。
enum class SyncDirection {
    None,
    LeftToRight,
    RightToLeft,
    Delete,
    Equal
};

// 文件夹比较视图：后台线程比较两个（或三个）目录，树形展示结果，
// 支持复制/删除同步、双击打开文件比较、导出报表。
class FolderCompareView : public QWidget
{
    Q_OBJECT

public:
    explicit FolderCompareView(QWidget* parent = nullptr);
    ~FolderCompareView() override;

    void compare(const QString& leftDir, const QString& rightDir);
    void compare3(const QString& leftDir, const QString& middleDir,
                  const QString& rightDir);
    void refresh();
    void abort();
    bool isBusy() const;
    bool isThreeWay() const { return m_threeWay; }

    QString leftRoot() const { return m_leftRoot; }
    QString middleRoot() const { return m_middleRoot; }
    QString rightRoot() const { return m_rightRoot; }

    QString currentLeftPath() const;
    QString currentRightPath() const;
    QVector<FolderCompareItem> items() const { return m_items; }

    bool exportReport(ReportFormat format, const QString& path,
                      QString* error = nullptr);

    // 结果过滤：0 全部，1 仅差异，2 仅左侧，3 仅右侧，4 仅相同。
    void setResultFilter(int filter);
    int resultFilter() const { return m_resultFilter; }

    // 是否显示内容相同的文件（与 View → Show Same Files 同步）。
    void setShowSameFiles(bool show);

protected:
    // 切换标签（如双击打开文件比较视图）时保存并恢复当前高亮行与滚动位置。
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;
    // 用户主动操作树控件（点击/按键/滚轮）后结束高亮恢复期。
    bool eventFilter(QObject* watched, QEvent* event) override;

signals:
    void statusMessage(const QString& message);
    void openRequested(const QString& leftPath, const QString& rightPath);

private slots:
    void onFinished();
    void onDoubleClicked(QTreeWidgetItem* item, int column);
    void onContextMenu(const QPoint& pos);

    void copyToRight();
    void copyToLeft();
    void deleteLeft();
    void deleteRight();

private:
    void buildUi();
    void startCompare();
    void setBusyUi(bool busy);
    FolderCompareOptions buildOptions() const;
    void populateTree();
    // 增量刷新：把工作线程投递的一批条目追加到树中。
    void appendIncrementalItems(int runId, const QVector<FolderCompareItem>& batch);
    void handleProgress(int runId, int scanned, int total);
    // 按条目内容构建一个树节点（不设置最终索引，索引由 populateTree 补全）。
    QTreeWidgetItem* appendItemNode(const FolderCompareItem& item);
    void applyResultFilter();
    QTreeWidgetItem* ensureDirectoryChain(const QString& relativePath);
    const FolderCompareItem* currentItem() const;
    // 按相对路径查找树节点并恢复高亮行与滚动位置。
    QTreeWidgetItem* findItemByRelativePath(const QString& relativePath) const;
    bool restoreSelectionNow();

    // 同步方向列（仅双目录模式）。
    SyncDirection defaultSyncDirection(const FolderCompareItem& item) const;
    SyncDirection syncDirectionFor(const FolderCompareItem& item) const;
    void updateSyncIcon(QTreeWidgetItem* node);
    void showSyncMenu(const QPoint& pos, QTreeWidgetItem* node);
    void executeSyncAction(int index);
    // 按条目下标查找对应的树节点（过滤仅隐藏节点，迭代器仍可遍历到）。
    QTreeWidgetItem* nodeForItemIndex(int index) const;
    // 拷贝成功后只把该行图标换成等号，不触发整树重新比较。
    void markItemSynchronized(const QString& relativePath, QTreeWidgetItem* node);

    QTreeWidget* m_tree = nullptr;
    ElidedLabel* m_summary = nullptr;
    QProgressBar* m_progress = nullptr;
    QComboBox* m_filterCombo = nullptr;
    QAction* m_refreshAction = nullptr;
    // 工具条中通过 addWidget 加入的控件，可见性必须由对应 QAction 控制。
    QAction* m_progressAction = nullptr;
    QTimer* m_spinTimer = nullptr;
    int m_spinAngle = 0;
    QFutureWatcher<QVector<FolderCompareItem>>* m_watcher = nullptr;

    QString m_leftRoot;
    QString m_middleRoot;
    QString m_rightRoot;
    bool m_threeWay = false;
    bool m_aborted = false;
    int m_resultFilter = 0;
    // 比较任务的代际编号：丢弃上一轮任务残留的跨线程回调。
    int m_compareRunId = 0;
    // 本轮增量投递中已显示的文件数（不含目录）。
    int m_incrementalFiles = 0;

    QVector<FolderCompareItem> m_items;
    QHash<QString, QTreeWidgetItem*> m_dirNodes;
    // 用户对同步方向的手动调整（按相对路径保存，刷新后仍然有效）。
    QHash<QString, SyncDirection> m_syncOverrides;
    // 本轮比较中已通过同步拷贝变为一致的条目（仅运行期有效，重新比较即清空）。
    QSet<QString> m_syncedPaths;
    // 切换标签前记录的高亮行与滚动位置，返回本视图时恢复。
    QString m_savedSelectionPath;
    int m_savedScrollValue = -1;
    bool m_restoringSelection = false;
    // 返回本视图后、用户主动操作前为 true：期间当前项被改到别的行都会还原。
    bool m_pendingRestore = false;
};

} // namespace qwm
