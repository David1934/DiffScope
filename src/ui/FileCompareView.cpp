// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "FileCompareView.h"

#include "DiffPane.h"
#include "OverviewBar.h"
#include "Theme.h"
#include "UiIcons.h"
#include "core/BackupManager.h"
#include "core/OfficeTextExtractor.h"
#include "core/PluginManager.h"
#include "core/Settings.h"

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPalette>
#include <QProcess>
#include <QRegularExpression>
#include <QScrollBar>
#include <QSplitter>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

namespace qwm {

namespace {

// 导航到屏幕外的差异时，在差异块上方保留的上下文行数。
constexpr int kDiffContextLines = 5;

// 程序化加载/刷新期间临时抑制窗格 textChanged 回写，作用域结束时恢复原状态。
struct EditSuppressGuard
{
    explicit EditSuppressGuard(bool& flag)
        : m_flag(flag)
        , m_previous(flag)
    {
        m_flag = true;
    }
    ~EditSuppressGuard() { m_flag = m_previous; }

    bool& m_flag;
    bool m_previous;
};

// 加载用于文本比较的文档：Office 文档（docx/xlsx/pptx 等）与 PDF 文档仅提取文字内容参与比较；
// 提取出的文档不视为可回写的原始文件，避免保存时覆盖原文档。
bool loadCompareDocument(const QString& path, TextDocument* document, bool* extracted,
                         QString* error)
{
    if (extracted)
        *extracted = false;
    if (OfficeTextExtractor::isOfficeFile(path)) {
        QString text;
        if (!OfficeTextExtractor::extract(path, &text, error))
            return false;
        document->loadFromText(text, QFileInfo(path).absoluteFilePath());
        if (extracted)
            *extracted = true;
        return true;
    }
    return document->load(path, error, Settings::instance().fileEncoding());
}

QStringList replaceRange(const QStringList& lines, int start, int count,
                         const QStringList& replacement)
{
    QStringList out = lines;
    const int s = qBound(0, start, out.size());
    const int c = qBound(0, count, out.size() - s);
    for (int i = 0; i < c; ++i)
        out.removeAt(s);
    for (int i = 0; i < replacement.size(); ++i)
        out.insert(s + i, replacement.at(i));
    return out;
}

} // namespace

FileCompareView::FileCompareView(QWidget* parent)
    : QWidget(parent)
{
    m_options = Settings::instance().diffOptions();
    buildUi();
    applyEditorOptions();
}

void FileCompareView::buildUi()
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    // 顶部路径栏：左右两侧显示当前文件的完整路径（过长时中间省略），
    // 中间图标双击打开“文件比较”对话框并带入当前左右路径。
    auto* headerRow = new QHBoxLayout;
    headerRow->setContentsMargins(4, 2, 4, 2);
    headerRow->setSpacing(4);

    m_leftPathLabel = new QLabel(this);
    m_leftPathLabel->setTextFormat(Qt::PlainText);
    m_leftPathLabel->setFrameShape(QFrame::StyledPanel);
    m_leftPathLabel->setMargin(3);
    m_leftPathLabel->setMinimumWidth(60);
    m_leftPathLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    headerRow->addWidget(m_leftPathLabel, 1);

    m_compareButton = new QToolButton(this);
    m_compareButton->setIcon(UiIcons::icon(UiIcons::OpenFile));
    m_compareButton->setIconSize(QSize(18, 18));
    m_compareButton->setAutoRaise(true);
    m_compareButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
    m_compareButton->setToolTip(
        tr("Double-click to compare other files with the current paths."));
    m_compareButton->setCursor(Qt::PointingHandCursor);
    headerRow->addWidget(m_compareButton, 0, Qt::AlignCenter);

    m_rightPathLabel = new QLabel(this);
    m_rightPathLabel->setTextFormat(Qt::PlainText);
    m_rightPathLabel->setFrameShape(QFrame::StyledPanel);
    m_rightPathLabel->setMargin(3);
    m_rightPathLabel->setMinimumWidth(60);
    m_rightPathLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    headerRow->addWidget(m_rightPathLabel, 1);

    m_leftPathLabel->installEventFilter(this);
    m_rightPathLabel->installEventFilter(this);
    m_compareButton->installEventFilter(this);
    layout->addLayout(headerRow);
    updateHeaderPaths();

    m_filterEdit = new QLineEdit(this);
    m_filterEdit->setClearButtonEnabled(true);
    m_filterEdit->setPlaceholderText(
        tr("Line filter (substring, or le: regular expression)"));
    m_filterEdit->setToolTip(
        tr("Hide lines that do not match. Prefix le: to use a regular expression."));
    layout->addWidget(m_filterEdit);

    auto* row = new QHBoxLayout;
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(0);

    m_splitter = new QSplitter(Qt::Horizontal, this);
    m_splitter->setChildrenCollapsible(false);

    m_leftPane = new DiffPane(m_splitter);
    m_rightPane = new DiffPane(m_splitter);
    m_splitter->addWidget(m_leftPane);
    m_splitter->addWidget(m_rightPane);
    m_splitter->setStretchFactor(0, 1);
    m_splitter->setStretchFactor(1, 1);

    m_overview = new OverviewBar(this);
    row->addWidget(m_splitter, 1);
    row->addWidget(m_overview);
    layout->addLayout(row, 1);

    connect(m_filterEdit, &QLineEdit::textChanged, this, [this](const QString&) {
        applyLineFilter();
    });
    connect(m_leftPane->verticalScrollBar(), &QScrollBar::valueChanged, this,
            [this](int value) {
                if (m_syncing)
                    return;
                m_syncing = true;
                m_rightPane->verticalScrollBar()->setValue(value);
                m_syncing = false;
            });
    connect(m_rightPane->verticalScrollBar(), &QScrollBar::valueChanged, this,
            [this](int value) {
                if (m_syncing)
                    return;
                m_syncing = true;
                m_leftPane->verticalScrollBar()->setValue(value);
                m_syncing = false;
            });

    // 滚动或可视区域变化时同步右侧分布条的黄色视口位置条。
    connect(m_leftPane->verticalScrollBar(), &QScrollBar::valueChanged, this,
            [this](int) { updateOverviewViewport(); });
    connect(m_leftPane->verticalScrollBar(), &QScrollBar::rangeChanged, this,
            [this](int, int) { updateOverviewViewport(); });
    connect(m_rightPane->verticalScrollBar(), &QScrollBar::valueChanged, this,
            [this](int) { updateOverviewViewport(); });
    connect(m_rightPane->verticalScrollBar(), &QScrollBar::rangeChanged, this,
            [this](int, int) { updateOverviewViewport(); });
    m_leftPane->viewport()->installEventFilter(this);
    m_rightPane->viewport()->installEventFilter(this);

    // 光标移动时更新“当前差异块”（光标不在差异块内则清除高亮）。
    const auto followCursor = [this](DiffPane* pane) {
        return [this, pane]() {
            if (m_syncing)
                return;
            const int line = pane->textCursor().blockNumber();
            const int index = blockIndexForDisplayLine(line);
            const int target = (index >= 0 && !m_blocks.at(index).equal) ? index : -1;
            if (target == m_currentDiffIndex)
                return;
            m_currentDiffIndex = target;
            updateHighlightSelections();
        };
    };
    connect(m_leftPane, &QPlainTextEdit::cursorPositionChanged, this,
            followCursor(m_leftPane));
    connect(m_rightPane, &QPlainTextEdit::cursorPositionChanged, this,
            followCursor(m_rightPane));

    // 允许用户直接编辑：把窗格文本回写到行模型并重新计算差异。
    connect(m_leftPane, &QPlainTextEdit::textChanged, this,
            [this]() { onPaneTextChanged(true); });
    connect(m_rightPane, &QPlainTextEdit::textChanged, this,
            [this]() { onPaneTextChanged(false); });
}

