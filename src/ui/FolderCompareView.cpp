// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "FolderCompareView.h"
#include "Theme.h"
#include "UiIcons.h"
#include "core/BackupManager.h"
#include "core/Settings.h"

#include <QAction>
#include <QColor>
#include <QComboBox>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFileInfo>
#include <QFontMetrics>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QHideEvent>
#include <QIcon>
#include <QItemSelectionModel>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPalette>
#include <QPixmap>
#include <QPolygonF>
#include <QProgressBar>
#include <QResizeEvent>
#include <QScrollBar>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QStyle>
#include <QThreadPool>
#include <QTimer>
#include <QToolBar>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QTreeWidgetItemIterator>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>

#include <functional>

namespace qwm {

namespace {

QString formatSize(qint64 size)
{
    if (size < 0)
        return QStringLiteral("-");
    if (size < 1024)
        return QObject::tr("%1 B").arg(size);
    if (size < 1024 * 1024)
        return QObject::tr("%1 KB").arg(size / 1024.0, 0, 'f', 1);
    if (size < 1024LL * 1024 * 1024)
        return QObject::tr("%1 MB").arg(size / (1024.0 * 1024.0), 0, 'f', 1);
    return QObject::tr("%1 GB").arg(size / (1024.0 * 1024.0 * 1024.0), 0, 'f', 2);
}

QString formatTime(const QDateTime& time)
{
    return time.isValid() ? time.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"))
                          : QStringLiteral("-");
}

// 同步方向列在双目录模式下的列号。
constexpr int kSyncColumn = 4;

// 同步方向图标：蓝色箭头表示左→右，橙色箭头表示右→左，删除模式为红色叉，
// 已同步（两侧一致）为绿色等号。
QIcon syncDirectionIcon(SyncDirection direction)
{
    if (direction == SyncDirection::None)
        return QIcon();

    QPixmap pixmap(32, 32);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.scale(2.0, 2.0);

    if (direction == SyncDirection::Delete) {
        QPen pen(QColor(0xcc, 0x33, 0x33), 2.0);
        pen.setCapStyle(Qt::RoundCap);
        painter.setPen(pen);
        painter.drawLine(QPointF(3, 3), QPointF(13, 13));
        painter.drawLine(QPointF(13, 3), QPointF(3, 13));
    } else if (direction == SyncDirection::Equal) {
        // 绿色等号：两条圆角横线，语义为“两侧已同步一致”。
        QPen pen(QColor(0x2e, 0x7d, 0x32), 2.2);
        pen.setCapStyle(Qt::RoundCap);
        painter.setPen(pen);
        painter.drawLine(QPointF(3, 6.2), QPointF(13, 6.2));
        painter.drawLine(QPointF(3, 9.8), QPointF(13, 9.8));
    } else {
        const bool toRight = direction == SyncDirection::LeftToRight;
        painter.setPen(Qt::NoPen);
        // 左→右用蓝色，右→左用橙色，方向一目了然。
        painter.setBrush(toRight ? QColor(0x1f, 0x6f, 0xd1) : QColor(0xd9, 0x7a, 0x1a));
        QPolygonF arrow;
        if (toRight) {
            arrow << QPointF(2, 6.5) << QPointF(8.5, 6.5) << QPointF(8.5, 3.5)
                  << QPointF(14.5, 8) << QPointF(8.5, 12.5) << QPointF(8.5, 9.5)
                  << QPointF(2, 9.5);
        } else {
            arrow << QPointF(14, 6.5) << QPointF(7.5, 6.5) << QPointF(7.5, 3.5)
                  << QPointF(1.5, 8) << QPointF(7.5, 12.5) << QPointF(7.5, 9.5)
                  << QPointF(14, 9.5);
        }
        painter.drawPolygon(arrow);
    }
    painter.end();
    return QIcon(pixmap);
}

// 覆盖写入单个文件。
// 优先直接打开目标文件截断写入：部分共享目录（如 Samba/CIFS 映射盘）允许写文件
// 但拒绝删除已存在的文件，此时“先删除再复制”会失败，而覆盖写入可以成功。
bool copyFileOverwrite(const QString& source, const QString& target, QString* error)
{
    QFile sourceFile(source);
    if (!sourceFile.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QObject::tr("Cannot read file: %1").arg(source);
        return false;
    }

    QFile targetFile(target);
    if (!targetFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        // 回退到“删除后复制”，适用于目标文件带只读属性等场景。
        if (!QFile::exists(target) || !QFile::remove(target)
            || !QFile::copy(source, target)) {
            if (error)
                *error = QObject::tr("Cannot copy file: %1").arg(target);
            return false;
        }
        return true;
    }

    while (!sourceFile.atEnd()) {
        const QByteArray chunk = sourceFile.read(1024 * 1024);
        if (chunk.isEmpty() && sourceFile.error() != QFileDevice::NoError) {
            if (error)
                *error = QObject::tr("Cannot read file: %1").arg(source);
            return false;
        }
        if (targetFile.write(chunk) != chunk.size()) {
            if (error)
                *error = QObject::tr("Cannot copy file: %1").arg(target);
            return false;
        }
    }
    targetFile.close();
    return true;
}

bool copyDirectoryContents(const QString& source, const QString& target, QString* error)
{
    QDir sourceDir(source);
    if (!QDir().mkpath(target)) {
        if (error)
            *error = QObject::tr("Cannot create directory: %1").arg(target);
        return false;
    }

    const QFileInfoList entries =
        sourceDir.entryInfoList(QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot
                                    | QDir::Hidden | QDir::System);
    for (const QFileInfo& entry : entries) {
        const QString destination = QDir(target).filePath(entry.fileName());
        if (entry.isDir()) {
            if (!copyDirectoryContents(entry.absoluteFilePath(), destination, error))
                return false;
        } else {
            if (!copyFileOverwrite(entry.absoluteFilePath(), destination, error))
                return false;
        }
    }
    return true;
}

bool copyPath(const QString& source, const QString& target, QString* error)
{
    const QFileInfo info(source);
    if (!info.exists()) {
        if (error)
            *error = QObject::tr("Source file does not exist: %1").arg(source);
        return false;
    }
    if (info.isDir())
        return copyDirectoryContents(source, target, error);

    if (!copyFileOverwrite(source, target, error))
        return false;
    return true;
}

bool removePath(const QString& path, bool toTrash, QString* error)
{
    const QFileInfo info(path);
    if (!info.exists())
        return true;
    if (info.isDir()) {
        QDir dir(path);
        if (!dir.removeRecursively()) {
            if (error)
                *error = QObject::tr("Cannot delete directory: %1").arg(path);
            return false;
        }
        return true;
    }
    if (toTrash) {
        QString trashed;
        if (QFile::moveToTrash(path, &trashed))
            return true;
        // 回收站不可用时退回永久删除。
    }
    if (!QFile::remove(path)) {
        if (error)
            *error = QObject::tr("Cannot delete file: %1").arg(path);
        return false;
    }
    return true;
}

// 扫描中使用的图标：外围顺时针旋转的圆环 + 中间实心方块（点击停止）。
QIcon scanningIcon(int size, int angle, const QColor& color)
{
    QPixmap pixmap(size, size);
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const qreal margin = size * 0.16;
    const QRectF ring(margin, margin, size - 2 * margin, size - 2 * margin);
    QPen pen(color, qMax(2.0, size * 0.11));
    pen.setCapStyle(Qt::RoundCap);
    painter.setPen(pen);
    // Qt 的角度逆时针为正；取负角度实现顺时针旋转。
    painter.drawArc(ring, -angle * 16, 270 * 16);

    const qreal square = size * 0.30;
    const QRectF center((size - square) / 2.0, (size - square) / 2.0, square, square);
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    painter.drawRoundedRect(center, square * 0.18, square * 0.18);
    painter.end();

    return QIcon(pixmap);
}

} // namespace

FolderCompareView::FolderCompareView(QWidget* parent)
    : QWidget(parent)
{
    buildUi();
    if (!Settings::instance().folderShowSameFiles())
        setResultFilter(1);
}

FolderCompareView::~FolderCompareView()
{
    m_aborted = true;
    if (m_watcher && m_watcher->isRunning())
        m_watcher->waitForFinished();
}

ElidedLabel::ElidedLabel(QWidget* parent)
    : QLabel(parent)
{
}

void ElidedLabel::setFullText(const QString& text)
{
    m_fullText = text;
    setToolTip(text);
    updateElidedText();
}

QSize ElidedLabel::sizeHint() const
{
    // 按全文宽度给出理想尺寸，避免文字被省略后 sizeHint 变小引发反复重排。
    const QFontMetrics fm = fontMetrics();
    return QSize(fm.horizontalAdvance(m_fullText) + 8, fm.height() + 4);
}

QSize ElidedLabel::minimumSizeHint() const
{
    // 最小宽度为 0：工具条空间不足时优先压缩标签而不是把后续控件挤出可见区。
    return QSize(0, fontMetrics().height() + 4);
}

void ElidedLabel::resizeEvent(QResizeEvent* event)
{
    QLabel::resizeEvent(event);
    updateElidedText();
}

void ElidedLabel::updateElidedText()
{
    QLabel::setText(fontMetrics().elidedText(m_fullText, Qt::ElideRight, width()));
}

void FolderCompareView::buildUi()
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(4);

