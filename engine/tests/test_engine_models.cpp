#include "Check.h"

#include "Pixels.h"
#include "transparent/Error.h"
#include "transparent/Renderer.h"

#include <chrono>
#include <cmath>
#include <fstream>
#include <string>

using namespace transparent;

namespace {

// A red ball on a green-blue gradient
Image scene(Size size, PixelFormat format) {
    Image image(size, format);
    const int channels = channelCount(format);
    const int bytes = bytesPerChannel(format);
    const float radius = static_cast<float>(size.height) * 0.3f;
    for (int y = 0; y < size.height; ++y) {
        for (int x = 0; x < size.width; ++x) {
            const float dx = static_cast<float>(x - size.width / 2);
            const float dy = static_cast<float>(y - size.height / 2);
            const float ball = std::clamp(radius - std::hypot(dx, dy) + 0.5f, 0.0f, 1.0f);
            const float light = 0.6f + 0.4f * std::clamp(-(dx + dy) / radius / 2.0f, -1.0f, 1.0f);
            const float behind[] = {0.25f, 0.5f + 0.2f * static_cast<float>(x) / size.width, 0.6f};
            const float front[] = {light, 0.15f * light, 0.1f * light};
            for (int c = 0; c < 3; ++c) {
                writeChannel(image.row(y), x * channels + c, bytes,
                             std::lerp(behind[c], front[c], ball));
            }
            if (channels == 4) {
                writeChannel(image.row(y), x * 4 + 3, bytes, 1.0f);
            }
        }
    }
    return image;
}

// Mean absolute difference from 0 to 1 over RGB
float difference(ImageView a, ImageView b) {
    CHECK(a.size == b.size);
    std::vector<float> left(static_cast<std::size_t>(a.size.width) * 3), right(left.size());
    double sum = 0.0;
    for (int y = 0; y < a.size.height; ++y) {
        readRgb(a, 0, y, {a.size.width, 1}, left.data());
        readRgb(b, 0, y, {b.size.width, 1}, right.data());
        for (std::size_t i = 0; i < left.size(); ++i) {
            sum += std::abs(left[i] - right[i]);
        }
    }
    return static_cast<float>(sum / (static_cast<double>(left.size()) * a.size.height));
}

template <typename Work>
auto timed(const char* name, const Work& work) {
    const auto start = std::chrono::steady_clock::now();
    auto result = work();
    const std::chrono::duration<double, std::milli> took = std::chrono::steady_clock::now() - start;
    std::printf("%-24s %6.0f ms\n", name, took.count());
    return result;
}

void filesAreChecked(const std::filesystem::path& models) {
    const ModelInfo info = Model::inspect(models / "compact-2x.onnx");
    CHECK(info.task == Task::Upscale && info.scale == 2 && info.size == 256);
    CHECK(!info.name.empty() && !info.license.empty());
    CHECK_THROWS(ModelError, Model::inspect(models / "missing.onnx"));
    const auto garbage = std::filesystem::temp_directory_path() / "transparent-not-a-model.onnx";
    std::ofstream(garbage) << "not a model at all";
    CHECK_THROWS(ModelError, Model::inspect(garbage));
    std::ofstream(garbage, std::ios::trunc);
    CHECK_THROWS(ModelError, Model::inspect(garbage));
    std::filesystem::remove(garbage);
}

void subjectIsFound(const std::filesystem::path& path, const Runtime& runtime, Backend backend) {
    Model model(path, runtime, backend);
    const Size size{900, 700};
    const Image image = scene(size, PixelFormat::Rgb8);
    const Image mask = timed(model.info().name.c_str(), [&] { return model.findSubject(image); });
    CHECK(mask.size() == size && mask.format() == PixelFormat::Gray8);
    CHECK(mask.row(350)[450] > 240);
    CHECK(mask.row(20)[20] < 15 && mask.row(680)[880] < 15);
    CHECK_THROWS(ModelError, model.enhance(image));
}

// A disc with a two pixel wide edge, given a mask that is twelve pixels wider and blurry
void edgesAreTraced(const std::filesystem::path& path, const Runtime& runtime, Backend backend) {
    Model model(path, runtime, backend);
    const Size size{700, 600};
    const auto coverage = [](int x, int y, float radius, float softness) {
        const float distance = std::hypot(static_cast<float>(x) - 350.0f, static_cast<float>(y) - 300.0f);
        return std::clamp((radius - distance) / softness + 0.5f, 0.0f, 1.0f);
    };
    Image image(size, PixelFormat::Rgb8);
    Image rough(size, PixelFormat::Gray8);
    for (int y = 0; y < size.height; ++y) {
        for (int x = 0; x < size.width; ++x) {
            const float alpha = coverage(x, y, 200.0f, 2.0f);
            const float subject[3] = {0.8f, 0.3f, 0.1f};
            const float behind[3] = {0.2f, 0.5f, 0.6f};
            for (int c = 0; c < 3; ++c) {
                writeChannel(image.row(y), x * 3 + c, 1, std::lerp(behind[c], subject[c], alpha));
            }
            writeChannel(rough.row(y), x, 1, coverage(x, y, 204.0f, 16.0f));
        }
    }
    const Image refined = timed(model.info().name.c_str(),
                                [&] { return model.refineEdges(image, rough); });
    CHECK(refined.size() == size && refined.format() == PixelFormat::Gray8);
    for (int y = 0; y < size.height; ++y) {
        for (int x = 0; x < size.width; ++x) {
            if (coverage(x, y, 204.0f, 2.0f) == 0.0f) {
                CHECK(refined.row(y)[x] < 40);
            } else if (coverage(x, y, 196.0f, 2.0f) == 1.0f) {
                CHECK(refined.row(y)[x] > 215);
            }
        }
    }
    CHECK_THROWS(Cancelled, model.refineEdges(image, rough, [](float) { return false; }));
}

// Two dark objects on a plain wall, painted over a little too tightly
void objectsVanish(const std::filesystem::path& path, const Runtime& runtime, Backend backend) {
    Model model(path, runtime, backend);
    const Size size{1000, 800};
    for (const auto& wall : {std::array{0.9f, 0.68f, 0.56f}, std::array{0.88f, 0.89f, 0.95f}}) {
        Image image(size, PixelFormat::Rgb8);
        Image mask(size, PixelFormat::Gray8);
        for (int y = 0; y < size.height; ++y) {
            for (int x = 0; x < size.width; ++x) {
                const double distance = std::min(std::hypot(x - 400, y - 300),
                                                 std::hypot(x - 640, y - 500));
                for (int c = 0; c < 3; ++c) {
                    writeChannel(image.row(y), x * 3 + c, 1,
                                 distance < 101.0 ? 0.1f : wall[static_cast<std::size_t>(c)]);
                }
                mask.row(y)[x] = distance < 100.0 ? 255 : 0;
            }
        }
        const Image result = model.fill(image, mask);
        for (int y = 0; y < size.height; ++y) {
            for (int x = 0; x < size.width; ++x) {
                for (int c = 0; c < 3; ++c) {
                    CHECK(std::abs(readChannel(result.row(y), x * 3 + c, 1) -
                                   wall[static_cast<std::size_t>(c)]) < 0.12f);
                }
            }
        }
    }
}

// Some enlargers answer strong flat colours with noise far outside the image's range
void strongColoursStayClean(const std::filesystem::path& path, const Runtime& runtime,
                            Backend backend) {
    Model model(path, runtime, backend);
    for (const auto& colour : {std::array{1.0f, 0.0f, 0.0f}, std::array{0.0f, 0.0f, 1.0f},
                               std::array{0.45f, 0.02f, 0.5f}, std::array{0.9f, 0.0f, 0.6f},
                               std::array{0.02f, 0.02f, 0.02f}, std::array{1.0f, 0.9f, 0.0f}}) {
        Image image({200, 200}, PixelFormat::Rgb8);
        for (int i = 0; i < 200 * 200 * 3; ++i) {
            writeChannel(image.row(i / 600), i % 600, 1, colour[static_cast<std::size_t>(i % 3)]);
        }
        const Image result = resize(model.enhance(image), image.size());
        CHECK(difference(result, image) < 0.05f);
    }
}

void imageSurvives(const std::filesystem::path& path, const Runtime& runtime, Backend backend) {
    Model model(path, runtime, backend);
    const Size size{300, 200};
    const int scale = model.info().scale;
    const Image image = scene(size, PixelFormat::Rgb8);
    const Image result = timed(model.info().name.c_str(), [&] { return model.enhance(image); });
    CHECK((result.size() == Size{size.width * scale, size.height * scale}));
    CHECK(difference(resize(result, size), image) < 0.02f);
    if (scale == 2) {
        const Image twice = model.enhance(image, {}, 4);
        CHECK((twice.size() == Size{1200, 800}));
        CHECK(difference(resize(twice, size), image) < 0.02f);
        CHECK_THROWS(Error, model.enhance(image, {}, 3));
    }

    const Image deep = model.enhance(scene(size, PixelFormat::Rgb16));
    CHECK(deep.format() == PixelFormat::Rgb16);
    CHECK(difference(deep, result) < 0.01f);
    CHECK_THROWS(Cancelled, model.enhance(image, [](float) { return false; }));
}

void holeIsFilled(const std::filesystem::path& path, const Runtime& runtime, Backend backend) {
    Model model(path, runtime, backend);
    const Size size{900, 700};
    const Image image = scene(size, PixelFormat::Rgb8);
    Image mask(size, PixelFormat::Gray8);
    for (int y = 0; y < size.height; ++y) {
        for (int x = 0; x < size.width; ++x) {
            mask.row(y)[x] = std::hypot(x - 450, y - 350) < 225 ? 255 : 0;
        }
    }
    const Image result = timed(model.info().name.c_str(), [&] { return model.fill(image, mask); });
    CHECK(std::memcmp(result.row(10), image.row(10), 900 * 3) == 0);
    const std::uint8_t* centre = result.row(350) + 450 * 3;
    CHECK(centre[0] < 110 && centre[1] > 90);

    // A stroke across strong colours has to continue them without a colour cast
    Image bands(size, PixelFormat::Rgb8);
    constexpr float kBands[][3] = {{0.95f, 0.8f, 0.1f}, {0.1f, 0.4f, 0.25f}, {0.85f, 0.85f, 0.8f}};
    for (int y = 0; y < size.height; ++y) {
        for (int x = 0; x < size.width; ++x) {
            for (int c = 0; c < 3; ++c) {
                writeChannel(bands.row(y), x * 3 + c, 1, kBands[y / 40 % 3][c]);
            }
            mask.row(y)[x] = std::abs(y - 350) < 25 && std::abs(x - 450) < 60 ? 255 : 0;
        }
    }
    const Image continued = model.fill(bands, mask);
    float error = 0.0f;
    for (int y = 326; y < 375; ++y) {
        for (int i = 391 * 3; i < 510 * 3; ++i) {
            error += std::abs(readChannel(continued.row(y), i, 1) - readChannel(bands.row(y), i, 1));
        }
    }
    error /= 49 * 119 * 3;
    std::printf("fill error %.4f\n", error);
    CHECK(error < 0.03f);
}

void rendererRepeatsOnlyWhatChanged(const std::filesystem::path& models,
                                    const std::shared_ptr<Runtime>& runtime, Backend backend) {
    Renderer renderer(runtime, backend);
    CHECK_THROWS(Error, renderer.render({}));
    const auto source = std::make_shared<const Image>(scene({320, 240}, PixelFormat::Rgba8));
    renderer.setSource(source);
    CHECK(renderer.render({}) == source);

    std::vector<std::string> stages;
    const auto record = [&](const std::string& stage, float) {
        if (stages.empty() || stages.back() != stage) {
            stages.push_back(stage);
        }
        return true;
    };
    Edits edits;
    edits.background = Background{models / "ben2.onnx", models / "vitmatte-small.onnx", {},
                                  BackgroundMode::Transparent, {}, 0.5f};
    edits.upscale = Upscale{models / "compact-2x.onnx", 2};
    const auto first = renderer.render(edits, record);
    CHECK((first->size() == Size{640, 480}) && first->format() == PixelFormat::Rgba8);
    CHECK(readChannel(first->row(5), 5 * 4 + 3, 1) < 0.05f);
    CHECK(stages.size() == 6); // three models loaded and run

    stages.clear();
    CHECK(renderer.render(edits, record) == first && stages.empty());
    edits.upscale->factor = 4;
    std::vector<Size> previews;
    const auto larger = renderer.render(edits, record, [&](const auto& image) {
        previews.push_back(image->size());
    });
    CHECK((larger->size() == Size{1280, 960}) && stages.size() == 1);
    CHECK(previews.size() >= 2 && (previews.front() == Size{320, 240}));
    CHECK((std::ranges::count(previews, Size{640, 480}) >= 1)); // the first of two passes
    stages.clear();

    edits.upscale.reset();
    edits.background->mode = BackgroundMode::Colour;
    edits.background->colour = {10, 20, 30};
    const auto coloured = renderer.render(edits, record);
    CHECK(coloured->format() == PixelFormat::Rgb8 && stages.empty());
    CHECK(coloured->row(5)[15] <= 14 && std::abs(coloured->row(5)[17] - 30) <= 4);

    Image keep(source->size(), PixelFormat::Gray8);
    for (int y = 0; y < 240; ++y) {
        std::memset(keep.row(y), y < 20 ? 255 : 128, 320);
    }
    edits.background->mode = BackgroundMode::Transparent;
    edits.maskEdits = std::make_shared<const Image>(std::move(keep));
    const auto edited = renderer.render(edits, record);
    CHECK(edited->row(5)[5 * 4 + 3] == 255 && edited->row(30)[5 * 4 + 3] < 15);
    CHECK(stages.empty());
}

} // namespace