bool FileCompareView::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_compareButton && event->type() == QEvent::MouseButtonDblClick) {
        const auto* mouseEvent = static_cast<QMouseEvent*>(event);
        if (mouseEvent->button() == Qt::LeftButton) {
            emit compareFilesRequested(m_leftDoc.path(), m_rightDoc.path());
            return true;
        }
    } else if (event->type() == QEvent::Resize
               && (watched == m_leftPathLabel || watched == m_rightPathLabel)) {
        auto* label = static_cast<QLabel*>(watched);
        updatePathLabelElision(label, label == m_leftPathLabel ? m_leftPathText
                                                               : m_rightPathText);
    } else if (event->type() == QEvent::Resize
               && ((m_leftPane && watched == m_leftPane->viewport())
                   || (m_rightPane && watched == m_rightPane->viewport()))) {
        updateOverviewViewport();
    }
    return QWidget::eventFilter(watched, event);
}

void FileCompareView::updateHeaderPaths()
{
    m_leftPathText = m_leftDoc.path();
    m_rightPathText = m_rightDoc.path();
    if (m_leftPathLabel) {
        const QString tip = m_leftPathText.isEmpty() ? tr("(Empty)") : m_leftPathText;
        m_leftPathLabel->setToolTip(tip);
        updatePathLabelElision(m_leftPathLabel, m_leftPathText);
    }
    if (m_rightPathLabel) {
        const QString tip = m_rightPathText.isEmpty() ? tr("(Empty)") : m_rightPathText;
        m_rightPathLabel->setToolTip(tip);
        updatePathLabelElision(m_rightPathLabel, m_rightPathText);
    }
}

void FileCompareView::updatePathLabelElision(QLabel* label, const QString& fullText)
{
    if (!label)
        return;
    const QString text = fullText.isEmpty() ? tr("(Empty)") : fullText;
    const int available = qMax(0, label->width() - 10);
    label->setText(label->fontMetrics().elidedText(text, Qt::ElideMiddle, available));
}

void FileCompareView::applyEditorOptions()
{
    // setEditorOptions 可能触发语法高亮 rehighlight()，产生非用户编辑的 textChanged。
    EditSuppressGuard suppress(m_editSuppressed);
    const EditorOptions options = Settings::instance().editorOptions();
    m_leftPane->setEditorOptions(options);
    m_rightPane->setEditorOptions(options);
}

bool FileCompareView::openFiles(const QString& leftPath, const QString& rightPath,
                                QString* error)
{
    TextDocument leftDoc;
    bool leftExtracted = false;
    if (!loadCompareDocument(leftPath, &leftDoc, &leftExtracted, error))
        return false;
    TextDocument rightDoc;
    bool rightExtracted = false;
    if (!loadCompareDocument(rightPath, &rightDoc, &rightExtracted, error))
        return false;
    if (leftDoc.isBinary() || rightDoc.isBinary()) {
        if (error)
            *error = tr("Open binary files with the \"Binary Comparison\" feature.");
        return false;
    }

    // 加载期间（含 setLanguageForFile 触发的高亮重排）不得回写行模型。
    EditSuppressGuard suppress(m_editSuppressed);

    m_leftDoc = leftDoc;
    m_rightDoc = rightDoc;
    m_leftLines = leftDoc.plainLines();
    m_rightLines = rightDoc.plainLines();
    // Office/PDF 文档仅展示提取出的文字内容，不把原文件当作可保存的文本文件。
    m_leftIsFile = !leftExtracted;
    m_rightIsFile = !rightExtracted;
    m_leftModified = false;
    m_rightModified = false;
    m_currentDiffIndex = -1;
    updateHeaderPaths();

    m_leftPane->setLanguageForFile(leftExtracted ? QString() : leftPath);
    m_rightPane->setLanguageForFile(rightExtracted ? QString() : rightPath);
    m_bookmarks.clear();
    updatePanesFromModel(true);
    refresh();
    setupWatcher();
    emit modifiedChanged(false);
    return true;
}

bool FileCompareView::openSingleFile(const QString& path, bool leftSide,
                                     QString* error)
{
    TextDocument document;
    bool extracted = false;
    if (!loadCompareDocument(path, &document, &extracted, error))
        return false;
    if (document.isBinary()) {
        if (error)
            *error = tr("Open binary files with the \"Binary Comparison\" feature.");
        return false;
    }

    EditSuppressGuard suppress(m_editSuppressed);

    const QStringList lines = document.plainLines();
    if (leftSide) {
        m_leftDoc = document;
        m_leftLines = lines;
        m_leftIsFile = !extracted;
        m_leftModified = false;
        m_leftPane->setLanguageForFile(extracted ? QString() : path);

        m_rightDoc = TextDocument();
        m_rightLines.clear();
        m_rightIsFile = false;
        m_rightModified = false;
        m_rightPane->setLanguageForFile(QString());
    } else {
        m_rightDoc = document;
        m_rightLines = lines;
        m_rightIsFile = !extracted;
        m_rightModified = false;
        m_rightPane->setLanguageForFile(extracted ? QString() : path);

        m_leftDoc = TextDocument();
        m_leftLines.clear();
        m_leftIsFile = false;
        m_leftModified = false;
        m_leftPane->setLanguageForFile(QString());
    }

    m_currentDiffIndex = -1;
    updateHeaderPaths();
    m_bookmarks.clear();
    updatePanesFromModel(true);
    refresh();
    setupWatcher();
    emit modifiedChanged(false);
    return true;
}

bool FileCompareView::setTexts(const QString& leftText, const QString& rightText,
                               const QString& leftName, const QString& rightName)
{
    EditSuppressGuard suppress(m_editSuppressed);
    m_leftDoc.loadFromText(leftText, leftName);
    m_rightDoc.loadFromText(rightText, rightName);
    m_leftLines = m_leftDoc.plainLines();
    m_rightLines = m_rightDoc.plainLines();
    m_leftIsFile = false;
    m_rightIsFile = false;
    m_leftModified = false;
    m_rightModified = false;
    m_currentDiffIndex = -1;
    updateHeaderPaths();

    m_leftPane->setLanguageForFile(leftName);
    m_rightPane->setLanguageForFile(rightName);
    m_bookmarks.clear();
    updatePanesFromModel(true);
    refresh();
    setupWatcher();
    emit modifiedChanged(false);
    return true;
}

QString FileCompareView::leftName() const
{
    const QString path = m_leftDoc.path();
    return path.isEmpty() ? QStringLiteral("<untitled>") : m_leftDoc.displayName();
}

QString FileCompareView::rightName() const
{
    const QString path = m_rightDoc.path();
    return path.isEmpty() ? QStringLiteral("<untitled>") : m_rightDoc.displayName();
}

void FileCompareView::setDiffOptions(const DiffEngine::Options& options)
{
    m_options = options;
    refresh();
}

void FileCompareView::applyEditorOptionsFromSettings()
{
    applyEditorOptions();
    updateHighlights();
}

void FileCompareView::updatePanesFromModel(bool resetText)
{
    const int leftScroll = m_leftPane->firstVisibleLine();
    const int rightScroll = m_rightPane->firstVisibleLine();

    updateHighlights(resetText);

    m_syncing = true;
    m_leftPane->scrollToLine(leftScroll);
    m_rightPane->scrollToLine(rightScroll);
    m_syncing = false;
}

QStringList FileCompareView::diffInputLines(bool leftSide) const
{
    const QStringList& lines = leftSide ? m_leftLines : m_rightLines;
    const QString& path = leftSide ? m_leftDoc.path() : m_rightDoc.path();
    QStringList result = PluginManager::instance().applyPlugins(lines, path);

    // 替换过滤器：比较前对每行做正则替换（不影响编辑器内容）。
    const QStringList filters = Settings::instance().replaceFilters();
    if (!filters.isEmpty()) {
        QVector<QRegularExpression> expressions;
        expressions.reserve(filters.size());
        for (const QString& pattern : filters) {
            const QRegularExpression expression(pattern);
            if (expression.isValid())
                expressions.append(expression);
        }
        if (!expressions.isEmpty()) {
            for (QString& line : result) {
                for (const QRegularExpression& expression : expressions)
                    line.replace(expression, QString());
            }
        }
    }
    return result;
}