    auto* bar = new QToolBar(this);
    bar->setIconSize(QSize(20, 20));
    bar->setToolButtonStyle(Qt::ToolButtonIconOnly);

    // 空闲时是 Refresh，扫描中变成“旋转圆环 + 停止方块”，点击即停止。
    m_refreshAction = bar->addAction(UiIcons::icon(UiIcons::Refresh),
                                     tr("Refresh"));
    m_refreshAction->setToolTip(tr("Refresh"));
    bar->addSeparator();
    QAction* copyRightAction = bar->addAction(UiIcons::icon(UiIcons::LeftToRight),
                                              tr("Copy to Right"));
    QAction* copyLeftAction = bar->addAction(UiIcons::icon(UiIcons::RightToLeft),
                                             tr("Copy to Left"));
    QAction* deleteLeftAction = bar->addAction(
        style()->standardIcon(QStyle::SP_TrashIcon), tr("Delete Left"));
    QAction* deleteRightAction = bar->addAction(
        style()->standardIcon(QStyle::SP_TrashIcon), tr("Delete Right"));
    bar->addSeparator();
    bar->addWidget(new QLabel(tr("Show: "), this));
    m_filterCombo = new QComboBox(this);
    m_filterCombo->addItem(tr("All"));
    m_filterCombo->addItem(tr("Differences"));
    m_filterCombo->addItem(tr("Left only"));
    m_filterCombo->addItem(tr("Right only"));
    m_filterCombo->addItem(tr("Same"));
    m_filterCombo->setToolTip(tr("Filter the result list"));
    bar->addWidget(m_filterCombo);
    bar->addSeparator();

    m_summary = new ElidedLabel(this);
    m_summary->setFullText(tr("Select two folders to compare."));
    m_progress = new QProgressBar(this);
    m_progress->setRange(0, 0);
    m_progress->setMaximumWidth(140);
    m_progress->setMinimumWidth(60);

    // addWidget 加入的控件由 QWidgetAction 管理，可见性必须设置到 action 上，
    // 直接 setVisible 在工具条布局中可能不生效。
    m_progressAction = bar->addWidget(m_progress);
    m_progressAction->setVisible(false);
    bar->addWidget(m_summary);
    layout->addWidget(bar);

    m_tree = new QTreeWidget(this);
    m_tree->setColumnCount(7);
    m_tree->setHeaderLabels({tr("Name"), tr("Status"), tr("Left Size"), tr("Right Size"),
                             tr("Direction"), tr("Left Modified"), tr("Right Modified")});
    m_tree->setRootIsDecorated(true);
    m_tree->setAlternatingRowColors(true);
    m_tree->setUniformRowHeights(true);
    m_tree->setSortingEnabled(true);
    m_tree->sortByColumn(0, Qt::AscendingOrder);
    m_tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (int i = 1; i <= 6; ++i)
        m_tree->header()->setSectionResizeMode(i, QHeaderView::ResizeToContents);
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
    layout->addWidget(m_tree, 1);

