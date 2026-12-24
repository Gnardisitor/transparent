#include "ImageCanvas.h"

#include <QPainter>
#include <QPainterPath>
#include <QQuickWindow>

#include <cmath>

namespace {

constexpr qreal kMaxZoom = 32.0;
constexpr int kCheckSize = 10;

QBrush checkerboard() {
    static const QPixmap tile = [] {
        QPixmap pixmap(kCheckSize * 2, kCheckSize * 2);
        pixmap.fill(QColor(0xff, 0xff, 0xff));
        QPainter painter(&pixmap);
        const QColor dark(0xe2, 0xe4, 0xe8);
        painter.fillRect(0, 0, kCheckSize, kCheckSize, dark);
        painter.fillRect(kCheckSize, kCheckSize, kCheckSize, kCheckSize, dark);
        return pixmap;
    }();
    return QBrush(tile);
}

} // namespace

ImageCanvas::ImageCanvas(QQuickItem* parent) : QQuickPaintedItem(parent) {
    setAcceptedMouseButtons(Qt::LeftButton | Qt::MiddleButton | Qt::RightButton);
    setAcceptHoverEvents(true);
    setClip(true);
    connect(this, &ImageCanvas::brushChanged, this, [this] { update(); });
}

void ImageCanvas::refresh() {
    emit viewChanged();
    update();
}

void ImageCanvas::setBefore(const Picture& picture) {
    if (picture == before_) {
        return; // a stroke may be in progress
    }
    if (before_.size() != picture.size()) {
        zoom_ = 0.0;
        centre_ = {0.5, 0.5};
    }
    before_ = picture;
    stroke_.clear();
    emit picturesChanged();
    refresh();
}

void ImageCanvas::setAfter(const Picture& picture) {
    if (picture == after_) {
        return;
    }
    after_ = picture;
    // The finished stroke stays visible until its result arrives
    if (strokeWidth_ == 0.0) {
        stroke_.clear();
    }
    emit picturesChanged();
    refresh();
}

void ImageCanvas::setComparing(bool comparing) {
    if (comparing == comparing_) {
        return;
    }
    comparing_ = comparing;
    refresh();
}

void ImageCanvas::setSplit(qreal split) {
    split = std::clamp(split, 0.0, 1.0);
    if (split == split_) {
        return;
    }
    split_ = split;
    refresh();
}

void ImageCanvas::setShowBefore(bool show) {
    if (show == showBefore_) {
        return;
    }
    showBefore_ = show;
    refresh();
}

void ImageCanvas::setBrushing(bool brushing) {
    if (brushing == brushing_) {
        return;
    }
    brushing_ = brushing;
    stroke_.clear();
    strokeWidth_ = 0.0;
    updateCursor();
    emit brushChanged();
}

void ImageCanvas::setBrushSize(qreal size) {
    size = std::clamp(size, 4.0, 400.0);
    if (size == brushSize_) {
        return;
    }
    brushSize_ = size;
    emit brushChanged();
}

void ImageCanvas::updateCursor() {
    if (brushing_) {
        setCursor(Qt::BlankCursor);
    } else {
        setCursor(panning_ ? Qt::ClosedHandCursor : Qt::ArrowCursor);
    }
}

qreal ImageCanvas::pixelRatio() const {
    return window() ? window()->effectiveDevicePixelRatio() : 1.0;
}

qreal ImageCanvas::fittedZoom() const {
    if (before_.isEmpty()) {
        return 1.0;
    }
    const qreal room = 2 * margin_;
    const qreal fit = std::min(std::max(width() - room, 1.0) / before_.width(),
                               std::max(height() - room, 1.0) / before_.height());
    // Small images stay readable without being blown up to fill the window
    return std::min(fit * pixelRatio(), 4.0);
}

qreal ImageCanvas::zoom() const {
    return isFitted() ? fittedZoom() : zoom_;
}

QRectF ImageCanvas::imageRect() const {
    const qreal scale = zoom() / pixelRatio();
    const QSizeF size = QSizeF(before_.size()) * scale;
    return {QPointF(width() / 2 - centre_.x() * size.width(),
                    height() / 2 - centre_.y() * size.height()),
            size};
}

QPointF ImageCanvas::toImage(QPointF point) const {
    const QRectF rect = imageRect();
    return {(point.x() - rect.left()) / rect.width() * before_.width(),
            (point.y() - rect.top()) / rect.height() * before_.height()};
}

void ImageCanvas::keepInView() {
    const QSizeF size = imageRect().size();
    const auto limit = [this](qreal centre, qreal length, qreal view) {
        const qreal slack = std::max((length - view) / 2 + margin_, 0.0) / length;
        return length + 2 * margin_ <= view ? 0.5 : std::clamp(centre, 0.5 - slack, 0.5 + slack);
    };
    centre_ = {limit(centre_.x(), size.width(), width()),
               limit(centre_.y(), size.height(), height())};
}

void ImageCanvas::fit() {
    zoom_ = 0.0;
    centre_ = {0.5, 0.5};
    refresh();
}

void ImageCanvas::zoomTo(qreal zoom) {
    zoomAt({width() / 2, height() / 2}, zoom);
}

void ImageCanvas::zoomBy(qreal factor) {
    zoomTo(zoom() * factor);
}