void FileCompareView::refresh()
{
    ++m_viewAnchorGeneration;
    m_currentDiffIndex = -1;
    updateHighlights();

    applyLineFilter();
    updateBookmarks();

    const int count = DiffEngine::diffBlockCount(m_blocks);
    if (count == 0) {
        emit statusMessage(tr("%1 ↔ %2: file contents are identical")
                               .arg(leftName(), rightName()));
    } else {
        emit statusMessage(tr("%1 ↔ %2: %3 differences")
                               .arg(leftName(), rightName())
                               .arg(count));
    }
}

void FileCompareView::showComparisonResult()
{
    // 延后到事件循环：确保视图已显示并完成布局，定位首个差异时的滚动才可靠。
    QTimer::singleShot(0, this, [this]() {
        if (diffCount() == 0) {
            QMessageBox::information(this, tr("Compare Files"),
                                     tr("%1 ↔ %2: file contents are identical")
                                         .arg(leftName(), rightName()));
            return;
        }
        goToFirstDiff();
    });
}

void FileCompareView::rebuildDisplayModel()
{
    m_leftDisplayLines.clear();
    m_rightDisplayLines.clear();
    m_leftDisplayNumbers.clear();
    m_rightDisplayNumbers.clear();
    m_blockDisplayStart.clear();
    m_displayBlocks.clear();

    int row = 0;
    m_blockDisplayStart.reserve(m_blocks.size());
    m_displayBlocks.reserve(m_blocks.size());

    for (const DiffBlock& block : m_blocks) {
        const int rows = qMax(block.leftCount, block.rightCount);
        m_blockDisplayStart.append(row);

        for (int i = 0; i < rows; ++i) {
            if (i < block.leftCount) {
                const int real = block.leftStart + i;
                m_leftDisplayLines.append(real >= 0 && real < m_leftLines.size()
                                              ? m_leftLines.at(real)
                                              : QString());
                m_leftDisplayNumbers.append(real);
            } else {
                m_leftDisplayLines.append(QString());
                m_leftDisplayNumbers.append(-1);
            }
            if (i < block.rightCount) {
                const int real = block.rightStart + i;
                m_rightDisplayLines.append(real >= 0 && real < m_rightLines.size()
                                               ? m_rightLines.at(real)
                                               : QString());
                m_rightDisplayNumbers.append(real);
            } else {
                m_rightDisplayLines.append(QString());
                m_rightDisplayNumbers.append(-1);
            }
        }

        // 概览条使用显示坐标；非等块保持原始左/右行数以便区分单侧差异。
        DiffBlock display = block;
        display.leftStart = row;
        display.rightStart = row;
        m_displayBlocks.append(display);
        row += rows;
    }

    // 两侧显示行数必须一致，否则滚动同步会错位。
    const int total = qMax(int(m_leftDisplayLines.size()),
                           int(m_rightDisplayLines.size()));
    while (m_leftDisplayLines.size() < total) {
        m_leftDisplayLines.append(QString());
        m_leftDisplayNumbers.append(-1);
    }
    while (m_rightDisplayLines.size() < total) {
        m_rightDisplayLines.append(QString());
        m_rightDisplayNumbers.append(-1);
    }
}

void FileCompareView::applyDisplayModel(bool force)
{
    const bool leftChanged = force || m_leftDisplayLines != m_shownLeftDisplay
                             || m_leftDisplayNumbers != m_shownLeftNumbers;
    const bool rightChanged = force || m_rightDisplayLines != m_shownRightDisplay
                              || m_rightDisplayNumbers != m_shownRightNumbers;
    if (!leftChanged && !rightChanged)
        return;

    const int leftScroll = m_leftPane->firstVisibleLine();
    const int rightScroll = m_rightPane->firstVisibleLine();
    const QTextCursor leftTextCursor = m_leftPane->textCursor();
    const QTextCursor rightTextCursor = m_rightPane->textCursor();
    const int leftCursor = leftTextCursor.blockNumber();
    const int rightCursor = rightTextCursor.blockNumber();
    const int leftColumn = leftTextCursor.positionInBlock();
    const int rightColumn = rightTextCursor.positionInBlock();

    // 重建文本会触发 cursorPositionChanged，先抑制以免“当前行”被重置。
    bool leftReset = false;
    bool rightReset = false;
    m_syncing = true;
    if (leftChanged) {
        // 用户正在编辑该侧时，窗格文本可能已经与新的显示模型一致：
        // 此时只刷新行号映射，不重建文本，保留光标与撤销历史。
        if (!force && m_leftPane->textLines() == m_leftDisplayLines) {
            if (m_leftDisplayNumbers != m_shownLeftNumbers)
                m_leftPane->setRealLineNumbers(m_leftDisplayNumbers);
            m_shownLeftDisplay = m_leftDisplayLines;
            m_shownLeftNumbers = m_leftDisplayNumbers;
        } else {
            m_leftPane->setDisplayLines(m_leftDisplayLines, m_leftDisplayNumbers);
            m_shownLeftDisplay = m_leftDisplayLines;
            m_shownLeftNumbers = m_leftDisplayNumbers;
            leftReset = true;
        }
    }
    if (rightChanged) {
        if (!force && m_rightPane->textLines() == m_rightDisplayLines) {
            if (m_rightDisplayNumbers != m_shownRightNumbers)
                m_rightPane->setRealLineNumbers(m_rightDisplayNumbers);
            m_shownRightDisplay = m_rightDisplayLines;
            m_shownRightNumbers = m_rightDisplayNumbers;
        } else {
            m_rightPane->setDisplayLines(m_rightDisplayLines, m_rightDisplayNumbers);
            m_shownRightDisplay = m_rightDisplayLines;
            m_shownRightNumbers = m_rightDisplayNumbers;
            rightReset = true;
        }
    }

    const int rows = qMax(1, int(m_leftDisplayLines.size()));
    const auto restoreCursor = [rows](DiffPane* pane, int block, int column) {
        const QTextBlock textBlock =
            pane->document()->findBlockByNumber(qBound(0, block, rows - 1));
        if (!textBlock.isValid())
            return;
        QTextCursor cursor(textBlock);
        cursor.setPosition(textBlock.position()
                           + qBound(0, column, qMax(0, textBlock.length() - 1)));
        pane->setTextCursor(cursor);
    };
    if (leftReset) {
        m_leftPane->scrollToLine(qBound(0, leftScroll, rows - 1));
        restoreCursor(m_leftPane, leftCursor, leftColumn);
    }
    if (rightReset) {
        m_rightPane->scrollToLine(qBound(0, rightScroll, rows - 1));
        restoreCursor(m_rightPane, rightCursor, rightColumn);
    }
    m_syncing = false;
}

void FileCompareView::updateHighlights(bool forceDisplayReset)
{
    m_blocks = DiffEngine::diffLines(diffInputLines(true), diffInputLines(false), m_options);
    rebuildDisplayModel();
    applyDisplayModel(forceDisplayReset);
    if (m_overview) {
        const int totalLines = qMax(1, int(m_leftDisplayLines.size()));
        m_overview->setBlocks(m_displayBlocks, totalLines);
    }
    updateOverviewViewport();
    updateHighlightSelections();
}

void FileCompareView::updateOverviewViewport()
{
    if (!m_overview || !m_leftPane)
        return;
    const int total = qMax(1, int(m_leftDisplayLines.size()));
    const int lineHeight = qMax(1, m_leftPane->fontMetrics().lineSpacing());
    const int visible = qBound(1, m_leftPane->viewport()->height() / lineHeight, total);
    const int top = qBound(0, m_leftPane->firstVisibleLine(), qMax(0, total - 1));
    m_overview->setViewport(top, visible);
}

