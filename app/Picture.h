#pragma once

#include <QImage>
#include <QObject>
#include <QQmlEngine>

#include <memory>
#include <vector>

namespace transparent {
class Image;
}

// An image with smaller copies of itself, so that drawing costs the same at any size
class Picture {
    Q_GADGET
    QML_VALUE_TYPE(picture)
    Q_PROPERTY(bool empty READ isEmpty)
    Q_PROPERTY(int width READ width)
    Q_PROPERTY(int height READ height)

public:
    Picture() = default;
    explicit Picture(const std::shared_ptr<const transparent::Image>& image);

    bool isEmpty() const { return !levels_; }
    int width() const { return size().width(); }
    int height() const { return size().height(); }
    QSize size() const { return levels_ ? levels_->front().size() : QSize(); }
    const QImage& full() const { return levels_->front(); }

    // Stretches the image over target, drawing only what is visible
    void draw(QPainter& painter, const QRectF& target, qreal pixelRatio) const;

    bool operator==(const Picture&) const = default;

private:
    std::shared_ptr<const std::vector<QImage>> levels_;
};
