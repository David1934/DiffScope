// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "ImageCompareView.h"
#include "core/DiffEngine.h"
#include "core/Settings.h"
#include "core/TextDocument.h"

#include <QComboBox>
#include <QDialog>
#include <QHBoxLayout>
#include <QImageReader>
#include <QLabel>
#include <QPainter>
#include <QPalette>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QSplitter>
#include <QStandardPaths>
#include <QVBoxLayout>
#include <QWheelEvent>

namespace qwm {

ImageCanvas::ImageCanvas(QWidget* parent)
    : QWidget(parent)
{
    setMinimumSize(320, 240);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setAutoFillBackground(true);
    QPalette pal = palette();
    pal.setColor(QPalette::Window, QColor(0x30, 0x30, 0x30));
    setPalette(pal);
}

void ImageCanvas::setImages(const QImage& left, const QImage& right)
{
    m_left = left;
    m_right = right;
    rebuildDifference();
    update();
}

void ImageCanvas::setMode(Mode mode)
{
    m_mode = mode;
    update();
}

void ImageCanvas::setZoom(double zoom)
{
    const double value = qBound(0.1, zoom, 8.0);
    if (qFuzzyCompare(value, m_zoom))
        return;
    m_zoom = value;
    update();
}

void ImageCanvas::rebuildDifference()
{
    m_difference = QImage();
    m_hotspot = QImage();
    m_differenceRatio = 0.0;

    if (m_left.isNull() || m_right.isNull())
        return;

    const QImage left = m_left.convertToFormat(QImage::Format_ARGB32);
    const QImage right = m_right.convertToFormat(QImage::Format_ARGB32);
    const int width = qMin(left.width(), right.width());
    const int height = qMin(left.height(), right.height());
    if (width <= 0 || height <= 0)
        return;

    m_difference = QImage(width, height, QImage::Format_RGB32);
    m_hotspot = QImage(width, height, QImage::Format_RGB32);

    qint64 different = 0;
    const qint64 total = static_cast<qint64>(width) * height;

    for (int y = 0; y < height; ++y) {
        const QRgb* leftLine = reinterpret_cast<const QRgb*>(left.constScanLine(y));
        const QRgb* rightLine = reinterpret_cast<const QRgb*>(right.constScanLine(y));
        QRgb* diffLine = reinterpret_cast<QRgb*>(m_difference.scanLine(y));
        QRgb* hotLine = reinterpret_cast<QRgb*>(m_hotspot.scanLine(y));

        for (int x = 0; x < width; ++x) {
            const int dr = qAbs(qRed(leftLine[x]) - qRed(rightLine[x]));
            const int dg = qAbs(qGreen(leftLine[x]) - qGreen(rightLine[x]));
            const int db = qAbs(qBlue(leftLine[x]) - qBlue(rightLine[x]));
            const int maxDelta = qMax(dr, qMax(dg, db));
            const int gray = qBound(0, maxDelta * 2, 255);
            diffLine[x] = qRgb(gray, gray, gray);
            if (maxDelta > 8) {
                ++different;
                hotLine[x] = qRgb(255, 60, 40);
            } else {
                hotLine[x] = qRgb(0x30, 0x30, 0x30);
            }
        }
    }

    if (total > 0)
        m_differenceRatio = static_cast<double>(different) / static_cast<double>(total);
}

QImage ImageCanvas::scaledFit(const QImage& image, const QRect& target) const
{
    if (image.isNull() || target.isEmpty())
        return QImage();
    const QSize size = image.size().scaled(target.size(), Qt::KeepAspectRatio);
    return image.scaled(size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
}

void ImageCanvas::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);
    QPainter painter(this);
    painter.fillRect(rect(), palette().color(QPalette::Window));

    if (m_left.isNull() || m_right.isNull())
        return;

    const QRect area = rect().adjusted(8, 8, -8, -8);

    auto drawCentered = [&](const QImage& image, const QRect& target) {
        const QImage scaled = scaledFit(image, target);
        const QPoint topLeft(target.center().x() - scaled.width() / 2,
                             target.center().y() - scaled.height() / 2);
        painter.drawImage(topLeft, scaled);
    };