int main(int argc, char** argv) {
    CHECK(argc == 4);
    const std::filesystem::path models = argv[2];
    const Backend backend = std::string(argv[3]) == "gpu" ? Backend::Gpu : Backend::Cpu;
    const auto runtime = std::make_shared<Runtime>(argv[1]);
    if (backend == Backend::Gpu && !runtime->hasGpu()) {
        std::printf("no GPU: %s\n", runtime->gpuProblem().c_str());
        return 1;
    }
    filesAreChecked(models);
    subjectIsFound(models / "ben2.onnx", *runtime, backend);
    edgesAreTraced(models / "vitmatte-small.onnx", *runtime, backend);
    subjectIsFound(models / "birefnet-lite.onnx", *runtime, backend);
    for (const char* name : {"compact-2x", "esrgan-2x", "scunet-denoise"}) {
        imageSurvives(models / (std::string(name) + ".onnx"), *runtime, backend);
        strongColoursStayClean(models / (std::string(name) + ".onnx"), *runtime, backend);
    }
    holeIsFilled(models / "lama-inpaint.onnx", *runtime, backend);
    objectsVanish(models / "lama-inpaint.onnx", *runtime, backend);
    {
        Model depth(models / "depth-anything-v2-small.onnx", *runtime, backend);
        const Image map = timed("Depth", [&] {
            return depth.findDepth(scene({600, 400}, PixelFormat::Rgb8));
        });
        CHECK(map.row(259)[259] > map.row(20)[20]);
    }
    rendererRepeatsOnlyWhatChanged(models, runtime, backend);
}