void FileCompareView::updateHighlightSelections()
{
    const QColor removedBg = Theme::color(QStringLiteral("diffRemoved"));
    const QColor addedBg = Theme::color(QStringLiteral("diffAdded"));
    const QColor changedBg = Theme::color(QStringLiteral("diffModified"));
    const QColor movedBg = Theme::color(QStringLiteral("moved"));
    const QColor fillerBg = Theme::color(QStringLiteral("diffFiller"));
    // 行内差异：左侧删除字符使用主题里的纯黄色，黑字更易辨识；
    // 右侧新增字符在主题绿色基础上提高饱和度并略微加深，使其比背景行更醒目。
    const auto emphasize = [](QColor color) {
        color = color.toHsv();
        color.setHsv(color.hue(),
                     qMin(255, color.saturation() + 80),
                     qMax(0, color.value() - 25));
        return color;
    };
    const QColor inlineLeft = Theme::color(QStringLiteral("inlineDiff"));
    const QColor inlineRight = emphasize(Theme::color(QStringLiteral("diffAdded")));

    QVector<DiffLineHighlight> leftHighlights;
    QVector<DiffLineHighlight> rightHighlights;
    m_leftPane->clearInlineHighlights();
    m_rightPane->clearInlineHighlights();

    const bool ignoreWhitespace = m_options.whitespace != DiffEngine::Whitespace::Compare;

    // 当前差异块整体使用更醒目的底色，便于定位。
    const QColor currentBg = Theme::color(QStringLiteral("diffCurrent"));

    for (int index = 0; index < m_blocks.size(); ++index) {
        const DiffBlock& block = m_blocks.at(index);
        if (block.equal)
            continue;

        const int start = (index < m_blockDisplayStart.size())
                              ? m_blockDisplayStart.at(index) : 0;
        const int rows = qMax(block.leftCount, block.rightCount);
        const bool current = (index == m_currentDiffIndex);

        if (block.leftCount > 0) {
            DiffLineHighlight h;
            h.startLine = start;
            h.lineCount = block.leftCount;
            h.background = current ? currentBg
                                   : block.moved ? movedBg
                                                 : (block.isLeftOnly() ? removedBg : changedBg);
            leftHighlights.append(h);
        }
        if (block.leftCount < rows) {
            DiffLineHighlight h;
            h.startLine = start + block.leftCount;
            h.lineCount = rows - block.leftCount;
            h.background = fillerBg;
            leftHighlights.append(h);
        }
        if (block.rightCount > 0) {
            DiffLineHighlight h;
            h.startLine = start;
            h.lineCount = block.rightCount;
            h.background = current ? currentBg
                                   : block.moved ? movedBg
                                                 : (block.isRightOnly() ? addedBg : changedBg);
            rightHighlights.append(h);
        }
        if (block.rightCount < rows) {
            DiffLineHighlight h;
            h.startLine = start + block.rightCount;
            h.lineCount = rows - block.rightCount;
            h.background = fillerBg;
            rightHighlights.append(h);
        }

        // 词级比较：逐行配对，支持多行修改块（左右各取相同行数）。
        if (block.isChange() && m_options.wordLevel) {
            const int pairs = qMin(block.leftCount, block.rightCount);
            for (int i = 0; i < pairs; ++i) {
                const int leftLine = block.leftStart + i;
                const int rightLine = block.rightStart + i;
                if (leftLine < 0 || rightLine < 0
                    || leftLine >= m_leftLines.size() || rightLine >= m_rightLines.size()) {
                    break;
                }
                const IntralineDiff intraline =
                    DiffEngine::diffWords(m_leftLines.at(leftLine), m_rightLines.at(rightLine),
                                          m_options.ignoreCase, ignoreWhitespace,
                                          m_options.charLevel);
                if (!intraline.leftSpans.isEmpty())
                    m_leftPane->addInlineHighlight(start + i, intraline.leftSpans, inlineLeft);
                if (!intraline.rightSpans.isEmpty())
                    m_rightPane->addInlineHighlight(start + i, intraline.rightSpans, inlineRight);
            }
        }
    }

    m_leftPane->setLineHighlights(leftHighlights);
    m_rightPane->setLineHighlights(rightHighlights);
    if (m_overview)
        m_overview->setCurrentBlock(m_currentDiffIndex);
}

int FileCompareView::blockIndexForDisplayLine(int displayLine) const
{
    for (int index = 0; index < m_blocks.size(); ++index) {
        const int start = index < m_blockDisplayStart.size()
                              ? m_blockDisplayStart.at(index) : 0;
        const int rows = qMax(m_blocks.at(index).leftCount, m_blocks.at(index).rightCount);
        if (displayLine >= start && displayLine < start + rows)
            return index;
        if (start > displayLine)
            break;
    }
    return -1;
}

int FileCompareView::targetDiffBlock(DiffPane* pane) const
{
    // 1) 光标正位于某个差异块内时，直接操作该块。
    const int atCursor = blockIndexForDisplayLine(pane->textCursor().blockNumber());
    if (atCursor >= 0 && !m_blocks.at(atCursor).equal)
        return atCursor;

    // 2) 光标在相同行上时，沿用最近一次导航/点击确定的当前差异块。
    if (m_currentDiffIndex >= 0 && m_currentDiffIndex < m_blocks.size()
        && !m_blocks.at(m_currentDiffIndex).equal) {
        return m_currentDiffIndex;
    }

    // 3) 尚无当前差异块（例如刚打开文件）：回退到第一个差异块，
    //    与 WinMerge 的 Current Difference 行为保持一致。
    return DiffEngine::firstDiffBlock(m_blocks);
}

int FileCompareView::displayLineForRealLine(int realLine) const
{
    if (realLine < 0)
        return -1;
    const int index = int(m_leftDisplayNumbers.indexOf(realLine));
    return index;
}

int FileCompareView::realLineForDisplayLine(int displayLine, bool leftSide) const
{
    const QVector<int>& numbers = leftSide ? m_leftDisplayNumbers : m_rightDisplayNumbers;
    if (displayLine < 0 || displayLine >= numbers.size())
        return -1;
    return numbers.at(displayLine);
}

int FileCompareView::realInsertIndexForDisplayLine(int displayLine, bool leftSide) const
{
    const QVector<int>& numbers = leftSide ? m_leftDisplayNumbers : m_rightDisplayNumbers;
    const int limit = qBound(0, displayLine, int(numbers.size()));
    int real = 0;
    for (int i = 0; i < limit; ++i) {
        if (numbers.at(i) >= 0)
            ++real;
    }
    return real;
}


int FileCompareView::diffCount() const
{
    return DiffEngine::diffBlockCount(m_blocks);
}

void FileCompareView::navigateToBlock(int blockIndex)
{
    if (blockIndex < 0 || blockIndex >= m_blocks.size())
        return;
    ++m_viewAnchorGeneration;

    const DiffBlock& block = m_blocks.at(blockIndex);
    m_currentDiffIndex = blockIndex;
    const int display = blockIndex < m_blockDisplayStart.size()
                            ? m_blockDisplayStart.at(blockIndex) : 0;
    const int rows = qMax(block.leftCount, block.rightCount);

    // 差异块已完整显示在当前视口内时不滚动，只切换高亮，避免视图跳动。
    const bool fullyVisible =
        rows > 0 && m_leftPane->isLineVisible(display)
        && m_leftPane->isLineVisible(display + rows - 1);
    if (!fullyVisible) {
        // 向上保留若干行上下文，便于定位当前差异。
        const int target = qMax(0, display - kDiffContextLines);
        m_syncing = true;
        m_leftPane->scrollToLine(target);
        m_rightPane->scrollToLine(target);
        m_syncing = false;
    }

    const int currentLine = qMax(0, display);
    const QTextBlock textBlock =
        m_leftPane->document()->findBlockByNumber(currentLine);
    m_syncing = true;
    if (textBlock.isValid())
        m_leftPane->setTextCursor(QTextCursor(textBlock));
    m_syncing = false;
    updateHighlightSelections();
    m_leftPane->setFocus();

    emit statusMessage(tr("Difference %1 / %2 (left line %3)")
                           .arg(blockIndex + 1)
                           .arg(m_blocks.size())
                           .arg(block.leftCount > 0 ? block.leftStart + 1
                                                    : block.rightStart + 1));
}