    switch (m_mode) {
    case Mode::SideBySide: {
        const int gap = 6;
        const int half = (area.width() - gap) / 2;
        const QRect leftRect(area.left(), area.top(), half, area.height());
        const QRect rightRect(area.left() + half + gap, area.top(),
                              area.width() - half - gap, area.height());
        drawCentered(m_left, leftRect);
        drawCentered(m_right, rightRect);
        painter.setPen(QColor(0xdd, 0xdd, 0xdd));
        painter.drawText(leftRect.adjusted(6, 4, -6, 0), Qt::AlignLeft | Qt::AlignTop,
                         tr("Left"));
        painter.drawText(rightRect.adjusted(6, 4, -6, 0), Qt::AlignRight | Qt::AlignTop,
                         tr("Right"));
        break;
    }
    case Mode::Overlay:
        drawCentered(m_left, area);
        painter.setOpacity(0.5);
        drawCentered(m_right, area);
        painter.setOpacity(1.0);
        break;
    case Mode::Difference:
        drawCentered(m_difference, area);
        break;
    case Mode::Hotspot:
        drawCentered(m_hotspot, area);
        break;
    }
}

void ImageCanvas::wheelEvent(QWheelEvent* event)
{
    const int delta = event->angleDelta().y();
    if (delta == 0)
        return;
    const double factor = delta > 0 ? 1.1 : 1.0 / 1.1;
    setZoom(m_zoom * factor);
    emit zoomChanged(m_zoom);
    event->accept();
}

ImageCompareView::ImageCompareView(QWidget* parent)
    : QWidget(parent)
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(4);

    auto* bar = new QHBoxLayout;
    m_modeBox = new QComboBox(this);
    m_modeBox->addItems({tr("Side by Side"), tr("Overlay"), tr("Difference"), tr("Difference Heatmap")});
    auto* zoomOutButton = new QPushButton(QStringLiteral("-"), this);
    auto* zoomInButton = new QPushButton(QStringLiteral("+"), this);
    auto* resetButton = new QPushButton(tr("100%"), this);
    m_zoomSlider = new QSlider(Qt::Horizontal, this);
    m_zoomSlider->setRange(10, 400);
    m_zoomSlider->setValue(100);
    m_zoomSlider->setMaximumWidth(180);
    m_info = new QLabel(this);

    bar->addWidget(new QLabel(tr("View mode:"), this));
    bar->addWidget(m_modeBox);
    bar->addSpacing(12);
    bar->addWidget(zoomOutButton);
    bar->addWidget(m_zoomSlider);
    bar->addWidget(zoomInButton);
    bar->addWidget(resetButton);

    auto* ocrButton = new QPushButton(tr("OCR..."), this);
    const bool tesseractAvailable =
        !QStandardPaths::findExecutable(QStringLiteral("tesseract")).isEmpty();
    ocrButton->setEnabled(tesseractAvailable && Settings::instance().imageOcrEnabled());
    if (!tesseractAvailable)
        ocrButton->setToolTip(tr("Install tesseract and add it to PATH."));
    else if (!Settings::instance().imageOcrEnabled())
        ocrButton->setToolTip(tr("Enable OCR in Options > Tables & Binary."));
    bar->addWidget(ocrButton);

    bar->addStretch(1);
    bar->addWidget(m_info, 1);
    layout->addLayout(bar);

    m_canvas = new ImageCanvas(this);
    layout->addWidget(m_canvas, 1);

    connect(m_modeBox, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            &ImageCompareView::setMode);
    connect(m_zoomSlider, &QSlider::valueChanged, this, [this](int value) {
        m_canvas->setZoom(value / 100.0);
    });
    connect(m_canvas, &ImageCanvas::zoomChanged, this, [this](double zoom) {
        const QSignalBlocker blocker(m_zoomSlider);
        m_zoomSlider->setValue(qRound(zoom * 100));
    });
    connect(zoomInButton, &QPushButton::clicked, this, &ImageCompareView::zoomIn);
    connect(zoomOutButton, &QPushButton::clicked, this, &ImageCompareView::zoomOut);
    connect(resetButton, &QPushButton::clicked, this,
            &ImageCompareView::resetZoom);
    connect(ocrButton, &QPushButton::clicked, this,
            &ImageCompareView::extractText);
}

