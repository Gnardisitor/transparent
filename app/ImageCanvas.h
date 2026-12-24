#pragma once

#include "Picture.h"

#include <QPolygonF>
#include <QQuickPaintedItem>

// Shows a picture with zoom, pan, a before/after split, and a brush
class ImageCanvas : public QQuickPaintedItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(Picture before READ before WRITE setBefore NOTIFY picturesChanged)
    Q_PROPERTY(Picture after READ after WRITE setAfter NOTIFY picturesChanged)
    Q_PROPERTY(bool comparing MEMBER comparing_ WRITE setComparing NOTIFY viewChanged)
    Q_PROPERTY(qreal split MEMBER split_ WRITE setSplit NOTIFY viewChanged)
    Q_PROPERTY(bool showBefore MEMBER showBefore_ WRITE setShowBefore NOTIFY viewChanged)
    Q_PROPERTY(bool brushing MEMBER brushing_ WRITE setBrushing NOTIFY brushChanged)
    Q_PROPERTY(qreal brushSize MEMBER brushSize_ WRITE setBrushSize NOTIFY brushChanged)
    Q_PROPERTY(QColor brushColour MEMBER brushColour_ NOTIFY brushChanged)
    Q_PROPERTY(qreal zoom READ zoom NOTIFY viewChanged)
    Q_PROPERTY(bool fitted READ isFitted NOTIFY viewChanged)
    // What the middle of the view shows, as fractions of the picture
    Q_PROPERTY(QPointF centre MEMBER centre_ NOTIFY viewChanged)
    Q_PROPERTY(QRectF imageRect READ imageRect NOTIFY viewChanged)
    Q_PROPERTY(qreal margin MEMBER margin_ NOTIFY viewChanged)

public:
    explicit ImageCanvas(QQuickItem* parent = nullptr);

    Picture before() const { return before_; }
    Picture after() const { return after_; }
    // Changing the size of the before picture resets the view, a new after picture never does
    void setBefore(const Picture& picture);
    void setAfter(const Picture& picture);
    void setComparing(bool comparing);
    void setSplit(qreal split);
    void setShowBefore(bool show);
    void setBrushing(bool brushing);
    void setBrushSize(qreal size);

    // Screen pixels per pixel of the before picture
    qreal zoom() const;
    bool isFitted() const { return zoom_ <= 0.0; }
    QRectF imageRect() const;

    Q_INVOKABLE void fit();
    Q_INVOKABLE void zoomTo(qreal zoom);
    Q_INVOKABLE void zoomBy(qreal factor);

    void paint(QPainter* painter) override;

signals:
    void picturesChanged();
    void viewChanged();
    void brushChanged();
    // Points and width are in pixels of the before picture
    void stroked(const QPolygonF& points, qreal width);

protected:
    void wheelEvent(QWheelEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseUngrabEvent() override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void hoverMoveEvent(QHoverEvent* event) override;
    void hoverLeaveEvent(QHoverEvent* event) override;
    void geometryChange(const QRectF& now, const QRectF& before) override;

private:
    qreal pixelRatio() const;
    qreal fittedZoom() const;
    void zoomAt(QPointF anchor, qreal zoom);
    void keepInView();
    void refresh();
    void updateCursor();
    QPointF toImage(QPointF point) const;

    Picture before_, after_;
    bool comparing_ = false;
    bool showBefore_ = false;
    qreal split_ = 0.5;
    qreal zoom_ = 0.0; // 0 keeps the image fitted
    qreal margin_ = 24.0;
    QPointF centre_{0.5, 0.5};
    bool brushing_ = false;
    qreal brushSize_ = 40.0; // on screen
    QColor brushColour_;
    QPolygonF stroke_;
    qreal strokeWidth_ = 0.0;
    bool panning_ = false;
    QPointF lastMouse_;
    std::optional<QPointF> hover_;
};