void FileCompareView::goToNextDiff()
{
    if (m_blocks.isEmpty() || diffCount() == 0) {
        emit statusMessage(tr("No differences."));
        return;
    }
    // 到最后一个差异后不再绕回第一个。
    for (int i = m_currentDiffIndex + 1; i < m_blocks.size(); ++i) {
        if (!m_blocks.at(i).equal) {
            navigateToBlock(i);
            return;
        }
    }
    emit statusMessage(tr("Already at the last difference."));
}

void FileCompareView::goToPreviousDiff()
{
    if (m_blocks.isEmpty() || diffCount() == 0) {
        emit statusMessage(tr("No differences."));
        return;
    }
    // 尚未定位时从末尾开始；到第一个差异后不再绕回最后一个。
    const int start = m_currentDiffIndex < 0 ? int(m_blocks.size()) - 1
                                             : m_currentDiffIndex - 1;
    for (int i = start; i >= 0; --i) {
        if (!m_blocks.at(i).equal) {
            navigateToBlock(i);
            return;
        }
    }
    emit statusMessage(tr("Already at the first difference."));
}

void FileCompareView::goToFirstDiff()
{
    const int index = DiffEngine::firstDiffBlock(m_blocks);
    if (index < 0)
        emit statusMessage(tr("No differences."));
    else
        navigateToBlock(index);
}

void FileCompareView::goToLastDiff()
{
    const int index = DiffEngine::lastDiffBlock(m_blocks);
    if (index < 0)
        emit statusMessage(tr("No differences."));
    else
        navigateToBlock(index);
}

void FileCompareView::copyLeftToRight()
{
    copyDiffBlock(true);
}

void FileCompareView::copyRightToLeft()
{
    copyDiffBlock(false);
}

int FileCompareView::copyDiffBlock(bool leftToRight)
{
    // 光标不在差异块时回退到当前/第一个差异块，避免按钮看似“没有反应”。
    const int index = targetDiffBlock(leftToRight ? m_leftPane : m_rightPane);
    if (index < 0) {
        emit statusMessage(tr("There are no differences to copy."));
        return -1;
    }
    // 先把视图定位到目标差异块，复制后用户能直接看到变化。
    navigateToBlock(index);
    // applyEdit() 会重建差异块列表，目标块的信息必须在修改行模型前取出。
    const DiffBlock& block = m_blocks.at(index);
    const int sourceStart = leftToRight ? block.leftStart : block.rightStart;
    const int sourceCount = leftToRight ? block.leftCount : block.rightCount;
    const QStringList source = (leftToRight ? m_leftLines : m_rightLines)
                                   .mid(sourceStart, sourceCount);

    if (leftToRight) {
        m_rightLines = replaceRange(m_rightLines, block.rightStart, block.rightCount,
                                    source);
        m_rightModified = true;
    } else {
        m_leftLines = replaceRange(m_leftLines, block.leftStart, block.leftCount,
                                   source);
        m_leftModified = true;
    }
    applyEdit(!leftToRight);
    emit statusMessage(leftToRight
                           ? tr("Copied %1 lines from left to right.").arg(source.size())
                           : tr("Copied %1 lines from right to left.").arg(source.size()));
    return sourceStart + sourceCount;
}

void FileCompareView::copyLeftToRightAndAdvance()
{
    const int sourceEnd = copyDiffBlock(true);
    if (sourceEnd >= 0)
        advanceAfterCopy(sourceEnd, true);
}

void FileCompareView::copyRightToLeftAndAdvance()
{
    const int sourceEnd = copyDiffBlock(false);
    if (sourceEnd >= 0)
        advanceAfterCopy(sourceEnd, false);
}

void FileCompareView::advanceAfterCopy(int sourceEnd, bool leftSide)
{
    // 复制后差异会重新计算，被复制的块已成为相同行，块索引随之变化；
    // 源文档（未被修改的一侧）的行号保持不变，据此查找其后的第一个差异块。
    for (int index = 0; index < m_blocks.size(); ++index) {
        const DiffBlock& block = m_blocks.at(index);
        if (block.equal)
            continue;
        const int start = leftSide ? block.leftStart : block.rightStart;
        if (start >= sourceEnd) {
            navigateToBlock(index);
            return;
        }
    }
    emit statusMessage(diffCount() == 0
                           ? tr("%1 ↔ %2: file contents are identical")
                                 .arg(leftName(), rightName())
                           : tr("Already at the last difference."));
}

QStringList FileCompareView::selectedLines(DiffPane* pane) const
{
    const QTextCursor cursor = pane->textCursor();
    if (!cursor.hasSelection())
        return QStringList();

    QTextDocument* doc = pane->document();
    const QTextBlock startBlock = doc->findBlock(cursor.selectionStart());
    QTextBlock endBlock = doc->findBlock(cursor.selectionEnd());
    if (endBlock.isValid() && cursor.selectionEnd() == endBlock.position()
        && endBlock.blockNumber() > startBlock.blockNumber()) {
        endBlock = endBlock.previous();
    }
    if (!startBlock.isValid() || !endBlock.isValid())
        return QStringList();

    const QStringList realLines = pane == m_leftPane ? m_leftLines : m_rightLines;
    const QVector<int>& numbers = pane == m_leftPane ? m_leftDisplayNumbers
                                                     : m_rightDisplayNumbers;
    const int start = startBlock.blockNumber();
    const int count = endBlock.blockNumber() - start + 1;

    QStringList result;
    for (int i = start; i < start + count; ++i) {
        if (i < 0 || i >= numbers.size())
            continue;
        const int real = numbers.at(i);
        if (real >= 0 && real < realLines.size())
            result.append(realLines.at(real));
    }
    return result;
}

void FileCompareView::copyLeftSelectionToRight()
{
    const QStringList selection = selectedLines(m_leftPane);
    if (selection.isEmpty()) {
        emit statusMessage(tr("Select the lines to copy on the left first."));
        return;
    }

    const int line = m_rightPane->textCursor().blockNumber();
    const int index = blockIndexForDisplayLine(line);
    if (index >= 0 && !m_blocks.at(index).equal) {
        const DiffBlock& block = m_blocks.at(index);
        m_rightLines = replaceRange(m_rightLines, block.rightStart, block.rightCount,
                                    selection);
    } else {
        const int insertAt = realInsertIndexForDisplayLine(line, false);
        for (int i = 0; i < selection.size(); ++i)
            m_rightLines.insert(insertAt + i, selection.at(i));
    }
    m_rightModified = true;
    applyEdit(false);
    emit statusMessage(tr("Copied %1 selected lines from left to right.").arg(selection.size()));
}

void FileCompareView::copyRightSelectionToLeft()
{
    const QStringList selection = selectedLines(m_rightPane);
    if (selection.isEmpty()) {
        emit statusMessage(tr("Select the lines to copy on the right first."));
        return;
    }

    const int line = m_leftPane->textCursor().blockNumber();
    const int index = blockIndexForDisplayLine(line);
    if (index >= 0 && !m_blocks.at(index).equal) {
        const DiffBlock& block = m_blocks.at(index);
        m_leftLines = replaceRange(m_leftLines, block.leftStart, block.leftCount,
                                   selection);
    } else {
        const int insertAt = realInsertIndexForDisplayLine(line, true);
        for (int i = 0; i < selection.size(); ++i)
            m_leftLines.insert(insertAt + i, selection.at(i));
    }
    m_leftModified = true;
    applyEdit(true);
    emit statusMessage(tr("Copied %1 selected lines from right to left.").arg(selection.size()));
}

void FileCompareView::onPaneTextChanged(bool leftSide)
{
    if (m_syncing || m_editSuppressed)
        return;
    if (syncEditedSide(leftSide)) {
        emit modifiedChanged(true);
        refreshAfterEdit(leftSide);
    }
}

