// DiffScope - a cross-platform reimplementation of WinMerge with Qt.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QImage>
#include <QRect>
#include <QWidget>

class QComboBox;
class QSlider;
class QLabel;
class QWheelEvent;

namespace qwm {

// 图像画布：并排 / 叠加 / 差值 / 差异热区四种显示方式，支持缩放。
class ImageCanvas : public QWidget
{
    Q_OBJECT

public:
    enum class Mode {
        SideBySide,
        Overlay,
        Difference,
        Hotspot
    };

    explicit ImageCanvas(QWidget* parent = nullptr);

    void setImages(const QImage& left, const QImage& right);
    void setMode(Mode mode);
    Mode mode() const { return m_mode; }
    void setZoom(double zoom);
    double zoom() const { return m_zoom; }
    double differenceRatio() const { return m_differenceRatio; }

signals:
    void zoomChanged(double zoom);

protected:
    void paintEvent(QPaintEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;

private:
    void rebuildDifference();
    QImage scaledFit(const QImage& image, const QRect& target) const;

    QImage m_left;
    QImage m_right;
    QImage m_difference;
    QImage m_hotspot;
    Mode m_mode = Mode::SideBySide;
    double m_zoom = 1.0;
    double m_differenceRatio = 0.0;
};

// 图像比较视图：顶部工具栏 + ImageCanvas。
class ImageCompareView : public QWidget
{
    Q_OBJECT

public:
    explicit ImageCompareView(QWidget* parent = nullptr);

    bool openFiles(const QString& leftPath, const QString& rightPath,
                   QString* error = nullptr);

    QString leftPath() const { return m_leftPath; }
    QString rightPath() const { return m_rightPath; }

public slots:
    void setMode(int index);
    void zoomIn();
    void zoomOut();
    void resetZoom();
    void extractText();

signals:
    void statusMessage(const QString& message);

private:
    void updateStatus();

    ImageCanvas* m_canvas = nullptr;
    QComboBox* m_modeBox = nullptr;
    QSlider* m_zoomSlider = nullptr;
    QLabel* m_info = nullptr;
    QImage m_left;
    QImage m_right;
    QString m_leftPath;
    QString m_rightPath;
};

} // namespace qwm
