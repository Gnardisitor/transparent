#include "transparent/Model.h"

#include "ModelFile.h"
#include "Parallel.h"
#include "Pixels.h"
#include "Plane.h"
#include "RuntimeImpl.h"
#include "Tiling.h"
#include "transparent/Error.h"
#include "transparent/ImageOps.h"

#include <array>
#include <charconv>
#include <chrono>
#include <thread>

namespace transparent {

namespace {

constexpr int kSupportedFormat = 1;
constexpr int kTileOverlap = 32;
constexpr int kMatteOverlap = 64;
constexpr int kFillMargin = 4; // model pixels around a painted area, its shadow or rim would grow back
constexpr int kLargestMatte = 2048; // on larger images a tile shows too little to tell hair from leaves
constexpr std::chrono::milliseconds kPartialInterval(250);
constexpr long long kLargestPartial = 64'000'000; // pixels, more would need too much memory

using Metadata = std::map<std::string, std::string>;

std::string text(const Metadata& metadata, const std::string& key) {
    const auto found = metadata.find("transparent." + key);
    if (found == metadata.end()) {
        throw ModelError("the file was not prepared for this program");
    }
    return found->second;
}

int number(const Metadata& metadata, const std::string& key, int low, int high) {
    const std::string value = text(metadata, key);
    int result = 0;
    const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), result);
    if (error != std::errc() || end != value.data() + value.size() || result < low ||
        result > high) {
        throw ModelError("the model has an invalid " + key + ": " + value);
    }
    return result;
}

Task parseTask(const std::string& name) {
    static const std::map<std::string, Task> tasks{{"segment", Task::Segment},
                                                   {"matte", Task::Matte},
                                                   {"restore", Task::Restore},
                                                   {"upscale", Task::Upscale},
                                                   {"inpaint", Task::Inpaint},
                                                   {"depth", Task::Depth}};
    const auto found = tasks.find(name);
    if (found == tasks.end()) {
        throw ModelError("the model has an unknown task: " + name);
    }
    return found->second;
}

void report(const ProgressFn& progress, float done) {
    if (progress && !progress(done)) {
        throw Cancelled();
    }
}

bool isHidden(ImageView image, int left, int top, int tile) {
    if (channelCount(image.format) != 4) {
        return false;
    }
    const int bytes = bytesPerChannel(image.format);
    for (int y = top; y < std::min(top + tile, image.size.height); ++y) {
        for (int x = left; x < std::min(left + tile, image.size.width); ++x) {
            if (readChannel(rowOf(image, y), x * 4 + 3, bytes) > 0.0f) {
                return false;
            }
        }
    }
    return true;
}

// One channel as Gray8 at another size
Image stretched(const Plane& plane, Size size) {
    Image result(size, PixelFormat::Gray8);
    parallelRanges(size.height, [&](int begin, int end) {
        std::vector<float> row(static_cast<std::size_t>(size.width));
        for (int y = begin; y < end; ++y) {
            sampleRow(plane, 0, size, y, row.data());
            for (int x = 0; x < size.width; ++x) {
                writeChannel(result.row(y), x, 1, row[x]);
            }
        }
    });
    return result;
}

constexpr std::uint8_t kUnknown = 128;

// Marks everything within a square radius of a pixel for which isSet holds
template <typename IsSet>
Image spread(ImageView mask, int radius, const IsSet& isSet) {
    const auto [width, height] = mask.size;
    Image across(mask.size, PixelFormat::Gray8);
    Image result(mask.size, PixelFormat::Gray8);
    parallelRanges(height, [&](int begin, int end) {
        for (int y = begin; y < end; ++y) {
            const std::uint8_t* source = rowOf(mask, y);
            std::uint8_t* target = across.row(y);
            std::memset(target, 0, static_cast<std::size_t>(width));
            int filled = 0;
            for (int x = 0; x < width; ++x) {
                if (isSet(source[x])) {
                    const int last = std::min(x + radius + 1, width);
                    const int first = std::max(x - radius, filled);
                    std::memset(target + first, 255, static_cast<std::size_t>(last - first));
                    filled = last;
                }
            }
        }
    });
    parallelRanges(height, [&](int begin, int end) {
        for (int y = begin; y < end; ++y) {
            std::uint8_t* target = result.row(y);
            std::memset(target, 0, static_cast<std::size_t>(width));
            for (int near = std::max(y - radius, 0); near <= std::min(y + radius, height - 1);
                 ++near) {
                const std::uint8_t* source = across.row(near);
                for (int x = 0; x < width; ++x) {
                    target[x] |= source[x];
                }
            }
        }
    });
    return result;
}

