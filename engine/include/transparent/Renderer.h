#pragma once

#include "transparent/ImageOps.h"
#include "transparent/Model.h"

#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>

namespace transparent {

struct Restore {
    std::filesystem::path model;
    float strength = 1.0f;

    bool operator==(const Restore&) const = default;
};

enum class BackgroundMode { Transparent, Colour, Blur };

struct Background {
    std::filesystem::path model;
    std::filesystem::path matteModel; // redraws the edges, empty keeps them as they are
    std::filesystem::path depthModel; // empty blurs everything behind the subject equally
    BackgroundMode mode = BackgroundMode::Transparent;
    Colour colour{255, 255, 255};
    float blur = 0.5f;

    bool operator==(const Background&) const = default;
};

struct Upscale {
    std::filesystem::path model;
    int factor = 2;

    bool operator==(const Upscale&) const = default;
};

// Everything that can be done to an image, applied from top to bottom
struct Edits {
    std::filesystem::path eraseModel;
    std::shared_ptr<const Image> eraseMask; // Gray8 at the source size
    std::optional<Restore> denoise;
    std::optional<Background> background;
    // Gray8 at the source size: 0 removes, 255 keeps, 128 leaves it to the model
    std::shared_ptr<const Image> maskEdits;
    std::optional<Upscale> upscale;
};

// stage is a short verb phrase such as "Removing background"
using RenderProgressFn = std::function<bool(const std::string& stage, float done)>;

// Receives finished stages and partial results while the rest still runs
using RenderPreviewFn = std::function<void(const std::shared_ptr<const Image>&)>;

// Runs edits on one source image and keeps each stage's result, so a change only
// repeats the stages after it. Use from one thread at a time.
class Renderer {
public:
    explicit Renderer(std::shared_ptr<Runtime> runtime, Backend backend);
    ~Renderer();

    void setBackend(Backend backend);
    // RGB or RGBA
    void setSource(std::shared_ptr<const Image> source);
    std::shared_ptr<const Image> render(const Edits& edits, const RenderProgressFn& progress = {},
                                        const RenderPreviewFn& preview = {},
                                        const Focus& focus = {});

private:
    struct Stages;

    Model& model(const std::filesystem::path& path, const RenderProgressFn& progress);

    std::shared_ptr<Runtime> runtime_;
    Backend backend_;
    std::map<std::filesystem::path, std::unique_ptr<Model>> models_;
    std::shared_ptr<const Image> source_;
    std::unique_ptr<Stages> stages_;
};

} // namespace transparent