bool ImageCompareView::openFiles(const QString& leftPath, const QString& rightPath,
                                 QString* error)
{
    QImageReader leftReader(leftPath);
    const QImage left = leftReader.read();
    if (left.isNull()) {
        if (error)
            *error = tr("Cannot read image %1: %2").arg(leftPath, leftReader.errorString());
        return false;
    }
    QImageReader rightReader(rightPath);
    const QImage right = rightReader.read();
    if (right.isNull()) {
        if (error)
            *error = tr("Cannot read image %1: %2").arg(rightPath, rightReader.errorString());
        return false;
    }

    m_leftPath = leftPath;
    m_rightPath = rightPath;
    m_left = left;
    m_right = right;
    m_canvas->setImages(left, right);
    resetZoom();
    updateStatus();
    return true;
}

void ImageCompareView::updateStatus()
{
    if (m_left.isNull() || m_right.isNull())
        return;
    const QString message =
        tr("Left %1x%2, right %3x%4, about %5% of pixels differ")
            .arg(m_left.width())
            .arg(m_left.height())
            .arg(m_right.width())
            .arg(m_right.height())
            .arg(m_canvas->differenceRatio() * 100.0, 0, 'f', 2);
    m_info->setText(message);
    emit statusMessage(message);
}

void ImageCompareView::setMode(int index)
{
    m_canvas->setMode(static_cast<ImageCanvas::Mode>(qBound(0, index, 3)));
}

void ImageCompareView::zoomIn()
{
    m_zoomSlider->setValue(qMin(400, m_zoomSlider->value() + 25));
}

void ImageCompareView::zoomOut()
{
    m_zoomSlider->setValue(qMax(10, m_zoomSlider->value() - 25));
}

void ImageCompareView::resetZoom()
{
    m_zoomSlider->setValue(100);
}

void ImageCompareView::extractText()
{
    const QString tesseract = QStandardPaths::findExecutable(QStringLiteral("tesseract"));
    if (tesseract.isEmpty()) {
        emit statusMessage(tr("tesseract was not found in PATH."));
        return;
    }
    if (m_leftPath.isEmpty() || m_rightPath.isEmpty()) {
        emit statusMessage(tr("Open two images first."));
        return;
    }

    const auto run = [&](const QString& path) -> QString {
        QProcess process;
        process.start(tesseract, {path, QStringLiteral("stdout")});
        if (!process.waitForFinished(120000))
            return QString();
        return QString::fromUtf8(process.readAllStandardOutput());
    };

    const QString leftText = run(m_leftPath);
    const QString rightText = run(m_rightPath);

    const QVector<DiffBlock> blocks = DiffEngine::diffLines(
        TextDocument::splitLines(leftText), TextDocument::splitLines(rightText),
        Settings::instance().diffOptions());
    const int differences = DiffEngine::diffBlockCount(blocks);
    emit statusMessage(tr("OCR completed: %1 differences").arg(differences));

    QDialog dialog(this);
    dialog.setWindowTitle(tr("OCR Result"));
    dialog.resize(900, 600);
    auto* layout = new QVBoxLayout(&dialog);
    auto* summary = new QLabel(tr("Detected differences: %1").arg(differences), &dialog);
    layout->addWidget(summary);

    auto* splitter = new QSplitter(Qt::Horizontal, &dialog);
    auto* leftEdit = new QPlainTextEdit(splitter);
    auto* rightEdit = new QPlainTextEdit(splitter);
    leftEdit->setReadOnly(true);
    rightEdit->setReadOnly(true);
    leftEdit->setPlainText(leftText);
    rightEdit->setPlainText(rightText);
    splitter->addWidget(leftEdit);
    splitter->addWidget(rightEdit);
    layout->addWidget(splitter, 1);
    dialog.exec();
}

} // namespace qwm