    connect(m_refreshAction, &QAction::triggered, this, [this] {
        if (isBusy())
            abort();
        else
            refresh();
    });
    connect(copyRightAction, &QAction::triggered, this,
            &FolderCompareView::copyToRight);
    connect(copyLeftAction, &QAction::triggered, this,
            &FolderCompareView::copyToLeft);
    connect(deleteLeftAction, &QAction::triggered, this,
            &FolderCompareView::deleteLeft);
    connect(deleteRightAction, &QAction::triggered, this,
            &FolderCompareView::deleteRight);
    connect(m_filterCombo, &QComboBox::currentIndexChanged, this,
            [this](int index) { setResultFilter(index); });
    connect(m_tree, &QTreeWidget::itemDoubleClicked, this,
            &FolderCompareView::onDoubleClicked);
    connect(m_tree, &QTreeWidget::currentItemChanged, this,
            [this](QTreeWidgetItem* current, QTreeWidgetItem*) {
                if (m_restoringSelection || !isVisible() || !current)
                    return;
                const int index = current->data(0, Qt::UserRole).toInt();
                if (index < 0 || index >= m_items.size())
                    return;
                const QString path = m_items.at(index).relativePath;
                if (m_pendingRestore && path != m_savedSelectionPath) {
                    // 视图刚恢复显示时，Qt 激活/焦点恢复可能把当前项改到别的行；
                    // 在用户主动操作树之前，一律还原回切换前的高亮行。
                    QTimer::singleShot(0, this, [this]() {
                        if (isVisible() && m_pendingRestore)
                            restoreSelectionNow();
                    });
                    return;
                }
                m_savedSelectionPath = path;
            });
    connect(m_tree, &QTreeWidget::customContextMenuRequested, this,
            &FolderCompareView::onContextMenu);
    // 监听用户对树控件的主动操作（鼠标按下、按键、滚轮）。
    m_tree->installEventFilter(this);
    m_tree->viewport()->installEventFilter(this);

    m_spinTimer = new QTimer(this);
    m_spinTimer->setInterval(80);
    connect(m_spinTimer, &QTimer::timeout, this, [this] {
        if (!isBusy())
            return;
        m_spinAngle = (m_spinAngle + 30) % 360;
        m_refreshAction->setIcon(scanningIcon(
            32, m_spinAngle, palette().color(QPalette::ButtonText)));
    });

    m_watcher = new QFutureWatcher<QVector<FolderCompareItem>>(this);
    connect(m_watcher, &QFutureWatcher<QVector<FolderCompareItem>>::finished,
            this, &FolderCompareView::onFinished);
}

FolderCompareOptions FolderCompareView::buildOptions() const
{
    Settings& settings = Settings::instance();
    FolderCompareOptions options;
    options.recursive = settings.folderRecursive();
    options.includeHidden = settings.folderIncludeHidden();
    options.compareTimestamps = true;
    options.method = static_cast<CompareMethod>(
        qBound(0, settings.folderCompareMethod(), 6));
    options.filter = FileFilter::fromString(settings.folderFilter(),
                                            !settings.folderIgnoreCase());
    options.excludedDirectories = settings.folderExcludedDirectories();
    options.matchScope = static_cast<MatchScope>(
        qBound(0, settings.folderMatchScope(), 3));
    options.textOptions = settings.diffOptions();

    const FolderExtraOptions extra = settings.folderExtraOptions();
    options.stopAfterFirstDiff = extra.stopAfterFirstDiff;
    options.timestampToleranceSec = extra.timestampToleranceSec;
    options.ignoreReparsePoints = extra.ignoreReparsePoints;
    options.bigFileThresholdMB = extra.bigFileThresholdMB;
    options.threadCount = extra.threadCount;
    options.detectRenames = extra.detectRenames;
    return options;
}

void FolderCompareView::compare(const QString& leftDir, const QString& rightDir)
{
    m_leftRoot = leftDir;
    m_rightRoot = rightDir;
    m_middleRoot.clear();
    m_threeWay = false;
    m_syncOverrides.clear();
    startCompare();
}

void FolderCompareView::compare3(const QString& leftDir, const QString& middleDir,
                                 const QString& rightDir)
{
    m_leftRoot = leftDir;
    m_middleRoot = middleDir;
    m_rightRoot = rightDir;
    m_threeWay = true;
    m_syncOverrides.clear();
    startCompare();
}

void FolderCompareView::refresh()
{
    if (!m_leftRoot.isEmpty() && !m_rightRoot.isEmpty())
        startCompare();
}

bool FolderCompareView::isBusy() const
{
    return m_watcher && m_watcher->isRunning();
}

void FolderCompareView::abort()
{
    if (isBusy()) {
        m_aborted = true;
        emit statusMessage(tr("Stopping comparison..."));
    }
}

void FolderCompareView::setBusyUi(bool busy)
{
    if (busy) {
        m_spinAngle = 0;
        m_spinTimer->start();
        m_refreshAction->setIcon(scanningIcon(
            32, m_spinAngle, palette().color(QPalette::ButtonText)));
        m_refreshAction->setToolTip(tr("Stop comparison"));
        m_refreshAction->setStatusTip(tr("Stop comparison"));
    } else {
        m_spinTimer->stop();
        m_refreshAction->setIcon(UiIcons::icon(UiIcons::Refresh));
        m_refreshAction->setToolTip(tr("Refresh"));
        m_refreshAction->setStatusTip(tr("Rescan and compare the folders again"));
    }
}

