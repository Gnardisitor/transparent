#include "Picture.h"

#include "ImageFile.h"

#include <QPainter>

#include <cmath>

namespace {

constexpr int kSmallestLevel = 512;
constexpr qreal kShowPixelsAbove = 3.0;

} // namespace

Picture::Picture(const std::shared_ptr<const transparent::Image>& image) {
    auto levels = std::make_shared<std::vector<QImage>>();
    levels->push_back(ImageFile::toQImage(image));
    while (std::max(levels->back().width(), levels->back().height()) > kSmallestLevel * 2) {
        const QImage& last = levels->back();
        levels->push_back(last.scaled(std::max(1, last.width() / 2), std::max(1, last.height() / 2),
                                      Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                              .convertToFormat(last.hasAlphaChannel()
                                                   ? QImage::Format_ARGB32_Premultiplied
                                                   : QImage::Format_RGB32));
    }
    levels_ = std::move(levels);
}

void Picture::draw(QPainter& painter, const QRectF& target, qreal pixelRatio) const {
    const QRectF visible = target & QRectF(painter.window());
    if (isEmpty() || visible.isEmpty()) {
        return;
    }
    const qreal scale = target.width() * pixelRatio / width();
    const auto deepest = static_cast<int>(levels_->size()) - 1;
    const int level = std::clamp(static_cast<int>(std::floor(-std::log2(scale))), 0, deepest);
    const QImage& image = (*levels_)[static_cast<std::size_t>(level)];

    // Converting only the visible part keeps huge images cheap to show
    const qreal across = image.width() / target.width();
    const qreal down = image.height() / target.height();
    const QRectF wanted((visible.left() - target.left()) * across,
                        (visible.top() - target.top()) * down, visible.width() * across,
                        visible.height() * down);
    const QRect crop = wanted.toAlignedRect().adjusted(-2, -2, 2, 2) & image.rect();
    QImage part = image.copy(crop);
    part.convertTo(image.hasAlphaChannel() ? QImage::Format_ARGB32_Premultiplied
                                           : QImage::Format_RGB32);
    const QRectF place(target.left() + crop.left() / across, target.top() + crop.top() / down,
                       crop.width() / across, crop.height() / down);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, scale < kShowPixelsAbove);
    painter.drawImage(place, part);
}
