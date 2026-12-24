#pragma once

#include "transparent/Image.h"

#include <algorithm>
#include <cstring>

namespace transparent {

inline float readChannel(const std::uint8_t* row, int index, int bytes) {
    if (bytes == 1) {
        return static_cast<float>(row[index]) / 255.0f;
    }
    std::uint16_t value;
    std::memcpy(&value, row + static_cast<std::ptrdiff_t>(index) * 2, 2);
    return static_cast<float>(value) / 65535.0f;
}

inline void writeChannel(std::uint8_t* row, int index, int bytes, float value) {
    const float clamped = std::clamp(value, 0.0f, 1.0f);
    if (bytes == 1) {
        row[index] = static_cast<std::uint8_t>(clamped * 255.0f + 0.5f);
        return;
    }
    const auto wide = static_cast<std::uint16_t>(clamped * 65535.0f + 0.5f);
    std::memcpy(row + static_cast<std::ptrdiff_t>(index) * 2, &wide, 2);
}

inline const std::uint8_t* rowOf(ImageView image, int y) {
    return image.data + y * image.stride;
}

// Interleaved RGB from 0 to 1, positions outside the image repeat its edge pixels
void readRgb(ImageView image, int left, int top, Size region, float* out);

// The same with all red values first, then green, then blue
void readPlanarRgb(ImageView image, int left, int top, Size region, float* out);

void requireMask(ImageView mask, Size size);

} // namespace transparent