// 0 is surely background, 255 is surely subject, and a band around the edge is unknown
Image trimapFrom(ImageView mask, int radius) {
    Image nearSubject = spread(mask, radius, [](int value) { return value > 10; });
    const Image nearBackground = spread(mask, radius, [](int value) { return value < 245; });
    for (int y = 0; y < mask.size.height; ++y) {
        std::uint8_t* row = nearSubject.row(y);
        for (int x = 0; x < mask.size.width; ++x) {
            row[x] = row[x] && nearBackground.row(y)[x] ? kUnknown : row[x];
        }
    }
    return nearSubject;
}

// The trimap with the mask's own values in the unknown band
Image settled(ImageView trimap, ImageView mask) {
    Image result = Image::copyOf(trimap);
    for (int y = 0; y < mask.size.height; ++y) {
        std::uint8_t* row = result.row(y);
        for (int x = 0; x < mask.size.width; ++x) {
            row[x] = row[x] == kUnknown ? rowOf(mask, y)[x] : row[x];
        }
    }
    return result;
}

Image withoutAlpha(ImageView image) {
    if (channelCount(image.format) == 3) {
        return Image::copyOf(image);
    }
    const int bytes = bytesPerChannel(image.format);
    const auto pixel = static_cast<std::size_t>(bytes) * 3;
    Image result(image.size, bytes == 2 ? PixelFormat::Rgb16 : PixelFormat::Rgb8);
    parallelRanges(image.size.height, [&](int begin, int end) {
        for (int y = begin; y < end; ++y) {
            for (int x = 0; x < image.size.width; ++x) {
                std::memcpy(result.row(y) + x * pixel, rowOf(image, y) + x * (pixel + bytes), pixel);
            }
        }
    });
    return result;
}

// Averages blocks of planar RGB in place, without keeping the full-size image in memory
void shrinkPlanes(std::vector<float>& planes, int side, int divisor) {
    if (divisor == 1) {
        return;
    }
    const int target = side / divisor;
    const float weight = 1.0f / static_cast<float>(divisor * divisor);
    std::size_t next = 0;
    for (int c = 0; c < 3; ++c) {
        for (int y = 0; y < target; ++y) {
            for (int x = 0; x < target; ++x) {
                float sum = 0.0f;
                for (int dy = 0; dy < divisor; ++dy) {
                    const float* row = planes.data() + (static_cast<std::size_t>(c) * side +
                                                        y * divisor + dy) * side + x * divisor;
                    for (int dx = 0; dx < divisor; ++dx) {
                        sum += row[dx];
                    }
                }
                planes[next++] = sum * weight;
            }
        }
    }
    planes.resize(next);
}

} // namespace

struct Model::Impl {
    ModelInfo info;
    Ort::Session session{nullptr};
    std::vector<std::string> inputNames;
    std::string outputName;

