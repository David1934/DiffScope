// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "core/FolderCompareEngine.h"
#include "core/ReportWriter.h"

#include <QHash>
#include <QWidget>
#include <QVector>

class QLabel;
class QComboBox;
class QProgressBar;
class QTreeWidget;
class QTreeWidgetItem;
class QAction;
class QTimer;
template <typename T> class QFutureWatcher;

namespace qwm {

// 文件夹同步方向：None 表示无需处理；Delete 表示删除两侧同名文件。
enum class SyncDirection {
    None,
    LeftToRight,
    RightToLeft,
    Delete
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

    // 同步方向列（仅双目录模式）。
    SyncDirection defaultSyncDirection(const FolderCompareItem& item) const;
    SyncDirection syncDirectionFor(const FolderCompareItem& item) const;
    void updateSyncIcon(QTreeWidgetItem* node);
    void showSyncMenu(const QPoint& pos, QTreeWidgetItem* node);
    void executeSyncAction(int index);

    QTreeWidget* m_tree = nullptr;
    QLabel* m_summary = nullptr;
    QLabel* m_compareCountLabel = nullptr;
    QProgressBar* m_progress = nullptr;
    QComboBox* m_filterCombo = nullptr;
    QAction* m_refreshAction = nullptr;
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
};

} // namespace qwm