void FolderCompareView::startCompare()
{
    if (isBusy()) {
        m_aborted = true;
        m_watcher->waitForFinished();
    }

    m_aborted = false;
    ++m_compareRunId;
    const int runId = m_compareRunId;
    m_incrementalFiles = 0;
    m_items.clear();
    m_dirNodes.clear();
    // 重新比较以磁盘实际内容为准，上一轮的“已同步”标记全部作废。
    m_syncedPaths.clear();
    m_tree->clear();
    m_summary->setFullText(tr("Comparing..."));
    m_progress->setRange(0, 0);
    m_progressAction->setVisible(true);

    if (m_threeWay) {
        m_tree->setColumnCount(8);
        m_tree->setHeaderLabels({tr("Name"), tr("Status"), tr("Left Size"), tr("Right Size"),
                                 tr("Left Modified"), tr("Right Modified"),
                                 tr("Middle Size"), tr("Middle Modified")});
    } else {
        m_tree->setColumnCount(7);
        m_tree->setHeaderLabels({tr("Name"), tr("Status"), tr("Left Size"), tr("Right Size"),
                                 tr("Direction"), tr("Left Modified"), tr("Right Modified")});
    }
    m_tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (int i = 1; i < m_tree->columnCount(); ++i)
        m_tree->header()->setSectionResizeMode(i, QHeaderView::ResizeToContents);

    const QString leftRoot = m_leftRoot;
    const QString rightRoot = m_rightRoot;
    const QString middleRoot = m_middleRoot;
    const bool threeWay = m_threeWay;
    const FolderCompareOptions options = buildOptions();
    if (options.threadCount > 0)
        QThreadPool::globalInstance()->setMaxThreadCount(options.threadCount);
    bool* aborted = &m_aborted;

    // 工作线程通过队列连接把进度与批次抛回 UI 线程；
    // runId 用于丢弃上一轮比较残留的回调。
    const FolderProgressCallback progressCb = [this, runId](int scanned, int total) {
        QMetaObject::invokeMethod(this,
            [this, runId, scanned, total]() { handleProgress(runId, scanned, total); },
            Qt::QueuedConnection);
    };
    const FolderBatchCallback batchCb = [this, runId](
                                            const QVector<FolderCompareItem>& batch) {
        QMetaObject::invokeMethod(this,
            [this, runId, batch]() { appendIncrementalItems(runId, batch); },
            Qt::QueuedConnection);
    };

    m_watcher->setFuture(QtConcurrent::run([=]() {
        if (threeWay) {
            return FolderCompareEngine::compare3(leftRoot, middleRoot, rightRoot,
                                                  options, aborted,
                                                  progressCb, batchCb);
        }
        return FolderCompareEngine::compare(leftRoot, rightRoot, options, aborted,
                                            progressCb, batchCb);
    }));
    setBusyUi(true);
}

void FolderCompareView::onFinished()
{
    m_progressAction->setVisible(false);
    setBusyUi(false);
    if (!m_watcher)
        return;

    m_items = m_watcher->result();
    populateTree();

    int same = 0;
    int different = 0;
    int only = 0;
    int conflicts = 0;
    for (const FolderCompareItem& item : m_items) {
        switch (item.type) {
        case DiffType::Same:      ++same; break;
        case DiffType::Different: ++different; break;
        case DiffType::Conflict:  ++conflicts; break;
        case DiffType::LeftOnly:
        case DiffType::RightOnly:
        case DiffType::MiddleOnly: ++only; break;
        default: break;
        }
    }

    const QString text = tr("%1 items: %2 same, %3 different, %4 one-sided, %5 conflicts")
                             .arg(m_items.size())
                             .arg(same)
                             .arg(different)
                             .arg(only)
                             .arg(conflicts);
    m_summary->setFullText(text);
    emit statusMessage(text);
}

QTreeWidgetItem* FolderCompareView::ensureDirectoryChain(const QString& relativePath)
{
    if (relativePath.isEmpty())
        return nullptr;

    auto it = m_dirNodes.find(relativePath);
    if (it != m_dirNodes.end())
        return it.value();

    const int slash = relativePath.lastIndexOf(QLatin1Char('/'));
    const QString parentPath = slash < 0 ? QString() : relativePath.left(slash);
    QTreeWidgetItem* parent = ensureDirectoryChain(parentPath);

    auto* node = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(m_tree);
    node->setText(0, relativePath.mid(slash + 1));
    node->setData(0, Qt::UserRole, -1);
    m_dirNodes.insert(relativePath, node);
    return node;
}

QTreeWidgetItem* FolderCompareView::appendItemNode(const FolderCompareItem& item)
{
    const QColor differentColor = Theme::color(QStringLiteral("folderDifferent"));
    const QColor leftOnlyColor = Theme::color(QStringLiteral("folderLeftOnly"));
    const QColor rightOnlyColor = Theme::color(QStringLiteral("folderRightOnly"));
    const QColor middleOnlyColor = Theme::color(QStringLiteral("folderMiddleOnly"));
    const QColor conflictColor = Theme::color(QStringLiteral("folderConflict"));

    QTreeWidgetItem* node = nullptr;
    if (item.isDirectory) {
        node = ensureDirectoryChain(item.relativePath);
        if (!node) {
            node = new QTreeWidgetItem(m_tree);
            node->setText(0, item.relativePath);
        }
        // 增量显示期间让目录保持展开，新到达的子条目可直接被看到。
        node->setExpanded(true);
    } else {
        const int slash = item.relativePath.lastIndexOf(QLatin1Char('/'));
        const QString parentPath = slash < 0 ? QString() : item.relativePath.left(slash);
        QTreeWidgetItem* parent = ensureDirectoryChain(parentPath);
        node = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(m_tree);
        node->setText(0, item.relativePath.mid(slash + 1));
    }

    // 增量节点尚未进入最终 m_items，先用 -1 占位；结束后 populateTree 全量重建。
    node->setData(0, Qt::UserRole, -1);
    if (item.isDirectory)
        node->setText(1, tr("Directory"));
    else if (!item.renamedFrom.isEmpty())
        node->setText(1, tr("Renamed: %1").arg(item.renamedFrom));
    else
        node->setText(1, diffTypeName(item.type));
    node->setText(2, formatSize(item.leftSize));
    node->setText(3, formatSize(item.rightSize));
    if (m_threeWay) {
        node->setText(4, formatTime(item.leftTime));
        node->setText(5, formatTime(item.rightTime));
        const QString middleSize = item.middleSize >= 0 ? formatSize(item.middleSize)
                                                        : QStringLiteral("-");
        const QString middleTime = item.middleTime.isValid()
                                       ? formatTime(item.middleTime)
                                       : QStringLiteral("-");
        node->setText(6, middleSize);
        node->setText(7, middleTime);
    } else {
        node->setText(5, formatTime(item.leftTime));
        node->setText(6, formatTime(item.rightTime));

        const SyncDirection direction =
            item.isDirectory ? SyncDirection::None : syncDirectionFor(item);
        node->setIcon(kSyncColumn, syncDirectionIcon(direction));
        QString tip;
        switch (direction) {
        case SyncDirection::LeftToRight: tip = tr("Copy to Right"); break;
        case SyncDirection::RightToLeft: tip = tr("Copy to Left"); break;
        case SyncDirection::Delete:      tip = tr("Delete both sides"); break;
        case SyncDirection::Equal:       tip = tr("Synchronized"); break;
        case SyncDirection::None:        break;
        }
        node->setToolTip(kSyncColumn, tip);
    }

    QColor color;
    switch (item.type) {
    case DiffType::Different: color = differentColor; break;
    case DiffType::LeftOnly:  color = leftOnlyColor; break;
    case DiffType::RightOnly: color = rightOnlyColor; break;
    case DiffType::MiddleOnly: color = middleOnlyColor; break;
    case DiffType::Conflict:  color = conflictColor; break;
    default: break;
    }
    if (color.isValid()) {
        const int columns = m_tree->columnCount();
        for (int c = 1; c < columns; ++c)
            node->setBackground(c, color);
    }
    return node;
}

