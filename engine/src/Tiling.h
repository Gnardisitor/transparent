#pragma once

#include "transparent/Image.h"

#include <vector>

namespace transparent {

// Square tiles of a fixed size, the last ones may reach past the image
struct TileLayout {
    TileLayout(Size image, int tile, int overlap);

    int count() const { return columns * rows; }
    int left(int index) const { return index % columns * (tile - overlap); }
    int top(int index) const { return index / columns * (tile - overlap); }
    TileLayout scaled(int factor) const;

    Size image;
    int tile = 0;
    int overlap = 0;
    int columns = 0;
    int rows = 0;
};

// Places planar float tiles on an image in any order and blends them where they overlap
class TileCanvas {
public:
    // The base shows until tiles cover it, its size has to match the layout
    TileCanvas(TileLayout layout, Image base);

    void add(int index, const float* tile);
    // Leaves the base in place of a tile
    void skip(int index) { done_[static_cast<std::size_t>(index)] = true; }

    // The tile closest to a point given as fractions of the image, or -1 when all are done
    int nextTile(float x, float y) const;
    const Image& image() const { return image_; }
    Image finish() { return std::move(image_); }

private:
    bool isDone(int column, int row) const;

    TileLayout layout_;
    Image image_;
    std::vector<bool> done_;
};

} // namespace transparent