    // Every input is one image of the model's size, the result is written to out
    void run(std::vector<std::vector<float>>& inputs, std::vector<float>& out) {
        const Ort::MemoryInfo memory =
            Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
        std::vector<Ort::Value> values;
        std::vector<const char*> names;
        const std::int64_t area = static_cast<std::int64_t>(info.size) * info.size;
        for (std::size_t i = 0; i < inputs.size(); ++i) {
            const std::array<std::int64_t, 4> shape{
                1, static_cast<std::int64_t>(inputs[i].size()) / area, info.size, info.size};
            values.push_back(Ort::Value::CreateTensor<float>(memory, inputs[i].data(),
                                                             inputs[i].size(), shape.data(),
                                                             shape.size()));
            names.push_back(inputNames[i].c_str());
        }
        const char* output = outputName.c_str();
        try {
            const auto results = session.Run(Ort::RunOptions{nullptr}, names.data(), values.data(),
                                             values.size(), &output, 1);
            const float* data = results[0].GetTensorData<float>();
            const std::size_t count = results[0].GetTensorTypeAndShapeInfo().GetElementCount();
            if (!out.empty() && out.size() != count) {
                throw ModelError("the model returned an unexpected image size");
            }
            out.assign(data, data + count);
        } catch (const Ort::Exception& error) {
            throw DeviceError(error.what());
        }
    }

    template <typename Advance>
    Image enhanceOnce(ImageView image, int factor, const Advance& advance, const Focus& focus,
                      const PartialFn& partial) {
        using Clock = std::chrono::steady_clock;
        const TileLayout layout(image.size, info.size, kTileOverlap);
        const Image opaque = withoutAlpha(image);
        TileCanvas canvas(layout.scaled(factor),
                          factor == 1 ? Image::copyOf(opaque)
                                      : resize(opaque, {image.size.width * factor,
                                                        image.size.height * factor}));
        std::vector<std::vector<float>> inputs{
            std::vector<float>(static_cast<std::size_t>(info.size) * info.size * 3)};
        std::vector<float> output;
        const Size size = canvas.image().size();
        const bool shows = partial && static_cast<long long>(size.width) * size.height <=
                                          kLargestPartial;
        Clock::time_point nextPartial = Clock::now() + kPartialInterval;
        for (int i = canvas.nextTile(focus.x, focus.y); i >= 0;
             i = canvas.nextTile(focus.x, focus.y)) {
            advance();
            if (isHidden(image, layout.left(i), layout.top(i), info.size)) {
                canvas.skip(i);
                continue;
            }
            readPlanarRgb(opaque, layout.left(i), layout.top(i), {info.size, info.size},
                          inputs[0].data());
            output.resize(inputs[0].size() * info.scale * info.scale);
            run(inputs, output);
            shrinkPlanes(output, info.size * info.scale, info.scale / factor);
            canvas.add(i, output.data());
            if (const auto now = Clock::now(); shows && now >= nextPartial) {
                partial(Image::copyOf(canvas.image()));
                // Showing huge images takes a while, so keep it to a tenth of the time
                nextPartial = Clock::now() +
                              std::max<Clock::duration>(kPartialInterval, (Clock::now() - now) * 10);
            }
        }
        return canvas.finish();
    }

    void require(Task task) const {
        if (info.task != task) {
            throw ModelError(info.name + " cannot be used for this step");
        }
    }

    // Stretches the image to the model's size
    std::vector<float> stretched(ImageView image) const {
        const Size size{info.size, info.size};
        const Image small = resize(image, size);
        std::vector<float> result(static_cast<std::size_t>(info.size) * info.size * 3);
        readPlanarRgb(small, 0, 0, size, result.data());
        return result;
    }
};

ModelInfo Model::inspect(const std::filesystem::path& path) {
    const Metadata metadata = readMetadata(path);
    if (number(metadata, "format", 1, 1 << 20) > kSupportedFormat) {
        throw ModelError("the model needs a newer version of this program");
    }
    return {parseTask(text(metadata, "task")), text(metadata, "name"), text(metadata, "license"),
            number(metadata, "scale", 1, 8), number(metadata, "size", 64, 4096)};
}