void FolderCompareView::appendIncrementalItems(int runId,
                                               const QVector<FolderCompareItem>& batch)
{
    // 过期任务（用户已重新比较）或已结束的任务投递的批次直接丢弃。
    if (runId != m_compareRunId || !isBusy())
        return;

    const bool wasSorting = m_tree->isSortingEnabled();
    m_tree->setSortingEnabled(false);
    for (const FolderCompareItem& item : batch) {
        if (!item.isDirectory)
            ++m_incrementalFiles;
        appendItemNode(item);
    }
    m_tree->setSortingEnabled(wasSorting);
    if (wasSorting)
        m_tree->sortItems(0, Qt::AscendingOrder);

    m_summary->setFullText(tr("Comparing... %1 files").arg(m_incrementalFiles));
}

void FolderCompareView::handleProgress(int runId, int scanned, int total)
{
    if (runId != m_compareRunId || !isBusy())
        return;
    if (total > 0) {
        m_progress->setRange(0, total);
        m_progress->setValue(scanned);
    } else {
        // 总量未知（目录扫描阶段）：显示忙碌动画。
        m_progress->setRange(0, 0);
    }
}

void FolderCompareView::populateTree()
{
    const bool wasSorting = m_tree->isSortingEnabled();
    m_tree->setSortingEnabled(false);
    m_tree->clear();
    m_dirNodes.clear();

    for (int i = 0; i < m_items.size(); ++i) {
        QTreeWidgetItem* node = appendItemNode(m_items.at(i));
        node->setData(0, Qt::UserRole, i);
    }

    m_tree->setSortingEnabled(wasSorting);
    if (wasSorting)
        m_tree->sortItems(0, Qt::AscendingOrder);

    applyResultFilter();
    // 目录树默认全部展开，便于直接看到子目录内容。
    m_tree->expandAll();
}

void FolderCompareView::setResultFilter(int filter)
{
    m_resultFilter = qBound(0, filter, 4);
    if (m_filterCombo && m_filterCombo->currentIndex() != m_resultFilter) {
        const QSignalBlocker blocker(m_filterCombo);
        m_filterCombo->setCurrentIndex(m_resultFilter);
    }
    applyResultFilter();
    m_tree->expandAll();
}

void FolderCompareView::setShowSameFiles(bool show)
{
    if (show) {
        if (m_resultFilter != 0)
            setResultFilter(0);
    } else if (m_resultFilter == 0) {
        setResultFilter(1);
    }
}

void FolderCompareView::applyResultFilter()
{
    const auto matches = [this](const FolderCompareItem& item) {
        switch (m_resultFilter) {
        case 1: return item.type != DiffType::Same && item.type != DiffType::None;
        case 2: return item.type == DiffType::LeftOnly;
        case 3: return item.type == DiffType::RightOnly;
        case 4: return item.type == DiffType::Same;
        default: return true;
        }
    };

    std::function<bool(QTreeWidgetItem*)> apply = [&](QTreeWidgetItem* node) -> bool {
        bool anyChildVisible = false;
        for (int i = 0; i < node->childCount(); ++i)
            anyChildVisible = apply(node->child(i)) || anyChildVisible;

        const int index = node->data(0, Qt::UserRole).toInt();
        const FolderCompareItem* item =
            (index >= 0 && index < m_items.size()) ? &m_items.at(index) : nullptr;

        bool visible = true;
        if (m_resultFilter != 0) {
            if (item && !item->isDirectory) {
                // 文件节点只有自身匹配时才显示。
                visible = matches(*item);
            } else {
                // 目录节点只要自身匹配，或任意后代匹配就保留，
                // 否则目录会被隐藏并连带隐藏其下的差异文件。
                visible = anyChildVisible || (item && matches(*item));
            }
        }

        node->setHidden(!visible);
        return visible;
    };

    for (int i = 0; i < m_tree->topLevelItemCount(); ++i)
        apply(m_tree->topLevelItem(i));
}

const FolderCompareItem* FolderCompareView::currentItem() const
{
    const QTreeWidgetItem* node = m_tree->currentItem();
    if (!node)
        return nullptr;
    const int index = node->data(0, Qt::UserRole).toInt();
    if (index < 0 || index >= m_items.size())
        return nullptr;
    return &m_items.at(index);
}

QString FolderCompareView::currentLeftPath() const
{
    const FolderCompareItem* item = currentItem();
    return item ? item->leftPath : QString();
}

QString FolderCompareView::currentRightPath() const
{
    const FolderCompareItem* item = currentItem();
    return item ? item->rightPath : QString();
}

