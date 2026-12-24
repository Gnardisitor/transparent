#include "Gif.h"

#include "transparent/Error.h"

#include <QCoreApplication>
#include <QFileInfo>

#include <algorithm>
#include <limits>

namespace Gif {

namespace {

constexpr int kColourBits = 8;
constexpr int kTransparent = 255;
constexpr int kSamples = 40000;

using Rgb = std::array<std::uint8_t, 3>;

// Median cut
std::vector<Rgb> choosePalette(std::vector<Rgb> samples, int limit) {
    struct Bucket {
        std::size_t begin, end;
        int channel, range;
    };
    const auto measure = [&](std::size_t begin, std::size_t end) {
        Bucket bucket{begin, end, 0, -1};
        for (int c = 0; c < 3 && end - begin > 1; ++c) {
            const auto [low, high] = std::minmax_element(
                samples.begin() + static_cast<std::ptrdiff_t>(begin),
                samples.begin() + static_cast<std::ptrdiff_t>(end),
                [c](const Rgb& a, const Rgb& b) { return a[c] < b[c]; });
            if ((*high)[c] - (*low)[c] > bucket.range) {
                bucket.range = (*high)[c] - (*low)[c];
                bucket.channel = c;
            }
        }
        return bucket;
    };
    if (samples.empty()) {
        return {Rgb{}};
    }
    std::vector<Bucket> buckets{measure(0, samples.size())};
    while (static_cast<int>(buckets.size()) < limit) {
        const auto widest =
            std::max_element(buckets.begin(), buckets.end(),
                             [](const Bucket& a, const Bucket& b) { return a.range < b.range; });
        if (widest->range <= 0) {
            break;
        }
        const Bucket bucket = *widest;
        const std::size_t middle = bucket.begin + (bucket.end - bucket.begin) / 2;
        std::nth_element(samples.begin() + static_cast<std::ptrdiff_t>(bucket.begin),
                         samples.begin() + static_cast<std::ptrdiff_t>(middle),
                         samples.begin() + static_cast<std::ptrdiff_t>(bucket.end),
                         [c = bucket.channel](const Rgb& a, const Rgb& b) { return a[c] < b[c]; });
        *widest = measure(bucket.begin, middle);
        buckets.push_back(measure(middle, bucket.end));
    }
    std::vector<Rgb> palette;
    for (const Bucket& bucket : buckets) {
        std::array<std::size_t, 3> sum{};
        for (std::size_t i = bucket.begin; i < bucket.end; ++i) {
            for (int c = 0; c < 3; ++c) {
                sum[c] += samples[i][c];
            }
        }
        Rgb mean;
        for (int c = 0; c < 3; ++c) {
            mean[c] = static_cast<std::uint8_t>(sum[c] / (bucket.end - bucket.begin));
        }
        palette.push_back(mean);
    }
    return palette;
}

} // namespace

bool isAnimated(const QString& path) {
    QImageReader reader(path);
    return reader.format() == "gif" && reader.imageCount() > 1;
}

std::optional<Frame> Reader::next() {
    const QImage image = reader_.read();
    if (image.isNull()) {
        return std::nullopt;
    }
    const int delay = reader_.nextImageDelay() / 10;
    return Frame{image, delay > 0 ? delay : 10};
}

Writer::Writer(const QString& path) : file_(path) {
    if (!file_.open(QIODevice::WriteOnly)) {
        fail(file_.errorString());
    }
}

void Writer::fail(const QString& reason) const {
    throw transparent::Error(QCoreApplication::translate("ImageFile", "Could not save %1: %2")
                                 .arg(QFileInfo(file_.fileName()).fileName(), reason)
                                 .toStdString());
}

void Writer::writeWord(int value) {
    file_.putChar(static_cast<char>(value & 0xff));
    file_.putChar(static_cast<char>(value >> 8 & 0xff));
}

void Writer::start(QSize size) {
    size_ = size;
    if (size_.width() > 65535 || size_.height() > 65535) {
        fail(QCoreApplication::translate("ImageFile", "it is too large for a GIF"));
    }
    file_.write("GIF89a");
    writeWord(size_.width());
    writeWord(size_.height());
    file_.write(QByteArray(3, 0)); // no palette for the whole file
    file_.write(QByteArray::fromHex("21ff0b4e45545343415045322e300301000000")); // loop forever
}

void Writer::writePalette(const QImage& frame) {
    std::vector<Rgb> samples;
    const qsizetype total = static_cast<qsizetype>(size_.width()) * size_.height();
    const qsizetype step = std::max<qsizetype>(1, total / kSamples);
    for (qsizetype i = 0; i < total; i += step) {
        const uchar* pixel = frame.constScanLine(static_cast<int>(i / size_.width())) +
                             i % size_.width() * 4;
        if (pixel[3] >= 128) {
            samples.push_back({pixel[0], pixel[1], pixel[2]});
        }
    }
    palette_ = choosePalette(std::move(samples), kTransparent);
    nearest_.clear();
    for (std::size_t i = 0; i < std::size_t{1} << kColourBits; ++i) {
        const Rgb colour = i < palette_.size() ? palette_[i] : Rgb{};
        file_.write(reinterpret_cast<const char*>(colour.data()), 3);
    }
}

int Writer::nearestColour(Rgb colour) {
    const std::uint32_t key = colour[0] << 16 | colour[1] << 8 | colour[2];
    const auto [entry, isNew] = nearest_.try_emplace(key, 0);
    if (isNew) {
        int best = std::numeric_limits<int>::max();
        for (std::size_t i = 0; i < palette_.size(); ++i) {
            int distance = 0;
            for (int c = 0; c < 3; ++c) {
                const int delta = colour[c] - palette_[i][c];
                distance += delta * delta;
            }
            if (distance < best) {
                best = distance;
                entry->second = static_cast<int>(i);
            }
        }
    }
    return entry->second;
}

void Writer::add(const Frame& frame) {
    const QImage image = frame.image.convertToFormat(QImage::Format_RGBA8888);
    if (size_.isEmpty()) {
        start(image.size());
    } else if (image.size() != size_) {
        fail(QCoreApplication::translate("ImageFile", "its frames have different sizes"));
    }

    // Each frame clears the one before it, or that would show through transparent pixels
    file_.write(QByteArray::fromHex("21f90409"));
    writeWord(frame.delay);
    file_.putChar(static_cast<char>(kTransparent));
    file_.putChar(0);
    file_.putChar(0x2c);
    writeWord(0);
    writeWord(0);
    writeWord(size_.width());
    writeWord(size_.height());
    file_.putChar(static_cast<char>(0x80 | (kColourBits - 1)));
    writePalette(image);

    std::vector<std::uint8_t> pixels;
    pixels.reserve(static_cast<std::size_t>(size_.width()) * size_.height());
    for (int y = 0; y < size_.height(); ++y) {
        const uchar* row = image.constScanLine(y);
        for (int x = 0; x < size_.width(); ++x) {
            const uchar* pixel = row + x * 4;
            pixels.push_back(static_cast<std::uint8_t>(
                pixel[3] < 128 ? kTransparent : nearestColour({pixel[0], pixel[1], pixel[2]})));
        }
    }
    writePixels(pixels);
}

// LZW with GIF's variable code size and 255-byte blocks
void Writer::writePixels(const std::vector<std::uint8_t>& pixels) {
    constexpr int clearCode = 1 << kColourBits;
    constexpr int endCode = clearCode + 1;
    constexpr int maxCodes = 4096;

    QByteArray data;
    std::uint32_t bits = 0;
    int bitCount = 0;
    int codeSize = kColourBits + 1;
    const auto emitCode = [&](int code) {
        bits |= static_cast<std::uint32_t>(code) << bitCount;
        for (bitCount += codeSize; bitCount >= 8; bitCount -= 8) {
            data.append(static_cast<char>(bits & 0xff));
            bits >>= 8;
        }
    };

    std::vector<std::int16_t> children(static_cast<std::size_t>(maxCodes) << kColourBits, 0);
    int nextCode = endCode + 1;
    emitCode(clearCode);
    int prefix = pixels.front();
    for (std::size_t i = 1; i < pixels.size(); ++i) {
        std::int16_t& child =
            children[static_cast<std::size_t>(prefix) << kColourBits | pixels[i]];
        if (child) {
            prefix = child;
            continue;
        }
        emitCode(prefix);
        prefix = pixels[i];
        if (nextCode == maxCodes) {
            emitCode(clearCode);
            std::fill(children.begin(), children.end(), std::int16_t{0});
            codeSize = kColourBits + 1;
            nextCode = endCode + 1;
            continue;
        }
        if (nextCode == 1 << codeSize) {
            ++codeSize;
        }
        child = static_cast<std::int16_t>(nextCode++);
    }
    emitCode(prefix);
    emitCode(endCode);
    if (bitCount > 0) {
        data.append(static_cast<char>(bits & 0xff));
    }

    file_.putChar(static_cast<char>(kColourBits));
    for (qsizetype at = 0; at < data.size(); at += 255) {
        const QByteArray block = data.mid(at, 255);
        file_.putChar(static_cast<char>(block.size()));
        file_.write(block);
    }
    file_.putChar(0);
}

void Writer::finish() {
    file_.putChar(0x3b);
    if (!file_.commit()) {
        fail(file_.errorString());
    }
}

} // namespace Gif
