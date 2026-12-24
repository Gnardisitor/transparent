#include "Editor.h"

#include "Gif.h"
#include "ImageFile.h"
#include "Worker.h"

#include <QClipboard>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLocale>
#include <QMimeData>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>

namespace {

const QString kEraseModel = QStringLiteral("lama-inpaint");
const QString kDenoiseModel = QStringLiteral("scunet-denoise");
const QString kMatteModel = QStringLiteral("vitmatte-small");
const QString kDepthModel = QStringLiteral("depth-anything-v2-small");

std::filesystem::path toPath(const QString& path) {
    return path.isEmpty() ? std::filesystem::path() : QFileInfo(path).filesystemFilePath();
}

// A name in the folder that no file or earlier export uses
QString freeName(const QDir& folder, const QString& base, const QString& extension,
                 QSet<QString>& taken) {
    for (int i = 1;; ++i) {
        const QString suffix = i == 1 ? QString() : QStringLiteral("-%1").arg(i);
        const QString path = folder.filePath(base + suffix + u'.' + extension);
        if (!taken.contains(path) && !QFileInfo::exists(path)) {
            taken.insert(path);
            return path;
        }
    }
}

} // namespace

Editor::Editor(QObject* parent) : QObject(parent) {
    loadSettings();
    worker_ = new Worker(QCoreApplication::applicationDirPath());
    worker_->moveToThread(&thread_);
    connect(&thread_, &QThread::finished, worker_, &QObject::deleteLater);
    connect(worker_, &Worker::loaded, this, [this](int id, const Picture& picture) {
        if (id != loadId_ || !photo()) {
            return;
        }
        photo()->size = picture.size();
        before_ = picture;
        after_ = {};
        loading_ = false;
        emit busyChanged();
        emit picturesChanged();
        refresh();
    });
    connect(worker_, &Worker::loadFailed, this, [this](int id, const QString& message) {
        if (id != loadId_) {
            return;
        }
        loading_ = false;
        emit busyChanged();
        emit notice(message, true);
        close(current_);
    });
    connect(worker_, &Worker::previewed, this, [this](int id, const Picture& picture) {
        if (rendering_ && id == renderId_) {
            after_ = picture;
            emit picturesChanged();
        }
    });
    connect(worker_, &Worker::rendered, this, [this](int id, const Picture& picture) {
        if (!rendering_ || id != renderId_) {
            return;
        }
        after_ = picture;
        rendering_ = false;
        emit picturesChanged();
        emit busyChanged();
    });
    connect(worker_, &Worker::renderFailed, this, [this](int id, const QString& message) {
        if (!rendering_ || id != renderId_) {
            return;
        }
        rendering_ = false;
        emit busyChanged();
        emit notice(message, true);
    });
    connect(worker_, &Worker::progressed, this, [this](const QString& stage, qreal done) {
        stage_ = stage;
        progress_ = done;
        emit progressChanged();
    });
    connect(worker_, &Worker::exportProgressed, this,
            [this](int file, int count, const QString& stage, qreal done) {
                exportIndex_ = file;
                exportCount_ = count;
                stage_ = stage;
                progress_ = done;
                emit progressChanged();
            });
    connect(worker_, &Worker::fileExported, this,
            [this](const QString& source, const QString& error) {
                const int row = photos_.find(source);
                if (row >= 0) {
                    photos_.setState(row, error.isEmpty() ? Photo::Exported : Photo::Failed, error);
                }
                if (!error.isEmpty()) {
                    emit notice(error, true);
                }
            });
    connect(worker_, &Worker::exportFinished, this, [this](int saved, int failed, bool cancelled) {
        exporting_ = false;
        emit busyChanged();
        if (cancelled) {
            emit notice(tr("Export stopped after %1 of %2 files").arg(saved).arg(exportCount_), false,
                        saved ? exportTarget_ : QUrl());
        } else if (saved) {
            const QString text = saved + failed == 1
                                     ? tr("Saved %1").arg(exportTarget_.fileName())
                                     : tr("Saved %1 of %2 files").arg(saved).arg(saved + failed);
            emit notice(text, failed > 0, exportTarget_);
        }
        if (photo()) {
            loadId_ = worker_->requestLoad(photo()->path);
        }
    });
    connect(worker_, &Worker::gpuLost, this, [this](const QString& problem) {
        gpuProblem_ = problem;
        useGpu_ = false;
        emit gpuChanged();
        emit notice(tr("The graphics card cannot be used, so edits run on the processor and take "
                       "longer. Settings has the details."),
                    true);
    });
    worker_->requestBackend(useGpu_);
    thread_.start();

    connect(this, &Editor::editsChanged, this, &Editor::refresh);
    connect(&models_, &ModelStore::changed, this, [this] {
        // A tool that was waiting for its model can run now
        static qint64 known = models_.installedBytes();
        if (known != models_.installedBytes()) {
            known = models_.installedBytes();
            emit editsChanged();
        }
    });
}