Model::Model(const std::filesystem::path& path, const Runtime& runtime, Backend backend)
    : impl_(std::make_unique<Impl>()) {
    impl_->info = inspect(path);
    Ort::SessionOptions options;
    // Lets weights stored as int8 expand once at load instead of on every run
    options.AddConfigEntry("session.disable_quant_qdq", "1");
    Runtime::Impl& shared = runtime.impl();
    try {
        if (backend == Backend::Gpu) {
            if (shared.gpu.empty()) {
                throw DeviceError(shared.gpuProblem);
            }
            options.AppendExecutionProvider_V2(shared.env, shared.gpu, Ort::KeyValuePairs{});
        } else {
            options.SetIntraOpNumThreads(
                std::max(1, static_cast<int>(std::thread::hardware_concurrency()) / 2));
        }
        impl_->session = Ort::Session(shared.env, path.c_str(), options);
    } catch (const Ort::Exception& error) {
        if (backend == Backend::Gpu) {
            throw DeviceError(error.what());
        }
        throw ModelError(error.what());
    }
    Ort::AllocatorWithDefaultOptions allocator;
    for (std::size_t i = 0; i < impl_->session.GetInputCount(); ++i) {
        impl_->inputNames.emplace_back(impl_->session.GetInputNameAllocated(i, allocator).get());
    }
    impl_->outputName = impl_->session.GetOutputNameAllocated(0, allocator).get();
    const bool takesMask =
        impl_->info.task == Task::Inpaint || impl_->info.task == Task::Matte;
    if (impl_->inputNames.size() != (takesMask ? 2u : 1u)) {
        throw ModelError("the model has the wrong number of inputs");
    }
}

Model::~Model() = default;

const ModelInfo& Model::info() const {
    return impl_->info;
}

Image Model::findSubject(ImageView image, const ProgressFn& progress) {
    impl_->require(Task::Segment);
    report(progress, 0.0f);
    std::vector<std::vector<float>> inputs{impl_->stretched(image)};
    std::vector<float> values;
    impl_->run(inputs, values);

    const int side = impl_->info.size;
    Plane mask({side, side}, 1);
    std::copy_n(values.begin(), static_cast<std::size_t>(side) * side, mask.values.begin());
    report(progress, 1.0f);
    return stretched(mask, image.size);
}

Image Model::refineEdges(ImageView image, ImageView mask, const ProgressFn& progress) {
    impl_->require(Task::Matte);
    requireMask(mask, image.size);
    const int longest = std::max(image.size.width, image.size.height);
    if (longest > kLargestMatte) {
        const auto shrink = [&](int side) { return std::max(1, side * kLargestMatte / longest); };
        const Size small{shrink(image.size.width), shrink(image.size.height)};
        const Image refined = refineEdges(resize(image, small), resize(mask, small), progress);
        Plane alpha(small, 1);
        for (int y = 0; y < small.height; ++y) {
            for (int x = 0; x < small.width; ++x) {
                *alpha.at(x, y) = readChannel(refined.row(y), x, 1);
            }
        }
        return stretched(alpha, image.size);
    }
    const Image trimap = trimapFrom(mask, std::max(6, longest / 256));
    const TileLayout layout(image.size, impl_->info.size, kMatteOverlap);
    TileCanvas canvas(layout, settled(trimap, mask));
    const std::size_t area = static_cast<std::size_t>(layout.tile) * layout.tile;
    std::vector<std::vector<float>> inputs{std::vector<float>(area * 3), std::vector<float>(area)};
    std::vector<float> rgb(area * 3);
    std::vector<float> alpha;
    for (int i = 0; i < layout.count(); ++i) {
        report(progress, static_cast<float>(i) / static_cast<float>(layout.count()));
        readPlanarRgb(trimap, layout.left(i), layout.top(i), {layout.tile, layout.tile}, rgb.data());
        std::copy_n(rgb.begin(), area, inputs[1].begin());
        const auto isKnown = [](float value) { return value == 0.0f || value == 1.0f; };
        if (std::ranges::all_of(inputs[1], isKnown)) {
            canvas.skip(i);
            continue;
        }
        for (float& value : inputs[1]) {
            value = isKnown(value) ? value : 0.5f;
        }
        readPlanarRgb(image, layout.left(i), layout.top(i), {layout.tile, layout.tile},
                      inputs[0].data());
        impl_->run(inputs, alpha);
        for (std::size_t j = 0; j < area; ++j) {
            alpha[j] = isKnown(inputs[1][j]) ? inputs[1][j] : alpha[j];
        }
        canvas.add(i, alpha.data());
    }
    report(progress, 1.0f);
    return canvas.finish();
}

