#include "Parallel.h"
#include "Pixels.h"
#include "Plane.h"
#include "transparent/Error.h"
#include "transparent/ImageOps.h"

#include <array>
#include <cmath>

namespace transparent {

namespace {

constexpr int kLevels = 4;
constexpr float kMaxRadius = 0.05f; // of the shorter side
constexpr int kDiscRadius = 10;     // in pixels of the reduced image each disc runs on
constexpr float kNearestBlur = 0.35f;

float toLinear(float value) {
    return value * value;
}

float toEncoded(float value) {
    return std::sqrt(std::max(value, 0.0f));
}

// Linear colour times how much of the pixel is background, plus that weight
Plane reduceBackground(ImageView image, ImageView mask, Size target) {
    Plane result(target, 4);
    parallelRanges(target.height, [&](int begin, int end) {
        std::vector<float> rgb(static_cast<std::size_t>(image.size.width) * 3);
        std::vector<float> counts(static_cast<std::size_t>(target.width));
        for (int y = begin; y < end; ++y) {
            const auto edge = [](int i, int from, int to) {
                return static_cast<int>(static_cast<long long>(i) * from / to);
            };
            const int top = edge(y, image.size.height, target.height);
            const int bottom = std::max(edge(y + 1, image.size.height, target.height), top + 1);
            std::fill(counts.begin(), counts.end(), 0.0f);
            for (int sourceY = top; sourceY < bottom; ++sourceY) {
                readRgb(image, 0, sourceY, {image.size.width, 1}, rgb.data());
                const std::uint8_t* maskRow = rowOf(mask, sourceY);
                for (int x = 0; x < image.size.width; ++x) {
                    const int column = edge(x, target.width, image.size.width);
                    // Squared so that soft edges, which still contain the subject, count for little
                    const float share = 1.0f - readChannel(maskRow, x, 1);
                    const float weight = share * share;
                    float* cell = result.at(column, y);
                    for (int c = 0; c < 3; ++c) {
                        cell[c] += weight * toLinear(rgb[x * 3 + c]);
                    }
                    cell[3] += weight;
                    counts[column] += 1.0f;
                }
            }
            for (int x = 0; x < target.width; ++x) {
                for (int c = 0; c < 4; ++c) {
                    result.at(x, y)[c] /= std::max(counts[x], 1.0f);
                }
            }
        }
    });
    return result;
}

// Averages over a disc, ignoring the subject, and returns encoded RGB
Plane discBlur(const Plane& source, float radius) {
    const int reach = static_cast<int>(std::ceil(radius));
    std::vector<int> halfWidths;
    for (int dy = -reach; dy <= reach; ++dy) {
        const float square = (radius + 0.5f) * (radius + 0.5f) - static_cast<float>(dy * dy);
        halfWidths.push_back(square < 0.0f ? -1 : static_cast<int>(std::sqrt(square)));
    }

    // Running sums turn each row of the disc into one subtraction
    Plane sums({source.size.width + 1, source.size.height}, 4);
    for (int y = 0; y < source.size.height; ++y) {
        for (int x = 0; x < source.size.width; ++x) {
            for (int c = 0; c < 4; ++c) {
                sums.at(x + 1, y)[c] = sums.at(x, y)[c] + source.at(x, y)[c];
            }
        }
    }
    Plane result(source.size, 3);
    parallelRanges(source.size.height, [&](int begin, int end) {
        for (int y = begin; y < end; ++y) {
            for (int x = 0; x < source.size.width; ++x) {
                float total[4] = {};
                for (int dy = -reach; dy <= reach; ++dy) {
                    const int half = halfWidths[dy + reach];
                    const int row = y + dy;
                    if (half < 0 || row < 0 || row >= source.size.height) {
                        continue;
                    }
                    const float* low = sums.at(std::max(x - half, 0), row);
                    const float* high = sums.at(std::min(x + half + 1, source.size.width), row);
                    for (int c = 0; c < 4; ++c) {
                        total[c] += high[c] - low[c];
                    }
                }
                const bool covered = total[3] < 1e-3f;
                for (int c = 0; c < 3; ++c) {
                    result.at(x, y)[c] = covered ? -1.0f : toEncoded(total[c] / total[3]);
                }
            }
        }
    });
    return result;
}

// The middle of a large subject has no background in reach, spread the nearest colours inwards
void fillHoles(Plane& plane) {
    std::vector<int> open;
    for (int i = 0; i < plane.size.width * plane.size.height; ++i) {
        if (plane.values[static_cast<std::size_t>(i) * 3] < 0.0f) {
            open.push_back(i);
        }
    }
    while (!open.empty()) {
        std::vector<int> later;
        std::vector<std::pair<int, std::array<float, 3>>> found;
        for (const int i : open) {
            const int x = i % plane.size.width;
            const int y = i / plane.size.width;
            std::array<float, 3> sum{};
            int count = 0;
            for (const auto& [dx, dy] : {std::pair{-1, 0}, {1, 0}, {0, -1}, {0, 1}}) {
                const int nx = x + dx;
                const int ny = y + dy;
                if (nx < 0 || ny < 0 || nx >= plane.size.width || ny >= plane.size.height ||
                    plane.at(nx, ny)[0] < 0.0f) {
                    continue;
                }
                for (int c = 0; c < 3; ++c) {
                    sum[c] += plane.at(nx, ny)[c];
                }
                ++count;
            }
            if (count == 0) {
                later.push_back(i);
                continue;
            }
            for (float& value : sum) {
                value /= static_cast<float>(count);
            }
            found.emplace_back(i, sum);
        }
        if (found.empty()) {
            break; // the subject covers everything, so none of this is visible
        }
        for (const auto& [i, colour] : found) {
            std::copy(colour.begin(), colour.end(),
                      plane.values.begin() + static_cast<std::ptrdiff_t>(i) * 3);
        }
        open = std::move(later);
    }
}

// How far out of focus each pixel is from 0 to 1, at the depth map's size
Plane focusMap(ImageView depth, ImageView mask) {
    Plane result(depth.size, 1);
    double subject = 0.0;
    double weight = 0.0;
    for (int y = 0; y < depth.size.height; ++y) {
        for (int x = 0; x < depth.size.width; ++x) {
            const float value = readChannel(rowOf(depth, y), x, 1);
            *result.at(x, y) = value;
            const int maskX = x * mask.size.width / depth.size.width;
            const int maskY = y * mask.size.height / depth.size.height;
            const float share = readChannel(rowOf(mask, maskY), maskX, 1);
            subject += static_cast<double>(share * value);
            weight += static_cast<double>(share);
        }
    }
    const float focus = weight > 0.0 ? static_cast<float>(subject / weight) : 1.0f;
    const float range = std::max({focus, 1.0f - focus, 0.05f});
    for (float& value : result.values) {
        const float distance = std::min(std::abs(value - focus) / range, 1.0f);
        value = std::lerp(kNearestBlur, 1.0f, std::sqrt(distance));
    }
    return boxBlur(result, 2);
}

} // namespace

Image blurBackground(ImageView image, ImageView mask, ImageView depth, float strength) {
    requireMask(mask, image.size);
    const float radius = std::clamp(strength, 0.0f, 1.0f) * kMaxRadius *
                         static_cast<float>(std::min(image.size.width, image.size.height));
    if (radius < 0.5f) {
        return Image::copyOf(image);
    }

    std::array<Plane, kLevels> levels;
    for (int i = 0; i < kLevels; ++i) {
        const float levelRadius = radius * static_cast<float>(i + 1) / kLevels;
        const float reduction = std::max(levelRadius / kDiscRadius, 1.0f);
        const Size small{
            std::max(1, static_cast<int>(static_cast<float>(image.size.width) / reduction)),
            std::max(1, static_cast<int>(static_cast<float>(image.size.height) / reduction))};
        levels[i] = discBlur(reduceBackground(image, mask, small), levelRadius / reduction);
        fillHoles(levels[i]);
    }
    Plane focus;
    if (depth.data) {
        focus = focusMap(depth, mask);
    }

    const int channels = channelCount(image.format);
    const int bytes = bytesPerChannel(image.format);
    Image output = Image::copyOf(image);
    parallelRanges(image.size.height, [&](int begin, int end) {
        const auto width = static_cast<std::size_t>(image.size.width);
        std::vector<float> blurred(width * 3 * kLevels), amount(width, 1.0f);
        for (int y = begin; y < end; ++y) {
            for (int level = 0; level < kLevels; ++level) {
                for (int c = 0; c < 3; ++c) {
                    sampleRow(levels[level], c, image.size, y,
                              blurred.data() + width * static_cast<std::size_t>(level * 3 + c));
                }
            }
            if (depth.data) {
                sampleRow(focus, 0, image.size, y, amount.data());
            }
            const std::uint8_t* source = rowOf(image, y);
            const std::uint8_t* maskRow = rowOf(mask, y);
            for (std::size_t x = 0; x < width; ++x) {
                const float subject = readChannel(maskRow, static_cast<int>(x), 1);
                const float position = std::clamp(amount[x], 0.0f, 1.0f) * kLevels - 1.0f;
                const int lower = std::clamp(static_cast<int>(position), 0, kLevels - 1);
                const int upper = std::min(lower + 1, kLevels - 1);
                const float mix = std::clamp(position - static_cast<float>(lower), 0.0f, 1.0f);
                for (int c = 0; c < std::min(channels, 3); ++c) {
                    const int index = static_cast<int>(x) * channels + c;
                    const float behind =
                        std::lerp(blurred[width * static_cast<std::size_t>(lower * 3 + c) + x],
                                  blurred[width * static_cast<std::size_t>(upper * 3 + c) + x], mix);
                    writeChannel(output.row(y), index, bytes,
                                 std::lerp(behind, readChannel(source, index, bytes), subject));
                }
            }
        }
    });
    return output;
}

} // namespace transparent