Editor::~Editor() {
    saveSettings();
    worker_->cancelRender();
    worker_->cancelExport();
    thread_.quit();
    thread_.wait();
}

void Editor::loadSettings() {
    const QSettings settings;
    denoiseStrength_ = settings.value("denoiseStrength", denoiseStrength_).toReal();
    blur_ = settings.value("blur", blur_).toReal();
    blurByDepth_ = settings.value("blurByDepth", blurByDepth_).toBool();
    backgroundColour_ = settings.value("backgroundColour", backgroundColour_).value<QColor>();
    useGpu_ = settings.value("useGpu", useGpu_).toBool();
    const auto choice = [&](const char* key, const QString& task) {
        const QStringList known = models_.keysFor(task);
        const QString saved = settings.value(key).toString();
        return known.contains(saved) ? saved : known.front();
    };
    segmentModel_ = choice("segmentModel", QStringLiteral("segment"));
    upscaleModel_ = choice("upscaleModel", QStringLiteral("upscale"));
}

void Editor::saveSettings() const {
    QSettings settings;
    settings.setValue("denoiseStrength", denoiseStrength_);
    settings.setValue("blur", blur_);
    settings.setValue("blurByDepth", blurByDepth_);
    settings.setValue("backgroundColour", backgroundColour_);
    settings.setValue("segmentModel", segmentModel_);
    settings.setValue("upscaleModel", upscaleModel_);
    // A driver problem today must not turn the GPU off for good
    if (gpuProblem_.isEmpty()) {
        settings.setValue("useGpu", useGpu_);
    }
}

Photo* Editor::photo() {
    return current_ < 0 ? nullptr : &photos_.photos()[static_cast<std::size_t>(current_)];
}

const Photo* Editor::photo() const {
    return const_cast<Editor*>(this)->photo();
}

QString Editor::name() const {
    return photo() ? QFileInfo(photo()->path).fileName() : QString();
}

bool Editor::animated() const {
    return photo() && photo()->animated;
}

void Editor::setCurrent(int index) {
    if (index == current_ || index >= photos_.rowCount()) {
        return;
    }
    current_ = index;
    rendering_ = false;
    loading_ = current_ >= 0;
    emit currentChanged();
    emit strokesChanged();
    emit busyChanged();
    if (photo()) {
        loadId_ = worker_->requestLoad(photo()->path);
    } else {
        worker_->cancelRender();
        before_ = after_ = {};
        emit picturesChanged();
    }
}

void Editor::open(const QList<QUrl>& urls) {
    int first = -1;
    int skipped = 0;
    const auto add = [&](const QString& path) {
        int row = photos_.find(path);
        if (row < 0) {
            Photo photo;
            photo.path = path;
            photo.animated = Gif::isAnimated(path);
            photos_.add(std::move(photo));
            row = photos_.rowCount() - 1;
        }
        first = first < 0 ? row : first;
    };
    for (const QUrl& url : urls) {
        const QFileInfo info(url.toLocalFile());
        if (info.isDir()) {
            const QDir folder(info.absoluteFilePath());
            for (const QFileInfo& file : folder.entryInfoList(QDir::Files, QDir::Name)) {
                if (ImageFile::isReadable(file.filePath())) {
                    add(file.absoluteFilePath());
                }
            }
        } else if (info.isFile() && ImageFile::isReadable(info.filePath())) {
            add(info.absoluteFilePath());
        } else {
            ++skipped;
        }
    }
    if (first >= 0) {
        setCurrent(first);
    }
    if (skipped > 0) {
        emit notice(skipped == 1 ? tr("That file is not an image this app can open")
                                 : tr("%1 files are not images this app can open").arg(skipped), true);
    } else if (first < 0) {
        emit notice(tr("There are no images in that folder"), true);
    }
}