Image Model::findDepth(ImageView image, const ProgressFn& progress) {
    impl_->require(Task::Depth);
    report(progress, 0.0f);
    std::vector<std::vector<float>> inputs{impl_->stretched(image)};
    std::vector<float> values;
    impl_->run(inputs, values);

    const int side = impl_->info.size;
    if (values.size() != static_cast<std::size_t>(side) * side) {
        throw ModelError("the model returned an unexpected image size");
    }
    const auto [low, high] = std::minmax_element(values.begin(), values.end());
    const float base = *low;
    const float range = std::max(*high - base, 1e-6f);
    Image result({side, side}, PixelFormat::Gray8);
    for (int y = 0; y < side; ++y) {
        for (int x = 0; x < side; ++x) {
            writeChannel(result.row(y), x, 1,
                         (values[static_cast<std::size_t>(y) * side + x] - base) / range);
        }
    }
    report(progress, 1.0f);
    return result;
}

Image Model::enhance(ImageView image, const ProgressFn& progress, int factor, const Focus& focus,
                     const PartialFn& partial) {
    if (impl_->info.task != Task::Upscale) {
        impl_->require(Task::Restore);
    }
    const int scale = impl_->info.scale;
    std::vector<int> passes;
    for (int left = factor ? factor : scale; passes.empty() || left > 1; left /= passes.back()) {
        passes.push_back(std::min(left, scale));
        if (left < 1 || scale % passes.back() != 0 || left % passes.back() != 0) {
            throw Error("the model cannot enlarge by " + std::to_string(factor));
        }
    }

    int total = 0;
    Size size = image.size;
    for (const int step : passes) {
        total += TileLayout(size, impl_->info.size, kTileOverlap).count();
        size = {size.width * step, size.height * step};
    }
    int finished = 0;
    const auto advance = [&] {
        report(progress, static_cast<float>(finished++) / static_cast<float>(total));
    };

    Image current = impl_->enhanceOnce(image, passes.front(), advance, focus, partial);
    for (std::size_t i = 1; i < passes.size(); ++i) {
        if (channelCount(image.format) == 4) {
            current = withAlpha(current, image);
        }
        if (partial) {
            partial(withoutAlpha(current));
        }
        current = impl_->enhanceOnce(current, passes[i], advance, focus, partial);
    }
    report(progress, 1.0f);
    return current;
}

namespace {

struct Box {
    int left, top, right, bottom;

    bool touches(const Box& other, int gap) const {
        return left - gap < other.right && other.left - gap < right && top - gap < other.bottom &&
               other.top - gap < bottom;
    }
    void include(const Box& other) {
        left = std::min(left, other.left);
        top = std::min(top, other.top);
        right = std::max(right, other.right);
        bottom = std::max(bottom, other.bottom);
    }
};

// Boxes around separate marked areas, areas close enough to share context are merged
std::vector<Box> markedAreas(ImageView mask) {
    constexpr int cell = 16;
    std::vector<Box> boxes;
    for (int top = 0; top < mask.size.height; top += cell) {
        for (int left = 0; left < mask.size.width; left += cell) {
            Box box{mask.size.width, mask.size.height, 0, 0};
            for (int y = top; y < std::min(top + cell, mask.size.height); ++y) {
                for (int x = left; x < std::min(left + cell, mask.size.width); ++x) {
                    if (rowOf(mask, y)[x]) {
                        box.include({x, y, x + 1, y + 1});
                    }
                }
            }
            if (box.right > box.left) {
                boxes.push_back(box);
            }
        }
    }
    for (std::size_t i = 0; i < boxes.size();) {
        const auto other = std::find_if(boxes.begin() + static_cast<std::ptrdiff_t>(i) + 1,
                                        boxes.end(),
                                        [&](const Box& b) { return boxes[i].touches(b, 2 * cell); });
        if (other == boxes.end()) {
            ++i;
            continue;
        }
        boxes[i].include(*other);
        boxes.erase(other);
        i = 0;
    }
    return boxes;
}

// A square with context around the box, shifted to stay inside the image where possible
Box cropAround(const Box& box, Size image, int modelSize) {
    const int longest = std::max(box.right - box.left, box.bottom - box.top);
    const int side = std::max(longest * 3, std::min(modelSize, longest + modelSize / 2));
    const int width = std::min(side, image.width);
    const int height = std::min(side, image.height);
    const int left = std::clamp((box.left + box.right - width) / 2, 0, image.width - width);
    const int top = std::clamp((box.top + box.bottom - height) / 2, 0, image.height - height);
    return {left, top, left + width, top + height};
}

} // namespace