bool FileCompareView::syncEditedSide(bool leftSide)
{
    DiffPane* pane = leftSide ? m_leftPane : m_rightPane;
    QStringList& lines = leftSide ? m_leftLines : m_rightLines;
    const QStringList& oldDisplay = leftSide ? m_shownLeftDisplay : m_shownRightDisplay;
    const QVector<int>& oldNumbers = leftSide ? m_shownLeftNumbers : m_shownRightNumbers;
    const QStringList newDisplay = pane->textLines();

    // 与上次显示的内容比较，只有公共前缀/后缀之间的行才是用户实际改动。
    const int oldCount = int(oldDisplay.size());
    const int newCount = int(newDisplay.size());
    int prefix = 0;
    while (prefix < oldCount && prefix < newCount
           && oldDisplay.at(prefix) == newDisplay.at(prefix)) {
        ++prefix;
    }
    int suffix = 0;
    while (suffix < oldCount - prefix && suffix < newCount - prefix
           && oldDisplay.at(oldCount - 1 - suffix)
                  == newDisplay.at(newCount - 1 - suffix)) {
        ++suffix;
    }

    // 显示行映射中 real >= 0 的行属于本侧真实行，-1 为对侧占位（filler）。
    int prefixReal = 0;
    for (int i = 0; i < prefix && i < oldNumbers.size(); ++i) {
        if (oldNumbers.at(i) >= 0)
            ++prefixReal;
    }
    int suffixReal = 0;
    for (int i = oldCount - suffix; i < oldCount; ++i) {
        if (i >= 0 && i < oldNumbers.size() && oldNumbers.at(i) >= 0)
            ++suffixReal;
    }
    prefixReal = qBound(0, prefixReal, int(lines.size()));
    suffixReal = qBound(0, suffixReal, int(lines.size()) - prefixReal);

    const int oldMiddle = oldCount - prefix - suffix;
    const int newMiddle = newCount - prefix - suffix;
    QStringList middle;
    for (int j = 0; j < newMiddle; ++j) {
        const int row = prefix + j;
        const QString& text = newDisplay.at(row);
        // 该位置在旧模型中是对侧占位行且内容仍为空：不算本侧真实行。
        if (oldMiddle == newMiddle && row < oldNumbers.size()
            && oldNumbers.at(row) < 0 && text.isEmpty()) {
            continue;
        }
        middle.append(text);
    }

    QStringList updated;
    updated.reserve(prefixReal + middle.size() + suffixReal);
    for (int i = 0; i < prefixReal; ++i)
        updated.append(lines.at(i));
    updated.append(middle);
    for (int i = int(lines.size()) - suffixReal; i < int(lines.size()); ++i)
        updated.append(lines.at(i));

    if (updated == lines) {
        // 未改变本侧真实内容：可能是用户改动了占位行，也可能是语法高亮等
        // 仅格式变化触发的 textChanged。这里不能重入 updateHighlights()
        // （会在 textChanged 回调内再次 setPlainText），只在窗格文本偏离
        // 显示模型时把文本恢复为显示模型。
        if (newDisplay != oldDisplay) {
            m_syncing = true;
            pane->setDisplayLines(oldDisplay, oldNumbers);
            m_syncing = false;
            updateHighlightSelections();
        }
        return false;
    }

    lines = updated;
    if (leftSide) {
        m_leftModified = true;
        m_leftDoc.setPlainLines(m_leftLines);
        m_leftDoc.setModified(true);
    } else {
        m_rightModified = true;
        m_rightDoc.setPlainLines(m_rightLines);
        m_rightDoc.setModified(true);
    }
    return true;
}

void FileCompareView::refreshAfterEdit(bool leftSide)
{
    DiffPane* editedPane = leftSide ? m_leftPane : m_rightPane;
    DiffPane* otherPane = leftSide ? m_rightPane : m_leftPane;

    // 记录编辑后的视图锚点：光标所在真实行、光标相对视口顶部的偏移、另一侧光标真实行。
    // 重新计算差异并刷新显示模型后据此恢复位置，避免跳回文件开头。
    const QTextCursor editCursor = editedPane->textCursor();
    const int cursorRow = editCursor.blockNumber();
    const int cursorColumn = editCursor.positionInBlock();
    const int topRow = qMax(0, m_leftPane->firstVisibleLine());
    const int cursorOffset = cursorRow - topRow;

    const QTextCursor otherCursor = otherPane->textCursor();
    const int otherCursorRow = otherCursor.blockNumber();
    const int otherCursorColumn = otherCursor.positionInBlock();
    const QVector<int>& otherNumbers = leftSide ? m_rightDisplayNumbers
                                                : m_leftDisplayNumbers;
    const int otherReal = (otherCursorRow >= 0 && otherCursorRow < otherNumbers.size())
                              ? otherNumbers.at(otherCursorRow)
                              : -1;

    // 编辑侧真实行号需按“旧显示模型 → 编辑后的窗格文本”重新映射：
    // 公共前缀/后缀保持不变，中间编辑区内的行才是新的真实行（占位空行除外）。
    const QStringList& oldDisplay = leftSide ? m_shownLeftDisplay : m_shownRightDisplay;
    const QVector<int>& oldNumbers = leftSide ? m_shownLeftNumbers : m_shownRightNumbers;
    const QStringList newDisplay = editedPane->textLines();
    const QStringList& editedLines = leftSide ? m_leftLines : m_rightLines;
    const int oldCount = int(oldDisplay.size());
    const int newCount = int(newDisplay.size());
    int prefix = 0;
    while (prefix < oldCount && prefix < newCount
           && oldDisplay.at(prefix) == newDisplay.at(prefix)) {
        ++prefix;
    }
    int suffix = 0;
    while (suffix < oldCount - prefix && suffix < newCount - prefix
           && oldDisplay.at(oldCount - 1 - suffix) == newDisplay.at(newCount - 1 - suffix)) {
        ++suffix;
    }
    int prefixReal = 0;
    for (int i = 0; i < prefix && i < oldNumbers.size(); ++i) {
        if (oldNumbers.at(i) >= 0)
            ++prefixReal;
    }
    int suffixReal = 0;
    for (int i = oldCount - suffix; i < oldCount; ++i) {
        if (i >= 0 && i < oldNumbers.size() && oldNumbers.at(i) >= 0)
            ++suffixReal;
    }
    const int oldMiddle = oldCount - prefix - suffix;
    const int newMiddle = newCount - prefix - suffix;
    const int middleReal = qMax(0, int(editedLines.size()) - prefixReal - suffixReal);

    const auto isSkippedMiddleRow = [&](int row) {
        return oldMiddle == newMiddle && row >= 0 && row < oldNumbers.size()
               && oldNumbers.at(row) < 0 && row < newDisplay.size()
               && newDisplay.at(row).isEmpty();
    };
    const auto editedRowToReal = [&](int row) -> int {
        if (row < 0 || row >= newCount)
            return -1;
        if (row < prefix)
            return row < oldNumbers.size() ? oldNumbers.at(row) : -1;
        if (row < prefix + newMiddle) {
            if (isSkippedMiddleRow(row))
                return -1;
            int real = prefixReal;
            for (int r = prefix; r < row; ++r) {
                if (!isSkippedMiddleRow(r))
                    ++real;
            }
            return real < editedLines.size() ? real : -1;
        }
        const int oldRow = (oldCount - suffix) + (row - prefix - newMiddle);
        if (oldRow < 0 || oldRow >= oldNumbers.size() || oldNumbers.at(oldRow) < 0)
            return -1;
        int real = prefixReal + middleReal;
        for (int r = oldCount - suffix; r < oldRow; ++r) {
            if (r >= 0 && r < oldNumbers.size() && oldNumbers.at(r) >= 0)
                ++real;
        }
        return real < editedLines.size() ? real : -1;
    };

    const int cursorReal = editedRowToReal(cursorRow);

    updateHighlights();

    // 用重新映射后的显示行号恢复光标与滚动位置。
    const QVector<int>& editedNumbers = leftSide ? m_leftDisplayNumbers
                                                 : m_rightDisplayNumbers;
    const QVector<int>& mappedOtherNumbers = leftSide ? m_rightDisplayNumbers
                                                      : m_leftDisplayNumbers;
    const auto rowForReal = [](const QVector<int>& numbers, int real, int fallback) {
        if (real >= 0) {
            const int found = int(numbers.indexOf(real));
            if (found >= 0)
                return found;
        }
        return qBound(0, fallback, qMax(0, int(numbers.size()) - 1));
    };
    const int newCursorRow = rowForReal(editedNumbers, cursorReal, cursorRow);
    const int newOtherRow = rowForReal(mappedOtherNumbers, otherReal, otherCursorRow);
    const int rows = qMax(int(m_leftDisplayLines.size()), int(m_rightDisplayLines.size()));
    const int newTopRow = qBound(0, newCursorRow - cursorOffset, qMax(0, rows - 1));

    const auto placeCursor = [](DiffPane* pane, int row, int column) {
        const int blocks = pane->document()->blockCount();
        const QTextBlock block =
            pane->document()->findBlockByNumber(qBound(0, row, qMax(0, blocks - 1)));
        if (!block.isValid())
            return;
        QTextCursor cursor(block);
        cursor.setPosition(block.position()
                           + qBound(0, column, qMax(0, block.length() - 1)));
        pane->setTextCursor(cursor);
    };

    m_syncing = true;
    placeCursor(editedPane, newCursorRow, cursorColumn);
    placeCursor(otherPane, newOtherRow, otherCursorColumn);
    m_leftPane->scrollToLine(newTopRow);
    m_rightPane->scrollToLine(newTopRow);
    m_syncing = false;

    // setPlainText 之后文档布局可能尚未完成，下一轮事件循环再校正一次滚动位置。
    const int generation = ++m_viewAnchorGeneration;
    QTimer::singleShot(0, this, [this, generation, newTopRow]() {
        if (generation != m_viewAnchorGeneration)
            return;
        m_syncing = true;
        m_leftPane->scrollToLine(newTopRow);
        m_rightPane->scrollToLine(newTopRow);
        m_syncing = false;
    });

    // 差异块已重新计算，按编辑侧光标行重新定位“当前差异块”。
    const int index = blockIndexForDisplayLine(editedPane->textCursor().blockNumber());
    m_currentDiffIndex = (index >= 0 && !m_blocks.at(index).equal) ? index : -1;
    updateHighlightSelections();
    applyLineFilter();
    updateBookmarks();
}

