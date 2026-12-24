#include "Pixels.h"

#include "transparent/Error.h"

namespace transparent {

namespace {

template <typename Write>
void forEachRgb(ImageView image, int left, int top, Size region, const Write& write) {
    const int channels = channelCount(image.format);
    const int bytes = bytesPerChannel(image.format);
    std::size_t index = 0;
    for (int y = 0; y < region.height; ++y) {
        const std::uint8_t* row = rowOf(image, std::clamp(top + y, 0, image.size.height - 1));
        for (int x = 0; x < region.width; ++x) {
            const int sourceX = std::clamp(left + x, 0, image.size.width - 1);
            for (int c = 0; c < 3; ++c) {
                const int channel = channels == 1 ? 0 : c;
                write(index, c, readChannel(row, sourceX * channels + channel, bytes));
            }
            ++index;
        }
    }
}

} // namespace

void readRgb(ImageView image, int left, int top, Size region, float* out) {
    forEachRgb(image, left, top, region,
               [&](std::size_t i, int c, float value) { out[i * 3 + c] = value; });
}

void readPlanarRgb(ImageView image, int left, int top, Size region, float* out) {
    const std::size_t plane = static_cast<std::size_t>(region.width) * region.height;
    forEachRgb(image, left, top, region,
               [&](std::size_t i, int c, float value) { out[plane * c + i] = value; });
}

void requireMask(ImageView mask, Size size) {
    if (mask.format != PixelFormat::Gray8 || mask.size != size) {
        throw Error("the mask must be Gray8 and match the image size");
    }
}

} // namespace transparent
