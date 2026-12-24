#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>

namespace transparent {

struct Size {
    int width = 0;
    int height = 0;

    bool operator==(const Size&) const = default;
};

// sRGB encoded, straight alpha, 16-bit channels in native byte order
enum class PixelFormat { Gray8, Rgb8, Rgba8, Rgb16, Rgba16 };

int channelCount(PixelFormat format);
int bytesPerChannel(PixelFormat format);

// Non-owning, the pixels must outlive the view
struct ImageView {
    const std::uint8_t* data = nullptr;
    Size size;
    std::ptrdiff_t stride = 0; // bytes per row, padding allowed
    PixelFormat format = PixelFormat::Rgba8;
};

// Move-only so that large copies are always explicit
class Image {
public:
    Image() = default;
    Image(Size size, PixelFormat format);

    static Image copyOf(ImageView source);

    bool empty() const { return !pixels_; }
    Size size() const { return size_; }
    PixelFormat format() const { return format_; }
    std::ptrdiff_t stride() const;

    std::uint8_t* row(int y);
    const std::uint8_t* row(int y) const;

    ImageView view() const;
    operator ImageView() const { return view(); }

private:
    std::unique_ptr<std::uint8_t[]> pixels_;
    Size size_;
    PixelFormat format_ = PixelFormat::Rgba8;
};

} // namespace transparent