void Editor::paste() {
    const QMimeData* data = QGuiApplication::clipboard()->mimeData();
    if (data->hasUrls()) {
        open(data->urls());
        return;
    }
    const QImage image = qvariant_cast<QImage>(data->imageData());
    if (image.isNull()) {
        emit notice(tr("There is no image on the clipboard"), true);
        return;
    }
    const QDir folder(QStandardPaths::writableLocation(QStandardPaths::CacheLocation));
    folder.mkpath(QStringLiteral("."));
    const QString path = folder.filePath(
        tr("Pasted %1.png").arg(QDateTime::currentDateTime().toString("yyyy-MM-dd hh-mm-ss")));
    if (!image.save(path)) {
        emit notice(tr("The pasted image could not be stored"), true);
        return;
    }
    open({QUrl::fromLocalFile(path)});
}

void Editor::close(int index) {
    if (index < 0 || index >= photos_.rowCount()) {
        return;
    }
    const int wanted = current_ > index || current_ == photos_.rowCount() - 1 ? current_ - 1
                                                                             : current_;
    const bool closesCurrent = index == current_;
    if (closesCurrent) {
        current_ = -1;
    } else {
        current_ = wanted;
    }
    photos_.remove(index);
    if (closesCurrent) {
        current_ = -2; // differs from every index, so setCurrent always acts
        setCurrent(photos_.rowCount() ? std::max(wanted, 0) : -1);
    } else {
        emit currentChanged();
    }
}

void Editor::closeAll() {
    setCurrent(-1);
    while (photos_.rowCount()) {
        photos_.remove(photos_.rowCount() - 1);
    }
}

transparent::Edits Editor::editsFor(const Photo& photo) const {
    transparent::Edits edits;
    // A tool whose model is missing waits, the interface offers the download
    if (photo.erase.image && models_.isInstalled(kEraseModel)) {
        edits.eraseModel = toPath(models_.path(kEraseModel));
        edits.eraseMask = photo.erase.image;
    }
    if (denoise_ && models_.isInstalled(kDenoiseModel)) {
        edits.denoise = {toPath(models_.path(kDenoiseModel)), static_cast<float>(denoiseStrength_)};
    }
    if (background_ != Keep && models_.isInstalled(segmentModel_) &&
        models_.isInstalled(kMatteModel)) {
        transparent::Background background;
        background.model = toPath(models_.path(segmentModel_));
        background.matteModel = toPath(models_.path(kMatteModel));
        background.mode = background_ == Remove   ? transparent::BackgroundMode::Transparent
                          : background_ == Colour ? transparent::BackgroundMode::Colour
                                                  : transparent::BackgroundMode::Blur;
        background.colour = {static_cast<std::uint8_t>(backgroundColour_.red()),
                             static_cast<std::uint8_t>(backgroundColour_.green()),
                             static_cast<std::uint8_t>(backgroundColour_.blue())};
        background.blur = static_cast<float>(blur_);
        if (blurByDepth_) {
            background.depthModel = toPath(models_.path(kDepthModel));
        }
        edits.background = background;
        edits.maskEdits = photo.touchUp.image;
    }
    if (upscale_ > 1 && models_.isInstalled(upscaleModel_)) {
        edits.upscale = {toPath(models_.path(upscaleModel_)), upscale_};
    }
    return edits;
}

bool Editor::hasWork(const transparent::Edits& edits) {
    return edits.eraseMask || edits.denoise || edits.background || edits.upscale;
}

bool Editor::isEdited() const {
    return photo() && hasWork(editsFor(*photo()));
}

void Editor::refresh() {
    if (!photo() || before_.isEmpty() || loading_ || exporting_) {
        return;
    }
    const transparent::Edits edits = editsFor(*photo());
    if (!hasWork(edits)) {
        cancelRender();
        after_ = {};
        emit picturesChanged();
        return;
    }
    if (!rendering_) {
        stage_.clear();
        progress_ = 0.0;
        emit progressChanged();
    }
    rendering_ = true;
    emit busyChanged();
    renderId_ = worker_->requestRender(edits);
}

void Editor::cancelRender() {
    worker_->cancelRender();
    rendering_ = false;
    emit busyChanged();
}

void Editor::lookAt(const QPointF& centre) {
    worker_->setFocus(centre);
}

BrushMask* Editor::maskFor(Brush brush) {
    if (!photo()) {
        return nullptr;
    }
    return brush == EraseBrush ? &photo()->erase : &photo()->touchUp;
}

bool Editor::hasEraseStrokes() const {
    return photo() && !photo()->erase.strokes.empty();
}

bool Editor::hasTouchUpStrokes() const {
    return photo() && !photo()->touchUp.strokes.empty();
}