void ImageCanvas::zoomAt(QPointF anchor, qreal zoom) {
    if (before_.isEmpty()) {
        return;
    }
    const QPointF fixed = toImage(anchor);
    zoom_ = std::clamp(zoom, std::min(fittedZoom(), 1.0), std::max(kMaxZoom, fittedZoom()));
    const QSizeF size = imageRect().size();
    centre_ = {fixed.x() / before_.width() - (anchor.x() - width() / 2) / size.width(),
               fixed.y() / before_.height() - (anchor.y() - height() / 2) / size.height()};
    if (zoom_ <= fittedZoom()) {
        zoom_ = 0.0;
        centre_ = {0.5, 0.5};
    }
    keepInView();
    refresh();
}

void ImageCanvas::paint(QPainter* painter) {
    if (before_.isEmpty()) {
        return;
    }
    const QRectF rect = imageRect();
    const qreal ratio = pixelRatio();
    const Picture& result = after_.isEmpty() || showBefore_ ? before_ : after_;

    const auto drawPart = [&](const Picture& picture, const QRectF& clip) {
        painter->save();
        painter->setClipRect(clip);
        if (picture.full().hasAlphaChannel()) {
            painter->setBrushOrigin(rect.topLeft());
            painter->fillRect(rect & clip, checkerboard());
        }
        picture.draw(*painter, rect, ratio);
        painter->restore();
    };
    if (comparing_ && !showBefore_ && !after_.isEmpty()) {
        const qreal x = std::round(rect.left() + rect.width() * split_);
        drawPart(before_, {rect.left(), rect.top(), x - rect.left(), rect.height()});
        drawPart(after_, {x, rect.top(), rect.right() - x, rect.height()});
    } else {
        drawPart(result, rect);
    }

    const qreal scale = rect.width() / before_.width();
    painter->setRenderHint(QPainter::Antialiasing);
    if (!stroke_.isEmpty()) {
        painter->save();
        painter->setClipRect(rect);
        painter->translate(rect.topLeft());
        painter->scale(scale, scale);
        QColor colour = brushColour_;
        colour.setAlphaF(0.45f);
        const qreal lineWidth = strokeWidth_ > 0.0 ? strokeWidth_ : brushSize_ / scale;
        painter->setPen(QPen(colour, lineWidth, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        if (stroke_.size() == 1) {
            painter->drawPoint(stroke_.front());
        } else {
            painter->drawPolyline(stroke_);
        }
        painter->restore();
    }
    if (brushing_ && hover_) {
        painter->setBrush(Qt::NoBrush);
        painter->setPen(QPen(QColor(0, 0, 0, 140), 3.0));
        painter->drawEllipse(*hover_, brushSize_ / 2, brushSize_ / 2);
        painter->setPen(QPen(Qt::white, 1.5));
        painter->drawEllipse(*hover_, brushSize_ / 2, brushSize_ / 2);
    }
}

void ImageCanvas::wheelEvent(QWheelEvent* event) {
    if (event->modifiers() & Qt::ControlModifier && brushing_) {
        setBrushSize(brushSize_ * std::pow(1.2, event->angleDelta().y() / 120.0));
    } else {
        zoomAt(event->position(), zoom() * std::pow(1.2, event->angleDelta().y() / 120.0));
    }
    hover_ = event->position();
    event->accept();
}

void ImageCanvas::mousePressEvent(QMouseEvent* event) {
    if (before_.isEmpty()) {
        event->ignore();
        return;
    }
    lastMouse_ = event->position();
    if (brushing_ && event->button() == Qt::LeftButton) {
        stroke_ = {toImage(event->position())};
        strokeWidth_ = brushSize_ / (imageRect().width() / before_.width());
        update();
        return;
    }
    panning_ = true;
    updateCursor();
}

void ImageCanvas::mouseMoveEvent(QMouseEvent* event) {
    hover_ = event->position();
    if (panning_) {
        const QPointF moved = event->position() - lastMouse_;
        const QSizeF size = imageRect().size();
        lastMouse_ = event->position();
        if (!isFitted()) {
            centre_ -= {moved.x() / size.width(), moved.y() / size.height()};
            keepInView();
            refresh();
        }
    } else if (strokeWidth_ > 0.0) {
        stroke_ << toImage(event->position());
        update();
    }
}

void ImageCanvas::mouseReleaseEvent(QMouseEvent*) {
    if (strokeWidth_ > 0.0) {
        const qreal finished = strokeWidth_;
        strokeWidth_ = 0.0;
        emit stroked(stroke_, finished);
    }
    panning_ = false;
    updateCursor();
}

void ImageCanvas::mouseUngrabEvent() {
    stroke_.clear();
    strokeWidth_ = 0.0;
    panning_ = false;
    updateCursor();
    update();
}

void ImageCanvas::mouseDoubleClickEvent(QMouseEvent* event) {
    if (brushing_) {
        mousePressEvent(event);
    } else if (isFitted()) {
        zoomAt(event->position(), std::abs(fittedZoom() - 1.0) < 0.01 ? 2.0 : 1.0);
    } else {
        fit();
    }
}

void ImageCanvas::hoverMoveEvent(QHoverEvent* event) {
    hover_ = event->position();
    if (brushing_) {
        update();
    }
}

void ImageCanvas::hoverLeaveEvent(QHoverEvent*) {
    hover_.reset();
    update();
}

void ImageCanvas::geometryChange(const QRectF& now, const QRectF& before) {
    QQuickPaintedItem::geometryChange(now, before);
    if (!before_.isEmpty()) {
        keepInView();
        refresh();
    }
}