void FileCompareView::applyEdit(bool leftSide)
{
    ++m_viewAnchorGeneration;
    if (leftSide) {
        m_leftDoc.setPlainLines(m_leftLines);
        m_leftDoc.setModified(true);
    } else {
        m_rightDoc.setPlainLines(m_rightLines);
        m_rightDoc.setModified(true);
    }
    m_currentDiffIndex = -1;
    updatePanesFromModel(true);
    emit modifiedChanged(isModified());
}

bool FileCompareView::backupBeforeSave(const QString& path)
{
    if (path.isEmpty() || !QFileInfo::exists(path))
        return true;

    BackupOptions options = Settings::instance().backupOptions();
    if (!options.enabled || !options.forFileCompare)
        return true;

    QString error;
    if (!BackupManager::backupFile(path, QFileInfo(path).absolutePath(), options,
                                   &error)) {
        emit statusMessage(error);
        return false;
    }
    return true;
}

bool FileCompareView::saveLeft(QString* error)
{
    if (!m_leftIsFile || m_leftDoc.path().isEmpty()) {
        if (error)
            *error = tr("The left document has no file path. Use \"Save As\" instead.");
        return false;
    }
    if (!backupBeforeSave(m_leftDoc.path()))
        return false;
    const QDateTime originalTime = Settings::instance().preserveTimestamps()
        ? QFileInfo(m_leftDoc.path()).lastModified() : QDateTime();

    m_leftDoc.setPlainLines(m_leftLines);
    if (!m_leftDoc.save(m_leftDoc.path(), error))
        return false;
    if (originalTime.isValid()) {
        QFile file(m_leftDoc.path());
        if (file.open(QIODevice::ReadWrite))
            file.setFileTime(originalTime, QFileDevice::FileModificationTime);
    }
    m_leftModified = false;
    m_leftDoc.setModified(false);
    emit modifiedChanged(isModified());
    emit statusMessage(tr("Saved %1").arg(m_leftDoc.path()));
    return true;
}

bool FileCompareView::saveRight(QString* error)
{
    if (!m_rightIsFile || m_rightDoc.path().isEmpty()) {
        if (error)
            *error = tr("The right document has no file path. Use \"Save As\" instead.");
        return false;
    }
    if (!backupBeforeSave(m_rightDoc.path()))
        return false;
    const QDateTime originalTime = Settings::instance().preserveTimestamps()
        ? QFileInfo(m_rightDoc.path()).lastModified() : QDateTime();

    m_rightDoc.setPlainLines(m_rightLines);
    if (!m_rightDoc.save(m_rightDoc.path(), error))
        return false;
    if (originalTime.isValid()) {
        QFile file(m_rightDoc.path());
        if (file.open(QIODevice::ReadWrite))
            file.setFileTime(originalTime, QFileDevice::FileModificationTime);
    }
    m_rightModified = false;
    m_rightDoc.setModified(false);
    emit modifiedChanged(isModified());
    emit statusMessage(tr("Saved %1").arg(m_rightDoc.path()));
    return true;
}

bool FileCompareView::saveLeftAs(const QString& path, QString* error)
{
    m_leftDoc.setPlainLines(m_leftLines);
    if (!m_leftDoc.save(path, error))
        return false;
    m_leftDoc.setPath(path);
    updateHeaderPaths();
    m_leftIsFile = true;
    m_leftModified = false;
    m_leftDoc.setModified(false);
    {
        EditSuppressGuard suppress(m_editSuppressed);
        m_leftPane->setLanguageForFile(path);
    }
    emit modifiedChanged(isModified());
    return true;
}

bool FileCompareView::saveRightAs(const QString& path, QString* error)
{
    m_rightDoc.setPlainLines(m_rightLines);
    if (!m_rightDoc.save(path, error))
        return false;
    m_rightDoc.setPath(path);
    updateHeaderPaths();
    m_rightIsFile = true;
    m_rightModified = false;
    m_rightDoc.setModified(false);
    {
        EditSuppressGuard suppress(m_editSuppressed);
        m_rightPane->setLanguageForFile(path);
    }
    emit modifiedChanged(isModified());
    return true;
}

void FileCompareView::setLineFilter(const QString& filter)
{
    if (m_filterEdit)
        m_filterEdit->setText(filter);
    else
        applyLineFilter();
}

QString FileCompareView::lineFilter() const
{
    return m_filterEdit ? m_filterEdit->text() : QString();
}

void FileCompareView::applyLineFilter()
{
    if (!m_leftPane || !m_rightPane)
        return;

    // setVisible 会改动文档块格式并可能触发 contentsChanged，需避免误判为用户编辑。
    EditSuppressGuard suppress(m_editSuppressed);

    const QString text = m_filterEdit ? m_filterEdit->text() : QString();
    const bool regexMode = text.startsWith(QLatin1String("le:"));
    const QString pattern = regexMode ? text.mid(3) : text;
    QRegularExpression expression;
    if (regexMode && !pattern.isEmpty()) {
        expression = QRegularExpression(pattern,
                                        QRegularExpression::CaseInsensitiveOption);
    }

    const bool showAll = text.isEmpty();
    const auto matches = [&](const QString& line) {
        if (showAll)
            return true;
        if (regexMode)
            return expression.isValid() && expression.match(line).hasMatch();
        return line.contains(pattern, Qt::CaseInsensitive);
    };

    // 按显示行过滤，filler 行跟随对侧同显示行的可见性，避免左右错位。
    const int rows = qMax(int(m_leftDisplayLines.size()),
                          int(m_rightDisplayLines.size()));
    for (int i = 0; i < rows; ++i) {
        const int leftReal = i < m_leftDisplayNumbers.size()
                                 ? m_leftDisplayNumbers.at(i) : -1;
        const int rightReal = i < m_rightDisplayNumbers.size()
                                  ? m_rightDisplayNumbers.at(i) : -1;
        const QString leftText = i < m_leftDisplayLines.size()
                                     ? m_leftDisplayLines.at(i) : QString();
        const QString rightText = i < m_rightDisplayLines.size()
                                      ? m_rightDisplayLines.at(i) : QString();
        const bool leftVisible = leftReal >= 0 ? matches(leftText) : matches(rightText);
        const bool rightVisible = rightReal >= 0 ? matches(rightText) : matches(leftText);

        QTextBlock leftBlock = m_leftPane->document()->findBlockByNumber(i);
        if (leftBlock.isValid())
            leftBlock.setVisible(leftVisible);
        QTextBlock rightBlock = m_rightPane->document()->findBlockByNumber(i);
        if (rightBlock.isValid())
            rightBlock.setVisible(rightVisible);
    }
    m_leftPane->viewport()->update();
    m_rightPane->viewport()->update();
}