void FolderCompareView::onDoubleClicked(QTreeWidgetItem* item, int column)
{
    Q_UNUSED(column);
    if (!item)
        return;
    const int index = item->data(0, Qt::UserRole).toInt();
    if (index < 0 || index >= m_items.size()) {
        item->setExpanded(!item->isExpanded());
        return;
    }
    const FolderCompareItem& entry = m_items.at(index);
    if (entry.isDirectory) {
        item->setExpanded(!item->isExpanded());
        return;
    }
    // 打开文件比较前记录当前高亮行与滚动位置，关闭后返回本视图时恢复。
    m_savedSelectionPath = entry.relativePath;
    m_savedScrollValue = m_tree->verticalScrollBar()->value();
    m_pendingRestore = false;
    emit openRequested(entry.leftPath, entry.rightPath);
}

QTreeWidgetItem* FolderCompareView::findItemByRelativePath(const QString& relativePath) const
{
    if (!m_tree || relativePath.isEmpty())
        return nullptr;
    for (QTreeWidgetItemIterator it(m_tree); *it; ++it) {
        QTreeWidgetItem* node = *it;
        const int index = node->data(0, Qt::UserRole).toInt();
        if (index >= 0 && index < m_items.size()
            && m_items.at(index).relativePath == relativePath)
            return node;
    }
    return nullptr;
}

bool FolderCompareView::restoreSelectionNow()
{
    if (!m_tree || m_savedSelectionPath.isEmpty())
        return false;
    QTreeWidgetItem* target = findItemByRelativePath(m_savedSelectionPath);
    if (!target || target->isHidden())
        return false;
    for (QTreeWidgetItem* parent = target->parent(); parent; parent = parent->parent()) {
        if (parent->isHidden())
            return false;
        parent->setExpanded(true);
    }
    m_restoringSelection = true;
    bool restored = false;
    if (QItemSelectionModel* selection = m_tree->selectionModel()) {
        const QModelIndex index = m_tree->indexFromItem(target);
        if (index.isValid()) {
            selection->setCurrentIndex(
                index, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
            restored = true;
        }
    }
    if (!restored)
        m_tree->setCurrentItem(target);
    if (m_savedScrollValue >= 0) {
        if (QScrollBar* scrollBar = m_tree->verticalScrollBar())
            scrollBar->setValue(qMin(m_savedScrollValue, scrollBar->maximum()));
    }
    m_restoringSelection = false;
    return true;
}

void FolderCompareView::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    if (m_savedSelectionPath.isEmpty())
        return;
    // 标签切回时 Qt 可能在激活/焦点恢复过程中重置当前项：
    // 先同步恢复一次，再在下一轮事件循环（布局与滚动条范围就绪后）校正一次，
    // 并保持恢复期标记，直到用户主动操作树控件前都以此高亮行为准。
    m_pendingRestore = true;
    restoreSelectionNow();
    QTimer::singleShot(0, this, [this]() {
        if (!isVisible() || !m_pendingRestore)
            return;
        restoreSelectionNow();
    });
}

void FolderCompareView::hideEvent(QHideEvent* event)
{
    // 切换到其他标签（例如打开文件比较视图）前保存当前高亮行与滚动位置，
    // 避免返回时高亮跳到别的行。
    m_pendingRestore = false;
    if (!m_restoringSelection) {
        if (const FolderCompareItem* item = currentItem())
            m_savedSelectionPath = item->relativePath;
        if (m_tree && m_tree->verticalScrollBar())
            m_savedScrollValue = m_tree->verticalScrollBar()->value();
    }
    QWidget::hideEvent(event);
}