void Editor::applyStrokes(Brush brush) {
    maskFor(brush)->rebuild(photo()->size);
    emit strokesChanged();
    emit editsChanged();
}

void Editor::stroke(Brush brush, const QPolygonF& points, qreal width) {
    if (BrushMask* mask = maskFor(brush); mask && !points.isEmpty()) {
        mask->strokes.push_back({points, width, brush == RemoveBrush ? 0 : 255});
        applyStrokes(brush);
    }
}

void Editor::undoStroke(Brush brush) {
    if (BrushMask* mask = maskFor(brush); mask && !mask->strokes.empty()) {
        mask->strokes.pop_back();
        applyStrokes(brush);
    }
}

void Editor::clearStrokes(Brush brush) {
    if (BrushMask* mask = maskFor(brush); mask && !mask->strokes.empty()) {
        mask->strokes.clear();
        applyStrokes(brush);
    }
}

void Editor::resetEdits() {
    denoise_ = false;
    background_ = Keep;
    upscale_ = 1;
    if (Photo* shown = photo()) {
        shown->erase.strokes.clear();
        shown->erase.image = nullptr;
        shown->touchUp.strokes.clear();
        shown->touchUp.image = nullptr;
    }
    emit strokesChanged();
    emit editsChanged();
}

QStringList Editor::exportFormats() const {
    if (animated()) {
        return {QStringLiteral("gif")};
    }
    return {QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("webp")};
}

QUrl Editor::suggestedFile(const QString& extension) const {
    if (!photo()) {
        return {};
    }
    const QFileInfo source(photo()->path);
    const bool pasted = source.path() ==
                        QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    const QDir folder(pasted ? QStandardPaths::writableLocation(QStandardPaths::PicturesLocation)
                             : source.path());
    QSet<QString> taken;
    return QUrl::fromLocalFile(freeName(
        folder, source.completeBaseName() + QStringLiteral("-edited"), extension, taken));
}

void Editor::startExport(std::vector<ExportJob> jobs, const QUrl& target) {
    exportTarget_ = target;
    exportIndex_ = 0;
    exportCount_ = static_cast<int>(jobs.size());
    stage_.clear();
    progress_ = 0.0;
    rendering_ = false;
    exporting_ = true;
    emit progressChanged();
    emit busyChanged();
    worker_->requestExport(std::move(jobs));
}

void Editor::exportCurrent(const QUrl& file, int quality) {
    if (photo() && !exporting_) {
        startExport({{photo()->path, file.toLocalFile(), quality, editsFor(*photo())}}, file);
    }
}

void Editor::exportAll(const QUrl& folder, const QString& extension, int quality) {
    if (exporting_ || !photos_.rowCount()) {
        return;
    }
    std::vector<ExportJob> jobs;
    QSet<QString> taken;
    const QDir target(folder.toLocalFile());
    for (const Photo& photo : photos_.photos()) {
        const QString type = photo.animated ? QStringLiteral("gif") : extension;
        const QString name = QFileInfo(photo.path).completeBaseName() + QStringLiteral("-edited");
        jobs.push_back({photo.path, freeName(target, name, type, taken), quality, editsFor(photo)});
    }
    startExport(std::move(jobs), folder);
}

void Editor::cancelExport() {
    worker_->cancelExport();
}

void Editor::copyResult() {
    const Picture& shown = after_.isEmpty() ? before_ : after_;
    if (shown.isEmpty()) {
        return;
    }
    if (rendering_) {
        emit notice(tr("Still working, copy again in a moment"), false);
        return;
    }
    QGuiApplication::clipboard()->setImage(shown.full().copy());
    emit notice(tr("Copied to the clipboard"), false);
}

void Editor::showInFolder(const QUrl& file) const {
    const QFileInfo info(file.toLocalFile());
    QDesktopServices::openUrl(
        QUrl::fromLocalFile(info.isDir() ? info.absoluteFilePath() : info.absolutePath()));
}

void Editor::setUseGpu(bool useGpu) {
    if (useGpu == useGpu_) {
        return;
    }
    useGpu_ = useGpu;
    gpuProblem_.clear();
    worker_->requestBackend(useGpu);
    emit gpuChanged();
}

QString Editor::formatBytes(qint64 bytes) {
    return QLocale().formattedDataSize(bytes, bytes < 10'000'000 ? 1 : 0,
                                       QLocale::DataSizeSIFormat);
}

QStringList Editor::readableExtensions() {
    return ImageFile::readableExtensions();
}
