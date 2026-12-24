#include "transparent/Image.h"

#include "transparent/Error.h"

#include <cstring>
#include <new>

namespace transparent {

int channelCount(PixelFormat format) {
    switch (format) {
        case PixelFormat::Gray8: return 1;
        case PixelFormat::Rgb8:
        case PixelFormat::Rgb16: return 3;
        case PixelFormat::Rgba8:
        case PixelFormat::Rgba16: return 4;
    }
    throw Error("invalid pixel format");
}

int bytesPerChannel(PixelFormat format) {
    return format == PixelFormat::Rgb16 || format == PixelFormat::Rgba16 ? 2 : 1;
}

Image::Image(Size size, PixelFormat format) : size_(size), format_(format) {
    if (size.width <= 0 || size.height <= 0) {
        throw Error("image size must be positive");
    }
    try {
        pixels_ = std::make_unique_for_overwrite<std::uint8_t[]>(
            static_cast<std::size_t>(stride()) * size.height);
    } catch (const std::bad_alloc&) {
        throw OutOfMemory("not enough memory for the image");
    }
}

Image Image::copyOf(ImageView source) {
    Image copy(source.size, source.format);
    for (int y = 0; y < source.size.height; ++y) {
        std::memcpy(copy.row(y), source.data + y * source.stride,
                    static_cast<std::size_t>(copy.stride()));
    }
    return copy;
}

std::ptrdiff_t Image::stride() const {
    return static_cast<std::ptrdiff_t>(size_.width) * channelCount(format_) *
           bytesPerChannel(format_);
}

std::uint8_t* Image::row(int y) {
    return pixels_.get() + y * stride();
}

const std::uint8_t* Image::row(int y) const {
    return pixels_.get() + y * stride();
}

ImageView Image::view() const {
    return {pixels_.get(), size_, stride(), format_};
}

} // namespace transparent