bool FolderCompareView::eventFilter(QObject* watched, QEvent* event)
{
    if (m_tree && (watched == m_tree || watched == m_tree->viewport())) {
        switch (event->type()) {
        case QEvent::MouseButtonPress:
        case QEvent::KeyPress:
        case QEvent::Wheel:
            // 用户开始主动操作高亮行：结束恢复期，后续以用户的新选择为准。
            m_pendingRestore = false;
            break;
        default:
            break;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void FolderCompareView::onContextMenu(const QPoint& pos)
{
    QTreeWidgetItem* node = m_tree->itemAt(pos);
    if (node)
        m_tree->setCurrentItem(node);

    // 右键落在方向列的文件行时，弹出同步方向菜单。
    if (node && !m_threeWay && m_tree->indexAt(pos).column() == kSyncColumn) {
        const int index = node->data(0, Qt::UserRole).toInt();
        if (index >= 0 && index < m_items.size() && !m_items.at(index).isDirectory) {
            showSyncMenu(pos, node);
            return;
        }
    }

    QMenu menu(this);
    QAction* openAction = menu.addAction(tr("Open Comparison"));
    menu.addSeparator();
    QAction* copyRightAction = menu.addAction(tr("Copy to Right"));
    QAction* copyLeftAction = menu.addAction(tr("Copy to Left"));
    menu.addSeparator();
    QAction* deleteLeftAction = menu.addAction(tr("Delete Left"));
    QAction* deleteRightAction = menu.addAction(tr("Delete Right"));
    menu.addSeparator();
    QAction* refreshAction = menu.addAction(tr("Refresh"));

    QAction* chosen = menu.exec(m_tree->viewport()->mapToGlobal(pos));
    if (!chosen)
        return;

    if (chosen == openAction) {
        onDoubleClicked(node, 0);
    } else if (chosen == copyRightAction) {
        copyToRight();
    } else if (chosen == copyLeftAction) {
        copyToLeft();
    } else if (chosen == deleteLeftAction) {
        deleteLeft();
    } else if (chosen == deleteRightAction) {
        deleteRight();
    } else if (chosen == refreshAction) {
        refresh();
    }
}

void FolderCompareView::copyToRight()
{
    const FolderCompareItem* item = currentItem();
    if (!item || item->isDirectory || item->leftPath.isEmpty()) {
        emit statusMessage(tr("Select an existing file on the left."));
        return;
    }
    const QString target = QDir(m_rightRoot).filePath(item->relativePath);
    QString error;
    if (!copyPath(item->leftPath, target, &error)) {
        QMessageBox::warning(this, tr("Copy Failed"), error);
        return;
    }
    emit statusMessage(tr("Copied to right: %1").arg(item->relativePath));
    // 不自动重新扫描：仅把该行方向图标换成等号，表示两侧已一致。
    markItemSynchronized(item->relativePath, m_tree->currentItem());
}

void FolderCompareView::copyToLeft()
{
    const FolderCompareItem* item = currentItem();
    if (!item || item->isDirectory || item->rightPath.isEmpty()) {
        emit statusMessage(tr("Select an existing file on the right."));
        return;
    }
    const QString target = QDir(m_leftRoot).filePath(item->relativePath);
    QString error;
    if (!copyPath(item->rightPath, target, &error)) {
        QMessageBox::warning(this, tr("Copy Failed"), error);
        return;
    }
    emit statusMessage(tr("Copied to left: %1").arg(item->relativePath));
    // 不自动重新扫描：仅把该行方向图标换成等号，表示两侧已一致。
    markItemSynchronized(item->relativePath, m_tree->currentItem());
}

void FolderCompareView::deleteLeft()
{
    const FolderCompareItem* item = currentItem();
    if (!item || item->leftPath.isEmpty()) {
        emit statusMessage(tr("Select an existing item on the left."));
        return;
    }
    if (QMessageBox::question(this, tr("Confirm Delete"),
                              tr("Are you sure you want to delete \"%1\" on the left?").arg(item->relativePath))
        != QMessageBox::Yes) {
        return;
    }
    QString error;
    const BackupOptions backup = Settings::instance().backupOptions();
    if (backup.enabled && backup.forFolderCompare && !item->isDirectory) {
        if (!BackupManager::backupFile(item->leftPath, m_leftRoot, backup, &error)) {
            QMessageBox::warning(this, tr("Backup Failed"), error);
            return;
        }
    }
    if (!removePath(item->leftPath, Settings::instance().deleteToTrash(), &error)) {
        QMessageBox::warning(this, tr("Delete Failed"), error);
        return;
    }
    emit statusMessage(tr("Deleted left: %1").arg(item->relativePath));
    refresh();
}

void FolderCompareView::deleteRight()
{
    const FolderCompareItem* item = currentItem();
    if (!item || item->rightPath.isEmpty()) {
        emit statusMessage(tr("Select an existing item on the right."));
        return;
    }
    if (QMessageBox::question(this, tr("Confirm Delete"),
                              tr("Are you sure you want to delete \"%1\" on the right?").arg(item->relativePath))
        != QMessageBox::Yes) {
        return;
    }
    QString error;
    const BackupOptions backup = Settings::instance().backupOptions();
    if (backup.enabled && backup.forFolderCompare && !item->isDirectory) {
        if (!BackupManager::backupFile(item->rightPath, m_rightRoot, backup, &error)) {
            QMessageBox::warning(this, tr("Backup Failed"), error);
            return;
        }
    }
    if (!removePath(item->rightPath, Settings::instance().deleteToTrash(), &error)) {
        QMessageBox::warning(this, tr("Delete Failed"), error);
        return;
    }
    emit statusMessage(tr("Deleted right: %1").arg(item->relativePath));
    refresh();
}

// 缺省同步方向：新的一端指向旧的一端；时间相同时从大指向小。
// 仅存在一侧时从存在的一侧指向缺失的一侧；两侧都无需处理时返回 None。
SyncDirection FolderCompareView::defaultSyncDirection(const FolderCompareItem& item) const
{
    if (item.isDirectory)
        return SyncDirection::None;
    if (item.type == DiffType::Same)
        return SyncDirection::None;
    if (item.type == DiffType::LeftOnly)
        return SyncDirection::LeftToRight;
    if (item.type == DiffType::RightOnly)
        return SyncDirection::RightToLeft;

    if (item.leftTime.isValid() && item.rightTime.isValid()
        && item.leftTime != item.rightTime) {
        return item.leftTime > item.rightTime ? SyncDirection::LeftToRight
                                              : SyncDirection::RightToLeft;
    }
    if (item.leftSize >= 0 && item.rightSize >= 0 && item.leftSize != item.rightSize) {
        return item.leftSize > item.rightSize ? SyncDirection::LeftToRight
                                              : SyncDirection::RightToLeft;
    }
    return SyncDirection::None;
}

SyncDirection FolderCompareView::syncDirectionFor(const FolderCompareItem& item) const
{
    // 已通过同步拷贝变为一致的条目优先显示等号。
    if (m_syncedPaths.contains(item.relativePath))
        return SyncDirection::Equal;
    const auto it = m_syncOverrides.constFind(item.relativePath);
    if (it != m_syncOverrides.constEnd())
        return it.value();
    return defaultSyncDirection(item);
}

QTreeWidgetItem* FolderCompareView::nodeForItemIndex(int index) const
{
    if (index < 0)
        return nullptr;
    QTreeWidgetItemIterator it(m_tree);
    while (*it) {
        if ((*it)->data(0, Qt::UserRole).toInt() == index)
            return *it;
        ++it;
    }
    return nullptr;
}

void FolderCompareView::markItemSynchronized(const QString& relativePath,
                                             QTreeWidgetItem* node)
{
    m_syncedPaths.insert(relativePath);
    // 拷贝动作已落地，残留的手动方向覆盖不再有意义。
    m_syncOverrides.remove(relativePath);
    if (node)
        updateSyncIcon(node);
}

void FolderCompareView::updateSyncIcon(QTreeWidgetItem* node)
{
    if (!node || m_threeWay)
        return;
    const int index = node->data(0, Qt::UserRole).toInt();
    if (index < 0 || index >= m_items.size())
        return;
    const FolderCompareItem& item = m_items.at(index);
    if (item.isDirectory)
        return;

    const SyncDirection direction = syncDirectionFor(item);
    node->setIcon(kSyncColumn, syncDirectionIcon(direction));
    QString tip;
    switch (direction) {
    case SyncDirection::LeftToRight: tip = tr("Copy to Right"); break;
    case SyncDirection::RightToLeft: tip = tr("Copy to Left"); break;
    case SyncDirection::Delete:      tip = tr("Delete both sides"); break;
    case SyncDirection::Equal:       tip = tr("Synchronized"); break;
    case SyncDirection::None:        break;
    }
    node->setToolTip(kSyncColumn, tip);
}

void FolderCompareView::showSyncMenu(const QPoint& pos, QTreeWidgetItem* node)
{
    if (!node || m_threeWay)
        return;
    const int index = node->data(0, Qt::UserRole).toInt();
    if (index < 0 || index >= m_items.size())
        return;
    const FolderCompareItem& item = m_items.at(index);
    if (item.isDirectory)
        return;

    const SyncDirection direction = syncDirectionFor(item);
    const bool hasLeft = !item.leftPath.isEmpty();
    const bool hasRight = !item.rightPath.isEmpty();
    const bool bothSides = hasLeft && hasRight;

    QMenu menu(this);
    QAction* reverseAction = menu.addAction(tr("Reverse"));
    // 只有两侧都存在时才谈得上反转方向；单侧文件只能复制或删除。
    reverseAction->setEnabled(bothSides
                              && (direction == SyncDirection::LeftToRight
                                  || direction == SyncDirection::RightToLeft
                                  || direction == SyncDirection::Delete));
    QAction* deleteAction = menu.addAction(tr("Delete"));
    deleteAction->setEnabled(hasLeft || hasRight);
    menu.addSeparator();
    QAction* doAction = menu.addAction(tr("Do it now!"));
    // 已同步（等号）或无需处理时没有可执行的动作。
    doAction->setEnabled(direction == SyncDirection::LeftToRight
                         || direction == SyncDirection::RightToLeft
                         || direction == SyncDirection::Delete);

    QAction* chosen = menu.exec(m_tree->viewport()->mapToGlobal(pos));
    if (!chosen)
        return;

    const QString key = item.relativePath;
    if (chosen == reverseAction) {
        if (direction == SyncDirection::Delete) {
            // 从“删除”状态恢复为缺省方向。
            m_syncOverrides.remove(key);
            updateSyncIcon(node);
        } else {
            const SyncDirection reversed = direction == SyncDirection::LeftToRight
                                               ? SyncDirection::RightToLeft
                                               : direction == SyncDirection::RightToLeft
                                                     ? SyncDirection::LeftToRight
                                                     : SyncDirection::None;
            if (reversed != SyncDirection::None) {
                m_syncOverrides.insert(key, reversed);
                updateSyncIcon(node);
            }
        }
    } else if (chosen == deleteAction) {
        m_syncOverrides.insert(key, SyncDirection::Delete);
        updateSyncIcon(node);
    } else if (chosen == doAction) {
        executeSyncAction(index);
    }
}

void FolderCompareView::executeSyncAction(int index)
{
    if (index < 0 || index >= m_items.size())
        return;
    const FolderCompareItem item = m_items.at(index);
    if (item.isDirectory)
        return;
    const SyncDirection direction = syncDirectionFor(item);
    // None 无需处理；Equal 表示已经同步过，不再重复执行。
    if (direction == SyncDirection::None || direction == SyncDirection::Equal)
        return;

    const QString relative = item.relativePath;

    if (direction == SyncDirection::Delete) {
        if (QMessageBox::question(
                this, tr("Confirm Delete"),
                tr("Are you sure you want to delete \"%1\" on both sides?").arg(relative))
            != QMessageBox::Yes) {
            return;
        }

        const BackupOptions backup = Settings::instance().backupOptions();
        const bool toTrash = Settings::instance().deleteToTrash();
        const QString paths[2] = {item.leftPath, item.rightPath};
        const QString roots[2] = {m_leftRoot, m_rightRoot};
        for (int i = 0; i < 2; ++i) {
            if (paths[i].isEmpty() || !QFileInfo(paths[i]).exists())
                continue;
            QString error;
            if (backup.enabled && backup.forFolderCompare
                && !BackupManager::backupFile(paths[i], roots[i], backup, &error)) {
                QMessageBox::warning(this, tr("Backup Failed"), error);
                return;
            }
            if (!removePath(paths[i], toTrash, &error)) {
                QMessageBox::warning(this, tr("Delete Failed"), error);
                return;
            }
        }
        m_syncOverrides.remove(relative);
        emit statusMessage(tr("Deleted both sides: %1").arg(relative));
        refresh();
        return;
    }

    QString source;
    QString target;
    if (direction == SyncDirection::LeftToRight) {
        source = item.leftPath.isEmpty() ? QDir(m_leftRoot).filePath(relative)
                                         : item.leftPath;
        target = QDir(m_rightRoot).filePath(relative);
    } else {
        source = item.rightPath.isEmpty() ? QDir(m_rightRoot).filePath(relative)
                                          : item.rightPath;
        target = QDir(m_leftRoot).filePath(relative);
    }

    const QString targetDir = QFileInfo(target).absolutePath();
    if (!QDir().mkpath(targetDir)) {
        QMessageBox::warning(this, tr("Copy Failed"),
                             tr("Cannot create directory: %1").arg(targetDir));
        return;
    }
    QString error;
    if (!copyPath(source, target, &error)) {
        QMessageBox::warning(this, tr("Copy Failed"), error);
        return;
    }
    emit statusMessage(direction == SyncDirection::LeftToRight
                           ? tr("Copied to right: %1").arg(relative)
                           : tr("Copied to left: %1").arg(relative));
    // 拷贝成功后不自动刷新整树，只把该行方向图标换成等号。
    markItemSynchronized(relative, nodeForItemIndex(index));
}

bool FolderCompareView::exportReport(ReportFormat format, const QString& path,
                                     QString* error)
{
    ReportOptions options;
    options.title = tr("DiffScope Folder Comparison Report");
    options.leftRoot = m_leftRoot;
    options.middleRoot = m_middleRoot;
    options.rightRoot = m_rightRoot;

    QVector<CompareItemInfo> info;
    info.reserve(m_items.size());
    for (const FolderCompareItem& item : m_items) {
        CompareItemInfo entry;
        entry.relativePath = item.relativePath;
        entry.type = item.type;
        entry.leftSize = item.leftSize;
        entry.rightSize = item.rightSize;
        entry.leftTime = item.leftTime;
        entry.rightTime = item.rightTime;
        entry.isDirectory = item.isDirectory;
        info.append(entry);
    }
    return ReportWriter::save(path, format, info, options, error);
}

} // namespace qwm
