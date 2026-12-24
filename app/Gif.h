#pragma once

#include <QImage>
#include <QImageReader>
#include <QSaveFile>
#include <QString>

#include <array>
#include <cstdint>
#include <optional>
#include <unordered_map>
#include <vector>

// Animated GIFs, one frame in memory at a time. Qt decodes but cannot encode.
namespace Gif {

struct Frame {
    QImage image;
    int delay = 10; // hundredths of a second
};

bool isAnimated(const QString& path);

class Reader {
public:
    explicit Reader(const QString& path) : reader_(path) {}

    int count() const { return reader_.imageCount(); }
    std::optional<Frame> next();

private:
    QImageReader reader_;
};

// Each frame has its own palette. Alpha is on or off, split at one half.
class Writer {
public:
    explicit Writer(const QString& path);

    // Failures throw transparent::Error, the file only appears after finish
    void add(const Frame& frame);
    void finish();

private:
    using Rgb = std::array<std::uint8_t, 3>;

    void start(QSize size);
    void writePalette(const QImage& frame);
    int nearestColour(Rgb colour);
    void writeWord(int value);
    void writePixels(const std::vector<std::uint8_t>& pixels);
    [[noreturn]] void fail(const QString& reason) const;

    QSaveFile file_;
    QSize size_;
    std::vector<Rgb> palette_;
    std::unordered_map<std::uint32_t, int> nearest_;
};

} // namespace Gif
