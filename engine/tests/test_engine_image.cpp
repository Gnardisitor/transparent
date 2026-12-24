#include "Check.h"

#include "Pixels.h"
#include "Tiling.h"
#include "transparent/Error.h"
#include "transparent/ImageOps.h"

#include <cmath>

using namespace transparent;

namespace {

Image noise(Size size, PixelFormat format) {
    Image image(size, format);
    unsigned state = 1;
    for (int y = 0; y < size.height; ++y) {
        for (std::ptrdiff_t i = 0; i < image.stride(); ++i) {
            state = state * 1103515245u + 12345u;
            image.row(y)[i] = static_cast<std::uint8_t>(state >> 16);
        }
    }
    return image;
}

bool samePixels(const Image& a, const Image& b) {
    if (a.size() != b.size() || a.format() != b.format()) {
        return false;
    }
    for (int y = 0; y < a.size().height; ++y) {
        if (std::memcmp(a.row(y), b.row(y), static_cast<std::size_t>(a.stride())) != 0) {
            return false;
        }
    }
    return true;
}

void tilesRebuildTheImage() {
    for (const PixelFormat format : {PixelFormat::Rgb8, PixelFormat::Rgb16}) {
        for (const Size size : {Size{1, 1}, Size{20, 90}, Size{128, 128}, Size{129, 127},
                                Size{700, 451}, Size{90, 1000}}) {
            const Image image = noise(size, format);
            const TileLayout layout(size, 128, 16);
            TileCanvas canvas(layout, Image(size, format));
            std::vector<float> tile(128 * 128 * 3);
            for (int i = canvas.nextTile(0.3f, 0.8f); i >= 0; i = canvas.nextTile(0.3f, 0.8f)) {
                readPlanarRgb(image, layout.left(i), layout.top(i), {128, 128}, tile.data());
                canvas.add(i, tile.data());
            }
            CHECK(samePixels(canvas.finish(), image));
        }
    }
}

void paddedRowsAreSkipped() {
    const Image padded = noise({40, 9}, PixelFormat::Rgb8);
    ImageView view = padded;
    view.size.width = 33;
    const Image tight = Image::copyOf(view);
    for (int y = 0; y < 9; ++y) {
        CHECK(std::memcmp(tight.row(y), padded.row(y), 33 * 3) == 0);
    }
    const Image mask = noise({33, 9}, PixelFormat::Gray8);
    CHECK(samePixels(cutOut(view, mask), cutOut(tight, mask)));
}

void cutOutKeepsOpaqueColours() {
    const Image image = noise({300, 280}, PixelFormat::Rgba16);
    Image mask(image.size(), PixelFormat::Gray8);
    for (int y = 0; y < 280; ++y) {
        std::memset(mask.row(y), y < 140 ? 255 : 0, 300);
    }
    const Image result = cutOut(image, mask);
    CHECK(result.format() == PixelFormat::Rgba16);
    for (int y = 0; y < 280; ++y) {
        for (int x = 0; x < 300; ++x) {
            for (int c = 0; y < 140 && c < 3; ++c) {
                CHECK(readChannel(result.row(y), x * 4 + c, 2) ==
                      readChannel(image.row(y), x * 4 + c, 2));
            }
            const float expected = y < 140 ? readChannel(image.row(y), x * 4 + 3, 2) : 0.0f;
            CHECK(readChannel(result.row(y), x * 4 + 3, 2) == expected);
        }
    }
}

// A red subject over a green background, with a soft edge that spans two blocks
// Without cleanup the edge is up to 0.73 off
void cutOutRemovesOldBackground() {
    const Size size{520, 300};
    Image image(size, PixelFormat::Rgb8);
    Image mask(size, PixelFormat::Gray8);
    for (int y = 0; y < size.height; ++y) {
        for (int x = 0; x < size.width; ++x) {
            const float alpha = std::clamp((262.0f - static_cast<float>(x)) / 12.0f, 0.0f, 1.0f);
            writeChannel(mask.row(y), x, 1, alpha);
            const float stored = readChannel(mask.row(y), x, 1);
            writeChannel(image.row(y), x * 3, 1, 0.8f * stored);
            writeChannel(image.row(y), x * 3 + 1, 1, 0.8f * (1.0f - stored));
            writeChannel(image.row(y), x * 3 + 2, 1, 0.1f);
        }
    }
    const Image result = cutOut(image, mask);
    constexpr float tolerance = 0.08f;
    for (int y = 0; y < size.height; ++y) {
        for (int x = 0; x < size.width; ++x) {
            CHECK(readChannel(result.row(y), x * 4 + 1, 1) < tolerance); // also where it is hidden
            if (mask.row(y)[x] > 0) {
                CHECK(std::abs(readChannel(result.row(y), x * 4, 1) - 0.8f) < tolerance);
                CHECK(std::abs(readChannel(result.row(y), x * 4 + 2, 1) - 0.1f) < tolerance);
            }
        }
    }
}

Image solid(Size size, PixelFormat format, std::initializer_list<int> pixel) {
    Image image(size, format);
    for (int y = 0; y < size.height; ++y) {
        for (std::ptrdiff_t i = 0; i < image.stride(); ++i) {
            image.row(y)[i] = static_cast<std::uint8_t>(pixel.begin()[i % pixel.size()]);
        }
    }
    return image;
}

void resizeKeepsColours() {
    const Image grey = solid({301, 200}, PixelFormat::Rgb8, {90, 120, 200});
    for (const Size size : {Size{40, 30}, Size{301, 199}, Size{640, 480}, Size{1, 1}}) {
        CHECK(samePixels(resize(grey, size), solid(size, PixelFormat::Rgb8, {90, 120, 200})));
    }
    // Green that is fully transparent must not leak into the visible red half
    Image half = solid({200, 100}, PixelFormat::Rgba8, {255, 0, 0, 255});
    for (int y = 0; y < 100; ++y) {
        for (int x = 100; x < 200; ++x) {
            const std::uint8_t hidden[] = {0, 255, 0, 0};
            std::memcpy(half.row(y) + x * 4, hidden, 4);
        }
    }
    const Image small = resize(half, {51, 25});
    for (int x = 0; x < 51; ++x) {
        const std::uint8_t* pixel = small.row(12) + x * 4;
        CHECK(pixel[3] == 0 || pixel[1] == 0);
    }
}

void flattenAndBlend() {
    const Image half = solid({9, 7}, PixelFormat::Rgba8, {200, 100, 0, 51});
    CHECK(samePixels(flatten(half, {0, 0, 255}), solid({9, 7}, PixelFormat::Rgb8, {40, 20, 204})));
    const Image dark = solid({9, 7}, PixelFormat::Rgb8, {0, 10, 20});
    const Image light = solid({9, 7}, PixelFormat::Rgb8, {100, 110, 120});
    CHECK(samePixels(blend(dark, light, 0.5f), solid({9, 7}, PixelFormat::Rgb8, {50, 60, 70})));
    CHECK(samePixels(withAlpha(dark, half), solid({9, 7}, PixelFormat::Rgba8, {0, 10, 20, 51})));
}

void blurKeepsSubjectOutOfBackground() {
    const Size size{400, 300};
    Image image = solid(size, PixelFormat::Rgb8, {0, 0, 200});
    Image mask = solid(size, PixelFormat::Gray8, {0});
    for (int y = 100; y < 200; ++y) {
        for (int x = 150; x < 250; ++x) {
            const std::uint8_t red[] = {255, 0, 0};
            std::memcpy(image.row(y) + x * 3, red, 3);
            mask.row(y)[x] = 255;
        }
    }
    // A flat background stays flat, so any change is colour leaking out of the subject
    const Image blurred = blurBackground(image, mask, {}, 1.0f);
    for (int y = 0; y < size.height; ++y) {
        for (std::ptrdiff_t i = 0; i < image.stride(); ++i) {
            CHECK(std::abs(blurred.row(y)[i] - image.row(y)[i]) <= 1);
        }
    }
    CHECK(samePixels(blurBackground(image, mask, {}, 0.0f), image));

    const Image busy = noise(size, PixelFormat::Rgb8);
    const Image nothing = solid(size, PixelFormat::Gray8, {0});
    const Image far = blurBackground(busy, nothing, solid({64, 64}, PixelFormat::Gray8, {0}), 1.0f);
    CHECK(!samePixels(far, busy));
    const Image everything = solid(size, PixelFormat::Gray8, {255});
    CHECK(samePixels(blurBackground(busy, everything, {}, 1.0f), busy));
}

void badInputIsRejected() {
    CHECK_THROWS(Error, Image({0, 5}, PixelFormat::Rgb8));
    const Image image = noise({8, 8}, PixelFormat::Rgb8);
    CHECK_THROWS(Error, cutOut(image, Image({8, 7}, PixelFormat::Gray8)));
    CHECK_THROWS(Error, cutOut(image, image));
}

} // namespace

int main() {
    tilesRebuildTheImage();
    paddedRowsAreSkipped();
    cutOutKeepsOpaqueColours();
    cutOutRemovesOldBackground();
    resizeKeepsColours();
    flattenAndBlend();
    blurKeepsSubjectOutOfBackground();
    badInputIsRejected();
}
