#include "ImageFile.h"
#include "ModelStore.h"
#include "transparent/Error.h"
#include "transparent/Renderer.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QEventLoop>
#include <QFileInfo>
#include <QTextStream>

using namespace transparent;

namespace {

QTextStream& console() {
    static QTextStream stream(stderr);
    return stream;
}

std::filesystem::path require(ModelStore& models, const QString& key) {
    if (!models.isInstalled(key)) {
        if (!models.bytes(key)) {
            throw Error("there is no model called " + key.toStdString());
        }
        console() << "Downloading " << models.name(key) << " (" << models.bytes(key) / 1'000'000
                  << " MB)" << Qt::endl;
        QEventLoop loop;
        QString problem;
        QObject::connect(&models, &ModelStore::finished, &loop,
                         [&](const QString&, const QString& error) {
                             problem = error;
                             loop.quit();
                         });
        QMetaObject::invokeMethod(&models, [&] { models.install(key); }, Qt::QueuedConnection);
        loop.exec();
        if (!problem.isEmpty()) {
            throw Error(problem.toStdString());
        }
    }
    return QFileInfo(models.path(key)).filesystemFilePath();
}

float percent(const QCommandLineParser& options, const QString& name) {
    bool valid = false;
    const int value = options.value(name).toInt(&valid);
    if (!valid || value < 0 || value > 100) {
        throw Error("--" + name.toStdString() + " takes a number from 0 to 100");
    }
    return static_cast<float>(value) / 100.0f;
}

} // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    // Shares its models with the app
    QCoreApplication::setOrganizationName(QStringLiteral("transparent"));
    QCoreApplication::setApplicationName(QStringLiteral("transparent"));
    QCoreApplication::setApplicationVersion(QStringLiteral(TRANSPARENT_VERSION));

    QCommandLineParser options;
    options.setApplicationDescription(
        "Edits images with local AI models. Steps run in the order listed here.");
    options.addHelpOption();
    options.addVersionOption();
    options.addPositionalArgument("input", "Image to edit.");
    options.addPositionalArgument("output", "File to write, its extension picks the format.");
    options.addOptions({
        {"denoise", "Reduce noise and JPEG artifacts, by 0 to 100.", "percent"},
        {"remove-background", "Make everything behind the subject transparent."},
        {"background-colour", "Replace the background with a colour such as #ffffff.", "colour"},
        {"blur-background", "Blur the background, by 0 to 100.", "percent"},
        {"upscale", "Enlarge 2 or 4 times.", "factor"},
        {"segment-model", "Model that finds the subject.", "key", "ben2"},
        {"upscale-model", "Model that enlarges.", "key", "esrgan-2x"},
        {"quality", "JPEG and WebP quality, 0 to 100.", "percent", "92"},
        {"cpu", "Do not use the graphics card."},
    });
    options.process(app);
    const QStringList files = options.positionalArguments();
    if (files.size() != 2) {
        options.showHelp(2);
    }

    try {
        ModelStore models;
        Edits edits;
        if (options.isSet("denoise")) {
            edits.denoise = {require(models, "scunet-denoise"), percent(options, "denoise")};
        }
        const bool remove = options.isSet("remove-background");
        const bool colour = options.isSet("background-colour");
        const bool blur = options.isSet("blur-background");
        if (remove + colour + blur > 1) {
            throw Error("only one background option can be used at a time");
        }
        if (remove || colour || blur) {
            Background background;
            if (colour) {
                const QColor value(options.value("background-colour"));
                if (!value.isValid()) {
                    throw Error("--background-colour takes a colour such as #ffffff");
                }
                background.mode = BackgroundMode::Colour;
                background.colour = {static_cast<std::uint8_t>(value.red()),
                                     static_cast<std::uint8_t>(value.green()),
                                     static_cast<std::uint8_t>(value.blue())};
            } else if (blur) {
                background.mode = BackgroundMode::Blur;
                background.blur = percent(options, "blur-background");
                background.depthModel = require(models, "depth-anything-v2-small");
            }
            background.model = require(models, options.value("segment-model"));
            background.matteModel = require(models, "vitmatte-small");
            edits.background = background;
        }
        if (options.isSet("upscale")) {
            const int factor = options.value("upscale").toInt();
            if (factor != 2 && factor != 4) {
                throw Error("--upscale takes 2 or 4");
            }
            edits.upscale = {require(models, options.value("upscale-model")), factor};
        }

        const auto runtime = std::make_shared<Runtime>(
            QFileInfo(QCoreApplication::applicationDirPath()).filesystemFilePath());
        const bool useGpu = !options.isSet("cpu") && runtime->hasGpu();
        if (!useGpu && !options.isSet("cpu")) {
            console() << "Using the processor: " << QString::fromStdString(runtime->gpuProblem())
                      << Qt::endl;
        }
        Renderer renderer(runtime, useGpu ? Backend::Gpu : Backend::Cpu);
        renderer.setSource(std::make_shared<const Image>(ImageFile::load(files[0])));
        std::string shown;
        const auto result = renderer.render(edits, [&](const std::string& stage, float) {
            if (stage != shown) {
                shown = stage;
                console() << QString::fromStdString(stage) << Qt::endl;
            }
            return true;
        });
        ImageFile::save(result, files[1], static_cast<int>(percent(options, "quality") * 100.0f));
    } catch (const std::exception& error) {
        console() << "error: " << error.what() << Qt::endl;
        return 1;
    }
}
