#include "Worker.h"

#include "Gif.h"
#include "ImageFile.h"
#include "transparent/Error.h"

#include <QFileInfo>

using namespace transparent;

Worker::Worker(const QString& pluginFolder) : pluginFolder_(pluginFolder) {}

void Worker::start() {
    if (runtime_) {
        return;
    }
    runtime_ = std::make_shared<Runtime>(QFileInfo(pluginFolder_).filesystemFilePath());
    if (useGpu_ && !runtime_->hasGpu()) {
        useGpu_ = false;
        emit gpuLost(QString::fromStdString(runtime_->gpuProblem()));
    }
    renderer_ = std::make_unique<Renderer>(runtime_, useGpu_ ? Backend::Gpu : Backend::Cpu);
}

void Worker::requestBackend(bool useGpu) {
    QMetaObject::invokeMethod(this, [this, useGpu] {
        useGpu_ = useGpu;
        if (!renderer_) {
            return;
        }
        if (useGpu && !runtime_->hasGpu()) {
            useGpu_ = false;
            emit gpuLost(QString::fromStdString(runtime_->gpuProblem()));
        }
        renderer_->setBackend(useGpu_ ? Backend::Gpu : Backend::Cpu);
    });
}

void Worker::setSource(const QString& path) {
    start();
    if (path != source_) {
        source_.clear();
        renderer_->setSource(std::make_shared<const Image>(ImageFile::load(path)));
        source_ = path;
    }
}

Worker::Shared Worker::render(const Edits& edits, const RenderProgressFn& progress,
                              const RenderPreviewFn& preview) {
    try {
        return renderer_->render(edits, progress, preview, focus_);
    } catch (const DeviceError& error) {
        if (!useGpu_) {
            throw;
        }
        useGpu_ = false;
        emit gpuLost(QString::fromUtf8(error.what()));
        renderer_->setBackend(Backend::Cpu);
        return renderer_->render(edits, progress, preview, focus_);
    }
}

int Worker::requestLoad(const QString& path) {
    const int id = ++loadId_;
    ++renderId_;
    QMetaObject::invokeMethod(this, [this, id, path] {
        if (id != loadId_) {
            return;
        }
        try {
            setSource(path);
            emit loaded(id, Picture(renderer_->render({})));
        } catch (const std::exception& error) {
            emit loadFailed(id, QString::fromUtf8(error.what()));
        }
    });
    return id;
}

int Worker::requestRender(const Edits& edits) {
    const int id = ++renderId_;
    QMetaObject::invokeMethod(this, [this, id, edits] {
        if (id != renderId_ || source_.isEmpty()) {
            return;
        }
        const auto progress = [&](const std::string& stage, float done) {
            emit progressed(QString::fromStdString(stage), static_cast<qreal>(done));
            return id == renderId_;
        };
        const auto preview = [&](const Shared& image) { emit previewed(id, Picture(image)); };
        try {
            const Picture result(render(edits, progress, preview));
            if (id == renderId_) {
                emit rendered(id, result);
            }
        } catch (const Cancelled&) {
        } catch (const std::exception& error) {
            emit renderFailed(id, QString::fromUtf8(error.what()));
        }
    });
    return id;
}

void Worker::exportFile(const ExportJob& job, const RenderProgressFn& progress) {
    if (!Gif::isAnimated(job.source)) {
        setSource(job.source);
        ImageFile::save(render(job.edits, progress, {}), job.target, job.quality);
        return;
    }
    start();
    source_.clear(); // frames replace the renderer's source
    Gif::Reader reader(job.source);
    Gif::Writer writer(job.target);
    const int count = std::max(reader.count(), 1);
    int index = 0;
    while (std::optional<Gif::Frame> frame = reader.next()) {
        renderer_->setSource(
            std::make_shared<const Image>(ImageFile::fromQImage(std::move(frame->image))));
        const auto frameProgress = [&](const std::string& stage, float done) {
            return progress(stage, (static_cast<float>(index) + done) / static_cast<float>(count));
        };
        frame->image = ImageFile::toQImage(render(job.edits, frameProgress, {}));
        writer.add(*frame);
        ++index;
    }
    if (index == 0) {
        throw Error(tr("the animation could not be read").toStdString());
    }
    writer.finish();
}

void Worker::requestExport(std::vector<ExportJob> jobs) {
    const int id = ++exportId_;
    ++renderId_;
    QMetaObject::invokeMethod(this, [this, id, jobs = std::move(jobs)] {
        int saved = 0;
        int failed = 0;
        const int count = static_cast<int>(jobs.size());
        for (int i = 0; i < count; ++i) {
            const ExportJob& job = jobs[static_cast<std::size_t>(i)];
            const auto progress = [&](const std::string& stage, float done) {
                emit exportProgressed(i, count, QString::fromStdString(stage),
                                      static_cast<qreal>(done));
                return id == exportId_;
            };
            try {
                if (!progress("Loading", 0.0f)) {
                    throw Cancelled();
                }
                exportFile(job, progress);
                ++saved;
                emit fileExported(job.source, {});
            } catch (const Cancelled&) {
                emit exportFinished(saved, failed, true);
                return;
            } catch (const std::exception& error) {
                ++failed;
                emit fileExported(job.source, QString::fromUtf8(error.what()));
            }
        }
        emit exportFinished(saved, failed, false);
    });
}
