#include "Tiling.h"

#include "Pixels.h"

#include <cmath>

namespace transparent {

namespace {

int tilesFor(int length, int tile, int overlap) {
    const int step = tile - overlap;
    return std::max(1, (length - overlap + step - 1) / step);
}

// -1 in the part shared with the previous tile, 1 in the part shared with the next, 0 elsewhere
int sideOf(int position, const TileLayout& layout) {
    return position < layout.overlap ? -1 : position >= layout.tile - layout.overlap ? 1 : 0;
}

float weightAt(int position, const TileLayout& layout) {
    const int fromEdge = std::min(position, layout.tile - 1 - position);
    return std::min(1.0f, static_cast<float>(fromEdge + 1) / static_cast<float>(layout.overlap + 1));
}

} // namespace

TileLayout::TileLayout(Size image, int tile, int overlap)
    : image(image),
      tile(tile),
      overlap(overlap),
      columns(tilesFor(image.width, tile, overlap)),
      rows(tilesFor(image.height, tile, overlap)) {}

TileLayout TileLayout::scaled(int factor) const {
    TileLayout result = *this;
    result.image = {image.width * factor, image.height * factor};
    result.tile = tile * factor;
    result.overlap = overlap * factor;
    return result;
}

TileCanvas::TileCanvas(TileLayout layout, Image base)
    : layout_(layout),
      image_(std::move(base)),
      done_(static_cast<std::size_t>(layout.count())) {}

bool TileCanvas::isDone(int column, int row) const {
    return column >= 0 && column < layout_.columns && row >= 0 && row < layout_.rows &&
           done_[static_cast<std::size_t>(row) * layout_.columns + column];
}

void TileCanvas::add(int index, const float* tile) {
    const int column = index % layout_.columns;
    const int row = index / layout_.columns;
    const int left = layout_.left(index);
    const int top = layout_.top(index);
    const int width = std::min(layout_.tile, layout_.image.width - left);
    const int height = std::min(layout_.tile, layout_.image.height - top);
    const int channels = channelCount(image_.format());
    const int bytes = bytesPerChannel(image_.format());
    const std::size_t plane = static_cast<std::size_t>(layout_.tile) * layout_.tile;

    bool covered[3][3];
    for (int down = -1; down <= 1; ++down) {
        for (int across = -1; across <= 1; ++across) {
            covered[down + 1][across + 1] = (across && isDone(column + across, row)) ||
                                            (down && isDone(column, row + down)) ||
                                            (across && down && isDone(column + across, row + down));
        }
    }

    for (int y = 0; y < height; ++y) {
        const float* source = tile + static_cast<std::size_t>(y) * layout_.tile;
        std::uint8_t* target = image_.row(top + y);
        const bool* coveredHere = covered[sideOf(y, layout_) + 1];
        const float down = weightAt(y, layout_);
        for (int x = 0; x < width; ++x) {
            const bool blended = coveredHere[sideOf(x, layout_) + 1];
            const float weight = blended ? down * weightAt(x, layout_) : 1.0f;
            for (int c = 0; c < channels; ++c) {
                const int i = (left + x) * channels + c;
                const float value = source[plane * c + x];
                writeChannel(target, i, bytes,
                             blended ? std::lerp(readChannel(target, i, bytes), value, weight)
                                     : value);
            }
        }
    }
    done_[static_cast<std::size_t>(index)] = true;
}

int TileCanvas::nextTile(float x, float y) const {
    int best = -1;
    float bestDistance = 0.0f;
    for (int i = 0; i < layout_.count(); ++i) {
        const float half = static_cast<float>(layout_.tile) / 2.0f;
        const float distance =
            std::hypot(static_cast<float>(layout_.left(i)) + half - x * layout_.image.width,
                       static_cast<float>(layout_.top(i)) + half - y * layout_.image.height);
        if (!done_[static_cast<std::size_t>(i)] && (best < 0 || distance < bestDistance)) {
            best = i;
            bestDistance = distance;
        }
    }
    return best;
}

} // namespace transparent
