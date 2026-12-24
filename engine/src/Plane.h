#pragma once

#include "transparent/Image.h"

#include <vector>

namespace transparent {

// Interleaved float channels
struct Plane {
    Plane() = default;
    Plane(Size size, int channels)
        : size(size),
          channels(channels),
          values(static_cast<std::size_t>(size.width) * size.height * channels) {}

    float* at(int x, int y) {
        return values.data() + (static_cast<std::size_t>(y) * size.width + x) * channels;
    }
    const float* at(int x, int y) const {
        return values.data() + (static_cast<std::size_t>(y) * size.width + x) * channels;
    }

    Size size;
    int channels = 0;
    std::vector<float> values;
};

// Averages a square of side 2 * radius + 1, edges repeat
Plane boxBlur(const Plane& source, int radius);

// Reads one row of target as if the plane had been stretched to that size
void sampleRow(const Plane& plane, int channel, Size target, int y, float* out);

} // namespace transparent