void FileCompareView::openInExternalEditor(bool leftSide)
{
    const QString path = leftSide ? m_leftDoc.path() : m_rightDoc.path();
    if (path.isEmpty()) {
        emit statusMessage(tr("This side has no file to open."));
        return;
    }

    DiffPane* pane = leftSide ? m_leftPane : m_rightPane;
    const int displayLine = pane->textCursor().blockNumber();
    const int realLine = realLineForDisplayLine(displayLine, leftSide);
    const int line = realLine >= 0
                         ? realLine + 1
                         : qMax(1, realInsertIndexForDisplayLine(displayLine, leftSide));

    QString command = Settings::instance().externalEditor().trimmed();
    if (command.isEmpty())
        command = QStringLiteral("notepad.exe \"$file\"");

    if (command.contains(QLatin1String("$file")))
        command.replace(QLatin1String("$file"), path);
    else
        command += QStringLiteral(" \"") + path + QLatin1Char('"');
    command.replace(QLatin1String("$linenum"), QString::number(line));

#ifdef Q_OS_WIN
    if (!QProcess::startDetached(QStringLiteral("cmd.exe"),
                                 {QStringLiteral("/c"), command})) {
#else
    if (!QProcess::startDetached(QStringLiteral("sh"),
                                 {QStringLiteral("-c"), command})) {
#endif
        emit statusMessage(tr("Cannot start the external editor."));
        return;
    }
    emit statusMessage(tr("Opened %1 in the external editor.").arg(path));
}

void FileCompareView::reloadFromDisk()
{
    if (isModified())
        return;

    // Office/PDF 文档不标记为可回写文件，但重新加载时同样需要重新提取文字内容。
    const bool leftOffice = OfficeTextExtractor::isOfficeFile(m_leftDoc.path());
    const bool rightOffice = OfficeTextExtractor::isOfficeFile(m_rightDoc.path());
    if ((m_leftIsFile || leftOffice) && (m_rightIsFile || rightOffice)) {
        QString error;
        if (!openFiles(m_leftDoc.path(), m_rightDoc.path(), &error)) {
            emit statusMessage(error);
            return;
        }
    } else if (m_leftIsFile || m_rightIsFile || leftOffice || rightOffice) {
        const bool leftSide = m_leftIsFile || leftOffice;
        const QString path = leftSide ? m_leftDoc.path() : m_rightDoc.path();
        QString error;
        if (!openSingleFile(path, leftSide, &error)) {
            emit statusMessage(error);
            return;
        }
    }
    emit statusMessage(tr("Reloaded files from disk."));
}

void FileCompareView::setupWatcher()
{
    if (!m_watcher) {
        m_watcher = new QFileSystemWatcher(this);
        connect(m_watcher, &QFileSystemWatcher::fileChanged, this,
                [this](const QString&) {
                    if (!Settings::instance().autoReload() || isModified())
                        return;
                    reloadFromDisk();
                });
    }

    const QStringList watched = m_watcher->files();
    if (!watched.isEmpty())
        m_watcher->removePaths(watched);

    if (!Settings::instance().autoReload())
        return;

    if (m_leftIsFile && !m_leftDoc.path().isEmpty()
        && QFileInfo::exists(m_leftDoc.path())) {
        m_watcher->addPath(m_leftDoc.path());
    }
    if (m_rightIsFile && !m_rightDoc.path().isEmpty()
        && QFileInfo::exists(m_rightDoc.path())) {
        m_watcher->addPath(m_rightDoc.path());
    }
}

void FileCompareView::toggleBookmark()
{
    const int displayLine = m_leftPane->textCursor().blockNumber();
    const int line = realLineForDisplayLine(displayLine, true);
    if (line < 0) {
        emit statusMessage(tr("Cannot place a bookmark on a filler line."));
        return;
    }
    if (m_bookmarks.contains(line)) {
        m_bookmarks.remove(line);
        emit statusMessage(tr("Bookmark removed from line %1.").arg(line + 1));
    } else {
        m_bookmarks.insert(line);
        emit statusMessage(tr("Bookmark added at line %1.").arg(line + 1));
    }
    updateBookmarks();
}

void FileCompareView::updateBookmarks()
{
    // 书签按真实行保存，绘制时映射到显示行。
    QSet<int> displayLines;
    for (int line : m_bookmarks) {
        const int display = displayLineForRealLine(line);
        if (display >= 0)
            displayLines.insert(display);
    }
    if (m_leftPane)
        m_leftPane->setBookmarks(displayLines);
    if (m_rightPane)
        m_rightPane->setBookmarks(displayLines);
}

void FileCompareView::goToNextBookmark()
{
    if (m_bookmarks.isEmpty()) {
        emit statusMessage(tr("No bookmarks."));
        return;
    }
    const int current = qMax(0, realLineForDisplayLine(
                                    m_leftPane->textCursor().blockNumber(), true));
    int target = -1;
    for (int line : m_bookmarks) {
        if (line > current && (target < 0 || line < target))
            target = line;
    }
    if (target < 0)
        target = *std::min_element(m_bookmarks.begin(), m_bookmarks.end());
    scrollToBookmark(target);
}

void FileCompareView::goToPreviousBookmark()
{
    if (m_bookmarks.isEmpty()) {
        emit statusMessage(tr("No bookmarks."));
        return;
    }
    const int current = qMax(0, realLineForDisplayLine(
                                    m_leftPane->textCursor().blockNumber(), true));
    int target = -1;
    for (int line : m_bookmarks) {
        if (line < current && (target < 0 || line > target))
            target = line;
    }
    if (target < 0)
        target = *std::max_element(m_bookmarks.begin(), m_bookmarks.end());
    scrollToBookmark(target);
}

void FileCompareView::scrollToBookmark(int line)
{
    const int display = displayLineForRealLine(line);
    if (display < 0)
        return;
    m_syncing = true;
    m_leftPane->scrollToLine(display);
    m_rightPane->scrollToLine(display);
    m_syncing = false;
    const QTextBlock block = m_leftPane->document()->findBlockByNumber(display);
    if (block.isValid())
        m_leftPane->setTextCursor(QTextCursor(block));
    emit statusMessage(tr("Bookmark at line %1.").arg(line + 1));
}

void FileCompareView::find()
{
    DiffPane* pane = m_rightPane->hasFocus() ? m_rightPane : m_leftPane;
    bool ok = false;
    const QString text = QInputDialog::getText(this, tr("Find"),
                                               tr("Find what:"), QLineEdit::Normal,
                                               m_lastSearch, &ok);
    if (!ok || text.isEmpty())
        return;
    m_lastSearch = text;
    findNext();
    Q_UNUSED(pane);
}

void FileCompareView::findNext()
{
    if (m_lastSearch.isEmpty()) {
        find();
        return;
    }

    DiffPane* pane = m_rightPane->hasFocus() ? m_rightPane : m_leftPane;
    if (!pane->find(m_lastSearch)) {
        QTextCursor cursor(pane->document());
        cursor.movePosition(QTextCursor::Start);
        pane->setTextCursor(cursor);
        if (!pane->find(m_lastSearch)) {
            emit statusMessage(tr("Cannot find \"%1\".").arg(m_lastSearch));
            return;
        }
    }
    emit statusMessage(tr("Found \"%1\".").arg(m_lastSearch));
}

} // namespace qwm
