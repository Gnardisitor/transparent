#pragma once

#include "transparent/Image.h"
#include "transparent/Runtime.h"

#include <atomic>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>

namespace transparent {

enum class Task { Segment, Matte, Restore, Upscale, Inpaint, Depth };

struct ModelInfo {
    Task task = Task::Segment;
    std::string name;
    std::string license;
    int scale = 1;
    int size = 0; // side of the square the model takes
};

// Called on the running thread with progress from 0 to 1, return false to cancel
using ProgressFn = std::function<bool(float)>;

// The part of the image to work on first, as fractions. May change from any thread at any time.
struct Focus {
    std::atomic<float> x = 0.5f;
    std::atomic<float> y = 0.5f;
};

// Receives the image so far, at its final size, a few times per second at most
using PartialFn = std::function<void(Image)>;

class Model {
public:
    // Reads the metadata only, throws ModelError for files the engine cannot use
    static ModelInfo inspect(const std::filesystem::path& path);

    Model(const std::filesystem::path& path, const Runtime& runtime, Backend backend);
    ~Model();

    Model(const Model&) = delete;
    Model& operator=(const Model&) = delete;

    const ModelInfo& info() const;

    // Segment, returns Gray8 at the image's size where 255 is the subject
    Image findSubject(ImageView image, const ProgressFn& progress = {});

    // Matte, redraws the edges of a subject mask, down to single hairs
    Image refineEdges(ImageView image, ImageView mask, const ProgressFn& progress = {});

    // Depth, returns Gray8 at the model's size where 255 is nearest
    Image findDepth(ImageView image, const ProgressFn& progress = {});

    // Restore and Upscale, keeps bit depth and returns RGB at the image's size times factor
    // The factor has to divide the model's scale or be a power of it, 0 means the scale itself
    // Skips the model where an alpha channel is fully transparent
    Image enhance(ImageView image, const ProgressFn& progress = {}, int factor = 0,
                  const Focus& focus = {}, const PartialFn& partial = {});

    // Inpaint, replaces pixels where the Gray8 mask is not zero and keeps bit depth and alpha
    Image fill(ImageView image, ImageView mask, const ProgressFn& progress = {});

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace transparent
