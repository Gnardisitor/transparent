#include "Plane.h"

#include <algorithm>
#include <cmath>

namespace transparent {

namespace {

void blurLine(const float* source, float* target, int length, std::ptrdiff_t step, int radius) {
    const float weight = 1.0f / static_cast<float>(2 * radius + 1);
    const auto at = [&](int i) { return source[std::clamp(i, 0, length - 1) * step]; };
    float sum = 0.0f;
    for (int i = -radius; i <= radius; ++i) {
        sum += at(i);
    }
    for (int i = 0; i < length; ++i) {
        target[i * step] = sum * weight;
        sum += at(i + radius + 1) - at(i - radius);
    }
}

} // namespace

Plane boxBlur(const Plane& source, int radius) {
    Plane horizontal(source.size, source.channels);
    Plane result(source.size, source.channels);
    for (int c = 0; c < source.channels; ++c) {
        for (int y = 0; y < source.size.height; ++y) {
            blurLine(source.at(0, y) + c, horizontal.at(0, y) + c, source.size.width,
                     source.channels, radius);
        }
        for (int x = 0; x < source.size.width; ++x) {
            blurLine(horizontal.at(x, 0) + c, result.at(x, 0) + c, source.size.height,
                     static_cast<std::ptrdiff_t>(source.size.width) * source.channels, radius);
        }
    }
    return result;
}

void sampleRow(const Plane& plane, int channel, Size target, int y, float* out) {
    const float scaleY = static_cast<float>(plane.size.height) / static_cast<float>(target.height);
    const float scaleX = static_cast<float>(plane.size.width) / static_cast<float>(target.width);
    const float sourceY = std::clamp((static_cast<float>(y) + 0.5f) * scaleY - 0.5f, 0.0f,
                                     static_cast<float>(plane.size.height - 1));
    const int top = static_cast<int>(sourceY);
    const int bottom = std::min(top + 1, plane.size.height - 1);
    const float down = sourceY - static_cast<float>(top);
    const float* upper = plane.at(0, top) + channel;
    const float* lower = plane.at(0, bottom) + channel;
    for (int x = 0; x < target.width; ++x) {
        const float sourceX = std::clamp((static_cast<float>(x) + 0.5f) * scaleX - 0.5f, 0.0f,
                                         static_cast<float>(plane.size.width - 1));
        const int left = static_cast<int>(sourceX);
        const int right = std::min(left + 1, plane.size.width - 1);
        const float across = sourceX - static_cast<float>(left);
        const float a = std::lerp(upper[left * plane.channels], upper[right * plane.channels], across);
        const float b = std::lerp(lower[left * plane.channels], lower[right * plane.channels], across);
        out[x] = std::lerp(a, b, down);
    }
}

} // namespace transparent