Image Model::fill(ImageView image, ImageView mask, const ProgressFn& progress) {
    impl_->require(Task::Inpaint);
    requireMask(mask, image.size);
    const int side = impl_->info.size;
    const std::size_t area = static_cast<std::size_t>(side) * side;
    const int channels = channelCount(image.format);
    const int bytes = bytesPerChannel(image.format);
    Image output = Image::copyOf(image);
    Image pending = Image::copyOf(mask);
    const std::vector<Box> boxes = markedAreas(mask);
    std::vector<std::vector<float>> inputs{std::vector<float>(area * 3), std::vector<float>(area)};
    std::vector<float> values;

    for (std::size_t i = 0; i < boxes.size(); ++i) {
        report(progress, static_cast<float>(i) / static_cast<float>(boxes.size()));
        const Box crop = cropAround(boxes[i], image.size, side);
        const Size cropSize{crop.right - crop.left, crop.bottom - crop.top};
        const ImageView region{output.row(crop.top) +
                                   static_cast<std::ptrdiff_t>(crop.left) * channels * bytes,
                               cropSize, output.stride(), image.format};
        const ImageView marked{pending.row(crop.top) + crop.left, cropSize, pending.stride(),
                               PixelFormat::Gray8};
        inputs[0] = impl_->stretched(region);
        const Image holes = spread(resize(marked, {side, side}), kFillMargin,
                                   [](int value) { return value > 8; });
        for (std::size_t j = 0; j < area; ++j) {
            inputs[1][j] = holes.row(static_cast<int>(j / side))[j % side] ? 1.0f : 0.0f;
        }
        impl_->run(inputs, values);

        Image small({side, side}, bytes == 2 ? PixelFormat::Rgb16 : PixelFormat::Rgb8);
        for (int y = 0; y < side; ++y) {
            for (int x = 0; x < side; ++x) {
                for (int c = 0; c < 3; ++c) {
                    writeChannel(small.row(y), x * 3 + c, bytes,
                                 values[area * c + static_cast<std::size_t>(y) * side + x]);
                }
            }
        }
        const Image filled = resize(small, cropSize);
        const Image amounts = resize(holes, cropSize);
        const int margin = (kFillMargin + 1) * std::max(cropSize.width, cropSize.height) / side + 1;
        const Box own{std::max(boxes[i].left - margin, crop.left),
                      std::max(boxes[i].top - margin, crop.top),
                      std::min(boxes[i].right + margin, crop.right),
                      std::min(boxes[i].bottom + margin, crop.bottom)};
        for (int y = own.top; y < own.bottom; ++y) {
            std::uint8_t* target = output.row(y);
            for (int x = own.left; x < own.right; ++x) {
                const float amount = readChannel(amounts.row(y - crop.top), x - crop.left, 1);
                for (int c = 0; c < std::min(channels, 3); ++c) {
                    const int index = x * channels + c;
                    const float value =
                        readChannel(filled.row(y - crop.top), (x - crop.left) * 3 + c, bytes);
                    writeChannel(target, index, bytes,
                                 std::lerp(readChannel(target, index, bytes), value, amount));
                }
            }
        }
        // From here on this area is part of the surroundings of the others
        for (int y = boxes[i].top; y < boxes[i].bottom; ++y) {
            std::memset(pending.row(y) + boxes[i].left, 0,
                        static_cast<std::size_t>(boxes[i].right - boxes[i].left));
        }
    }
    report(progress, 1.0f);
    return output;
}

} // namespace transparent
