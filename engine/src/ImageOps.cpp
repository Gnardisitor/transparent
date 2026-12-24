#include "transparent/ImageOps.h"

#include "Parallel.h"
#include "Pixels.h"
#include "Plane.h"
#include "transparent/Error.h"

#include <atomic>
#include <cmath>
#include <numbers>
#include <vector>

namespace transparent {

namespace {

constexpr int kWideRadius = 30;
constexpr int kFineRadius = 3;
constexpr int kMargin = kWideRadius + kFineRadius;
constexpr int kBlockSize = 256;

struct Layers {
    Plane foreground;
    Plane background;
};

// Approximate Fast Foreground Colour Estimation, https://ieeexplore.ieee.org/document/9506164
Layers estimateLayers(const Plane& image, const Layers& guess, const Plane& alpha, int radius) {
    constexpr float epsilon = 1e-5f;
    Plane weightedForeground = guess.foreground;
    Plane weightedBackground = guess.background;
    for (std::size_t i = 0; i < alpha.values.size(); ++i) {
        for (int c = 0; c < 3; ++c) {
            weightedForeground.values[i * 3 + c] *= alpha.values[i];
            weightedBackground.values[i * 3 + c] *= 1.0f - alpha.values[i];
        }
    }
    const Plane blurredAlpha = boxBlur(alpha, radius);
    Layers result{boxBlur(weightedForeground, radius), boxBlur(weightedBackground, radius)};
    for (std::size_t i = 0; i < alpha.values.size(); ++i) {
        const float a = alpha.values[i];
        for (int c = 0; c < 3; ++c) {
            float& foreground = result.foreground.values[i * 3 + c];
            float& background = result.background.values[i * 3 + c];
            foreground /= blurredAlpha.values[i] + epsilon;
            background /= 1.0f - blurredAlpha.values[i] + epsilon;
            const float residual =
                image.values[i * 3 + c] - a * foreground - (1.0f - a) * background;
            foreground = std::clamp(foreground + a * residual, 0.0f, 1.0f);
        }
    }
    return result;
}

bool hasEdge(ImageView mask, int left, int top, int right, int bottom) {
    const std::uint8_t first = rowOf(mask, top)[left];
    if (first > 0 && first < 255) {
        return true;
    }
    for (int y = top; y < bottom; ++y) {
        const std::uint8_t* row = mask.data + y * mask.stride;
        if (std::any_of(row + left, row + right, [&](int a) { return a != first; })) {
            return true;
        }
    }
    return false;
}

void cleanEdges(ImageView image, ImageView mask, int left, int top, int right, int bottom,
                Image& output) {
    const int regionLeft = std::max(left - kMargin, 0);
    const int regionTop = std::max(top - kMargin, 0);
    const Size region{std::min(right + kMargin, image.size.width) - regionLeft,
                      std::min(bottom + kMargin, image.size.height) - regionTop};

    Plane colour(region, 3);
    readRgb(image, regionLeft, regionTop, region, colour.values.data());
    Plane alpha(region, 1);
    for (int y = 0; y < region.height; ++y) {
        const std::uint8_t* row = mask.data + (regionTop + y) * mask.stride;
        for (int x = 0; x < region.width; ++x) {
            *alpha.at(x, y) = readChannel(row, regionLeft + x, 1);
        }
    }

    Layers layers = estimateLayers(colour, {colour, colour}, alpha, kWideRadius);
    layers = estimateLayers(colour, layers, alpha, kFineRadius);

    const int bytes = bytesPerChannel(output.format());
    for (int y = top; y < bottom; ++y) {
        const std::uint8_t* maskRow = mask.data + y * mask.stride;
        std::uint8_t* target = output.row(y);
        for (int x = left; x < right; ++x) {
            if (maskRow[x] == 255) {
                continue;
            }
            const float* clean = layers.foreground.at(x - regionLeft, y - regionTop);
            for (int c = 0; c < 3; ++c) {
                writeChannel(target, x * 4 + c, bytes, clean[c]);
            }
        }
    }
}

} // namespace

Image cutOut(ImageView image, ImageView mask) {
    requireMask(mask, image.size);
    const int channels = channelCount(image.format);
    const int bytes = bytesPerChannel(image.format);
    Image output(image.size, bytes == 2 ? PixelFormat::Rgba16 : PixelFormat::Rgba8);

    parallelRanges(image.size.height, [&](int begin, int end) {
        for (int y = begin; y < end; ++y) {
            const std::uint8_t* source = rowOf(image, y);
            const std::uint8_t* maskRow = rowOf(mask, y);
            std::uint8_t* target = output.row(y);
            std::memset(target, 0, static_cast<std::size_t>(output.stride()));
            for (int x = 0; x < image.size.width; ++x) {
                if (maskRow[x] == 0) {
                    continue;
                }
                for (int c = 0; c < 3; ++c) {
                    std::memcpy(target + (x * 4 + c) * bytes,
                                source + (x * channels + (channels == 1 ? 0 : c)) * bytes,
                                static_cast<std::size_t>(bytes));
                }
                const float existing = channels == 4 ? readChannel(source, x * 4 + 3, bytes) : 1.0f;
                writeChannel(target, x * 4 + 3, bytes, existing * readChannel(maskRow, x, 1));
            }
        }
    });

    const int columns = (image.size.width + kBlockSize - 1) / kBlockSize;
    const int rows = (image.size.height + kBlockSize - 1) / kBlockSize;
    std::atomic<int> next = 0;
    parallelRanges(columns * rows, [&](int, int) {
        // Blocks with edges cluster together, so threads take them one by one
        for (int i = next++; i < columns * rows; i = next++) {
            const int left = i % columns * kBlockSize;
            const int top = i / columns * kBlockSize;
            const int right = std::min(left + kBlockSize, image.size.width);
            const int bottom = std::min(top + kBlockSize, image.size.height);
            if (hasEdge(mask, left, top, right, bottom)) {
                cleanEdges(image, mask, left, top, right, bottom, output);
            }
        }
    });
    return output;
}

Image flatten(ImageView image, Colour colour) {
    if (channelCount(image.format) != 4) {
        throw Error("only an image with an alpha channel can be flattened");
    }
    const int bytes = bytesPerChannel(image.format);
    Image output(image.size, bytes == 2 ? PixelFormat::Rgb16 : PixelFormat::Rgb8);
    parallelRanges(image.size.height, [&](int begin, int end) {
        for (int y = begin; y < end; ++y) {
            const std::uint8_t* source = rowOf(image, y);
            std::uint8_t* target = output.row(y);
            for (int x = 0; x < image.size.width; ++x) {
                const float alpha = readChannel(source, x * 4 + 3, bytes);
                for (int c = 0; c < 3; ++c) {
                    const float behind = static_cast<float>(colour[c]) / 255.0f;
                    writeChannel(target, x * 3 + c, bytes,
                                 std::lerp(behind, readChannel(source, x * 4 + c, bytes), alpha));
                }
            }
        }
    });
    return output;
}

namespace {

struct Filter {
    int first = 0;
    std::vector<float> weights;
};

// Lanczos, widened when shrinking so that no source pixel is skipped
std::vector<Filter> filters(int source, int target) {
    constexpr float lobes = 3.0f;
    const float ratio = static_cast<float>(source) / static_cast<float>(target);
    const float width = std::max(ratio, 1.0f);
    const auto sinc = [](float x) {
        const float t = std::numbers::pi_v<float> * x;
        return std::abs(t) < 1e-5f ? 1.0f : std::sin(t) / t;
    };
    std::vector<Filter> result(static_cast<std::size_t>(target));
    for (int i = 0; i < target; ++i) {
        const float centre = (static_cast<float>(i) + 0.5f) * ratio - 0.5f;
        const int first = static_cast<int>(std::ceil(centre - lobes * width));
        const int last = static_cast<int>(std::floor(centre + lobes * width));
        Filter& filter = result[i];
        filter.first = std::max(first, 0);
        filter.weights.assign(static_cast<std::size_t>(std::min(last, source - 1) - filter.first + 1),
                              0.0f);
        float sum = 0.0f;
        for (int j = first; j <= last; ++j) {
            const float x = (static_cast<float>(j) - centre) / width;
            const float weight = std::abs(x) < lobes ? sinc(x) * sinc(x / lobes) : 0.0f;
            filter.weights[std::clamp(j, 0, source - 1) - filter.first] += weight;
            sum += weight;
        }
        for (float& weight : filter.weights) {
            weight /= sum;
        }
    }
    return result;
}

} // namespace

Image resize(ImageView image, Size target) {
    Image output(target, image.format);
    if (image.size == target) {
        return Image::copyOf(image);
    }
    const int channels = channelCount(image.format);
    const int bytes = bytesPerChannel(image.format);
    const int rowLength = image.size.width * channels;
    const std::vector<Filter> across = filters(image.size.width, target.width);
    const std::vector<Filter> down = filters(image.size.height, target.height);

    parallelRanges(target.height, [&](int begin, int end) {
        std::vector<float> line(static_cast<std::size_t>(rowLength));
        for (int y = begin; y < end; ++y) {
            std::fill(line.begin(), line.end(), 0.0f);
            for (std::size_t j = 0; j < down[y].weights.size(); ++j) {
                const float weight = down[y].weights[j];
                const std::uint8_t* source = rowOf(image, down[y].first + static_cast<int>(j));
                if (channels == 4) {
                    // Transparent pixels must not add their hidden colour
                    for (int x = 0; x < image.size.width; ++x) {
                        const float alpha = weight * readChannel(source, x * 4 + 3, bytes);
                        for (int c = 0; c < 3; ++c) {
                            line[x * 4 + c] += alpha * readChannel(source, x * 4 + c, bytes);
                        }
                        line[x * 4 + 3] += alpha;
                    }
                } else {
                    for (int i = 0; i < rowLength; ++i) {
                        line[i] += weight * readChannel(source, i, bytes);
                    }
                }
            }
            std::uint8_t* out = output.row(y);
            for (int x = 0; x < target.width; ++x) {
                float sum[4] = {};
                const float* source = line.data() + static_cast<std::ptrdiff_t>(across[x].first) * channels;
                for (const float weight : across[x].weights) {
                    for (int c = 0; c < channels; ++c) {
                        sum[c] += weight * *source++;
                    }
                }
                if (channels == 4 && sum[3] > 1e-4f) {
                    for (int c = 0; c < 3; ++c) {
                        sum[c] /= sum[3];
                    }
                }
                for (int c = 0; c < channels; ++c) {
                    writeChannel(out, x * channels + c, bytes, sum[c]);
                }
            }
        }
    });
    return output;
}

Image blend(ImageView a, ImageView b, float amount) {
    if (a.size != b.size || a.format != b.format) {
        throw Error("only images of the same size and format can be blended");
    }
    const int bytes = bytesPerChannel(a.format);
    const int rowLength = a.size.width * channelCount(a.format);
    Image output(a.size, a.format);
    parallelRanges(a.size.height, [&](int begin, int end) {
        for (int y = begin; y < end; ++y) {
            const std::uint8_t* first = rowOf(a, y);
            const std::uint8_t* second = rowOf(b, y);
            for (int i = 0; i < rowLength; ++i) {
                writeChannel(output.row(y), i, bytes,
                             std::lerp(readChannel(first, i, bytes), readChannel(second, i, bytes),
                                       amount));
            }
        }
    });
    return output;
}

Image withAlpha(ImageView colour, ImageView alpha) {
    if (channelCount(alpha.format) != 4) {
        throw Error("the alpha source has no alpha channel");
    }
    const int colourChannels = channelCount(colour.format);
    const int colourBytes = bytesPerChannel(colour.format);
    const int alphaBytes = bytesPerChannel(alpha.format);
    Image single(alpha.size, alphaBytes == 2 ? PixelFormat::Rgb16 : PixelFormat::Gray8);
    const int singleChannels = channelCount(single.format());
    for (int y = 0; y < alpha.size.height; ++y) {
        for (int x = 0; x < alpha.size.width; ++x) {
            const float value = readChannel(rowOf(alpha, y), x * 4 + 3, alphaBytes);
            for (int c = 0; c < singleChannels; ++c) {
                writeChannel(single.row(y), x * singleChannels + c, alphaBytes, value);
            }
        }
    }
    if (single.size() != colour.size) {
        single = resize(single, colour.size);
    }
    Image output(colour.size, colourBytes == 2 ? PixelFormat::Rgba16 : PixelFormat::Rgba8);
    parallelRanges(colour.size.height, [&](int begin, int end) {
        for (int y = begin; y < end; ++y) {
            const std::uint8_t* source = rowOf(colour, y);
            std::uint8_t* target = output.row(y);
            for (int x = 0; x < colour.size.width; ++x) {
                for (int c = 0; c < 3; ++c) {
                    writeChannel(target, x * 4 + c, colourBytes,
                                 readChannel(source, x * colourChannels + (colourChannels == 1 ? 0 : c),
                                             colourBytes));
                }
                writeChannel(target, x * 4 + 3, colourBytes,
                             readChannel(single.row(y), x * singleChannels, alphaBytes));
            }
        }
    });
    return output;
}

} // namespace transparent
