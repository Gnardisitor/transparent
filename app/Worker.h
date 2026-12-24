#pragma once

#include "Picture.h"
#include "transparent/Renderer.h"

#include <QObject>
#include <QPointF>
#include <QStringList>

#include <atomic>

struct ExportJob {
    QString source;
    QString target;
    int quality = 90;
    transparent::Edits edits;
};

// Loads, renders, and exports on its own thread. Only the newest request of a kind runs to the end.
class Worker : public QObject {
    Q_OBJECT

public:
    explicit Worker(const QString& pluginFolder);

    // These may be called from any thread. Results carry the number their request returned,
    // because one that is already on its way still arrives after a newer request.
    int requestLoad(const QString& path);
    int requestRender(const transparent::Edits& edits);
    void requestExport(std::vector<ExportJob> jobs);
    void requestBackend(bool useGpu);
    void cancelRender() { ++renderId_; }
    void setFocus(const QPointF& centre) {
        focus_.x = static_cast<float>(centre.x());
        focus_.y = static_cast<float>(centre.y());
    }
    void cancelExport() { ++exportId_; }

signals:
    void loaded(int id, const Picture& picture);
    void loadFailed(int id, const QString& message);
    void previewed(int id, const Picture& picture);
    void rendered(int id, const Picture& picture);
    void renderFailed(int id, const QString& message);
    void progressed(const QString& stage, qreal done);
    void exportProgressed(int file, int count, const QString& stage, qreal done);
    void fileExported(const QString& source, const QString& error);
    void exportFinished(int saved, int failed, bool cancelled);
    // The GPU is unusable, problem says why and everything now runs on the CPU
    void gpuLost(const QString& problem);

private:
    using Shared = std::shared_ptr<const transparent::Image>;

    void start();
    void setSource(const QString& path);
    Shared render(const transparent::Edits& edits, const transparent::RenderProgressFn& progress,
                  const transparent::RenderPreviewFn& preview);
    void exportFile(const ExportJob& job, const transparent::RenderProgressFn& progress);

    QString pluginFolder_;
    transparent::Focus focus_;
    std::shared_ptr<transparent::Runtime> runtime_;
    std::unique_ptr<transparent::Renderer> renderer_;
    bool useGpu_ = true;
    QString source_;
    std::atomic<int> loadId_ = 0;
    std::atomic<int> renderId_ = 0;
    std::atomic<int> exportId_ = 0;
};
