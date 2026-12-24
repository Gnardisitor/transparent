#include "transparent/Renderer.h"

#include "Pixels.h"
#include "transparent/Error.h"

namespace transparent {

namespace {

using Shared = std::shared_ptr<const Image>;

Shared share(Image image) {
    return std::make_shared<const Image>(std::move(image));
}

// Result of the last run of one stage, valid while its input and settings are unchanged
template <typename Key>
struct Cached {
    Shared input;
    std::optional<Key> key;
    Shared result;

    template <typename Compute>
    Shared get(const Shared& newInput, const Key& newKey, const Compute& compute) {
        if (input != newInput || key != newKey) {
            result = nullptr;
            key.reset();
            result = compute();
            input = newInput;
            key = newKey;
        }
        return result;
    }
};

struct EraseKey {
    std::filesystem::path model;
    Shared mask;

    bool operator==(const EraseKey&) const = default;
};

struct CompositeKey {
    Background background;
    Shared mask;
    Shared depth;

    bool operator==(const CompositeKey&) const = default;
};

// 0 removes, 255 keeps, and values between fade into the model's own answer at 128
Image applyMaskEdits(ImageView mask, ImageView edits) {
    requireMask(edits, mask.size);
    Image result = Image::copyOf(mask);
    for (int y = 0; y < mask.size.height; ++y) {
        std::uint8_t* row = result.row(y);
        const std::uint8_t* edit = rowOf(edits, y);
        for (int x = 0; x < mask.size.width; ++x) {
            const int offset = edit[x] - 128;
            if (offset < 0) {
                row[x] = static_cast<std::uint8_t>(row[x] * (128 + offset) / 128);
            } else if (offset > 0) {
                row[x] = static_cast<std::uint8_t>(row[x] + (255 - row[x]) * offset / 127);
            }
        }
    }
    return result;
}

} // namespace

struct Renderer::Stages {
    Cached<EraseKey> erase;
    Cached<std::filesystem::path> denoise;
    Cached<float> denoiseStrength;
    Cached<std::filesystem::path> mask, refinedMask, depth;
    Cached<Shared> editedMask;
    Cached<CompositeKey> composite;
    Cached<Upscale> upscale;
};

Renderer::Renderer(std::shared_ptr<Runtime> runtime, Backend backend)
    : runtime_(std::move(runtime)), backend_(backend), stages_(std::make_unique<Stages>()) {}

Renderer::~Renderer() = default;

void Renderer::setBackend(Backend backend) {
    if (backend != backend_) {
        models_.clear();
        backend_ = backend;
    }
}

void Renderer::setSource(std::shared_ptr<const Image> source) {
    source_ = std::move(source);
    stages_ = std::make_unique<Stages>();
}

Model& Renderer::model(const std::filesystem::path& path, const RenderProgressFn& progress) {
    auto& slot = models_[path];
    if (!slot) {
        if (progress && !progress("Loading model", 0.0f)) {
            throw Cancelled();
        }
        slot = std::make_unique<Model>(path, *runtime_, backend_);
    }
    return *slot;
}

Shared Renderer::render(const Edits& edits, const RenderProgressFn& progress,
                        const RenderPreviewFn& preview,
                                              const Focus& focus) {
    if (!source_) {
        throw Error("there is no image to work on");
    }
    const auto during = [&](const char* stage) -> ProgressFn {
        return [&progress, stage](float done) { return !progress || progress(stage, done); };
    };

    const auto show = [&](const Shared& image) {
        if (preview && image != source_) {
            preview(image);
        }
    };

    Shared current = source_;
    if (edits.eraseMask) {
        current = stages_->erase.get(current, {edits.eraseModel, edits.eraseMask}, [&] {
            return share(model(edits.eraseModel, progress)
                             .fill(*current, *edits.eraseMask, during("Erasing")));
        });
    }

    const auto enhance = [&](const std::filesystem::path& path, const char* label, int factor) {
        const Shared input = current;
        const bool hasAlpha = channelCount(input->format()) == 4;
        const auto finish = [&](Image result) {
            return share(hasAlpha ? withAlpha(result, *input) : std::move(result));
        };
        show(input);
        const PartialFn partial = [&](Image image) { preview(finish(std::move(image))); };
        return finish(model(path, progress)
                          .enhance(*input, during(label), factor, focus,
                                   preview ? partial : PartialFn{}));
    };

    if (edits.denoise && edits.denoise->strength > 0.0f) {
        const Shared input = current;
        const float strength = edits.denoise->strength;
        current = stages_->denoise.get(input, edits.denoise->model, [&] {
            return enhance(edits.denoise->model, "Cleaning up", 1);
        });
        if (strength < 1.0f) {
            const Shared full = current;
            current = stages_->denoiseStrength.get(
                full, strength, [&] { return share(blend(*input, *full, strength)); });
        }
    }

    if (edits.background) {
        const Background& background = *edits.background;
        const Shared input = current;
        Shared mask = stages_->mask.get(input, background.model, [&] {
            show(input);
            return share(model(background.model, progress)
                             .findSubject(*input, during("Finding the subject")));
        });
        if (!background.matteModel.empty()) {
            const Shared rough = mask;
            mask = stages_->refinedMask.get(rough, background.matteModel, [&] {
                return share(model(background.matteModel, progress)
                                 .refineEdges(*input, *rough, during("Refining edges")));
            });
        }
        if (edits.maskEdits) {
            mask = stages_->editedMask.get(mask, edits.maskEdits, [&] {
                return share(applyMaskEdits(*mask, *edits.maskEdits));
            });
        }
        Shared depth;
        if (background.mode == BackgroundMode::Blur && !background.depthModel.empty()) {
            depth = stages_->depth.get(input, background.depthModel, [&] {
                return share(model(background.depthModel, progress)
                                 .findDepth(*input, during("Measuring depth")));
            });
        }
        current = stages_->composite.get(input, {background, mask, depth}, [&] {
            switch (background.mode) {
                case BackgroundMode::Colour:
                    return share(flatten(cutOut(*input, *mask), background.colour));
                case BackgroundMode::Blur:
                    return share(blurBackground(*input, *mask, depth ? depth->view() : ImageView{},
                                                background.blur));
                case BackgroundMode::Transparent: break;
            }
            return share(cutOut(*input, *mask));
        });
    }

    if (edits.upscale) {
        current = stages_->upscale.get(current, *edits.upscale, [&] {
            return enhance(edits.upscale->model, "Enlarging", edits.upscale->factor);
        });
    }
    return current;
}

} // namespace transparent
