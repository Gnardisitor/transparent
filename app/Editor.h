#pragma once

#include "ModelStore.h"
#include "PhotoList.h"
#include "Picture.h"
#include "transparent/Renderer.h"

#include <QColor>
#include <QObject>
#include <QQmlEngine>
#include <QThread>
#include <QUrl>

class Worker;

struct ModelStoreType {
    Q_GADGET
    QML_FOREIGN(ModelStore)
    QML_NAMED_ELEMENT(ModelStore)
    QML_UNCREATABLE("Use Editor.models")
};

// What the interface binds to: open photos, the chosen edits, and the current result.
// The edits apply to every open photo, brush strokes belong to one.
class Editor : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(PhotoList* photos READ photos CONSTANT)
    Q_PROPERTY(ModelStore* models READ models CONSTANT)
    Q_PROPERTY(int current READ current WRITE setCurrent NOTIFY currentChanged)
    Q_PROPERTY(QString name READ name NOTIFY currentChanged)
    Q_PROPERTY(bool animated READ animated NOTIFY currentChanged)
    Q_PROPERTY(Picture before MEMBER before_ NOTIFY picturesChanged)
    Q_PROPERTY(Picture after MEMBER after_ NOTIFY picturesChanged)

    Q_PROPERTY(bool denoise MEMBER denoise_ NOTIFY editsChanged)
    Q_PROPERTY(qreal denoiseStrength MEMBER denoiseStrength_ NOTIFY editsChanged)
    Q_PROPERTY(BackgroundEdit background MEMBER background_ NOTIFY editsChanged)
    Q_PROPERTY(QColor backgroundColour MEMBER backgroundColour_ NOTIFY editsChanged)
    Q_PROPERTY(qreal blur MEMBER blur_ NOTIFY editsChanged)
    Q_PROPERTY(bool blurByDepth MEMBER blurByDepth_ NOTIFY editsChanged)
    Q_PROPERTY(int upscale MEMBER upscale_ NOTIFY editsChanged)
    Q_PROPERTY(QString segmentModel MEMBER segmentModel_ NOTIFY editsChanged)
    Q_PROPERTY(QString upscaleModel MEMBER upscaleModel_ NOTIFY editsChanged)
    Q_PROPERTY(bool edited READ isEdited NOTIFY editsChanged)
    Q_PROPERTY(bool hasEraseStrokes READ hasEraseStrokes NOTIFY strokesChanged)
    Q_PROPERTY(bool hasTouchUpStrokes READ hasTouchUpStrokes NOTIFY strokesChanged)

    Q_PROPERTY(bool loading MEMBER loading_ NOTIFY busyChanged)
    Q_PROPERTY(bool rendering MEMBER rendering_ NOTIFY busyChanged)
    Q_PROPERTY(bool exporting MEMBER exporting_ NOTIFY busyChanged)
    Q_PROPERTY(QString stage MEMBER stage_ NOTIFY progressChanged)
    Q_PROPERTY(qreal progress MEMBER progress_ NOTIFY progressChanged)
    Q_PROPERTY(int exportIndex MEMBER exportIndex_ NOTIFY progressChanged)
    Q_PROPERTY(int exportCount MEMBER exportCount_ NOTIFY progressChanged)

    Q_PROPERTY(bool useGpu MEMBER useGpu_ WRITE setUseGpu NOTIFY gpuChanged)
    Q_PROPERTY(QString gpuProblem MEMBER gpuProblem_ NOTIFY gpuChanged)

public:
    enum BackgroundEdit { Keep, Remove, Colour, Blur };
    Q_ENUM(BackgroundEdit)
    enum Brush { EraseBrush, KeepBrush, RemoveBrush };
    Q_ENUM(Brush)

    explicit Editor(QObject* parent = nullptr);
    ~Editor() override;

    PhotoList* photos() { return &photos_; }
    ModelStore* models() { return &models_; }
    int current() const { return current_; }
    void setCurrent(int index);
    QString name() const;
    bool animated() const;
    bool isEdited() const;
    bool hasEraseStrokes() const;
    bool hasTouchUpStrokes() const;
    void setUseGpu(bool useGpu);

    // Files and folders, folders add the images directly inside them
    Q_INVOKABLE void open(const QList<QUrl>& urls);
    Q_INVOKABLE void paste();
    Q_INVOKABLE void close(int index);
    Q_INVOKABLE void closeAll();

    Q_INVOKABLE void stroke(Brush brush, const QPolygonF& points, qreal width);
    Q_INVOKABLE void undoStroke(Brush brush);
    Q_INVOKABLE void clearStrokes(Brush brush);
    Q_INVOKABLE void resetEdits();
    Q_INVOKABLE void cancelRender();
    // Long edits start with the part of the photo around this point, given as fractions
    Q_INVOKABLE void lookAt(const QPointF& centre);

    // Extensions that suit the current photo and edits, best first
    Q_INVOKABLE QStringList exportFormats() const;
    Q_INVOKABLE QUrl suggestedFile(const QString& extension) const;
    Q_INVOKABLE void exportCurrent(const QUrl& file, int quality);
    Q_INVOKABLE void exportAll(const QUrl& folder, const QString& extension, int quality);
    Q_INVOKABLE void cancelExport();
    Q_INVOKABLE void copyResult();
    Q_INVOKABLE void showInFolder(const QUrl& file) const;

    Q_INVOKABLE static QString formatBytes(qint64 bytes);
    Q_INVOKABLE static QStringList readableExtensions();

signals:
    void currentChanged();
    void picturesChanged();
    void editsChanged();
    void strokesChanged();
    void busyChanged();
    void progressChanged();
    void gpuChanged();
    // A short message for the user, target is set when there is something to show in a folder
    void notice(const QString& text, bool isError, const QUrl& target = {});

private:
    Photo* photo();
    const Photo* photo() const;
    transparent::Edits editsFor(const Photo& photo) const;
    static bool hasWork(const transparent::Edits& edits);
    BrushMask* maskFor(Brush brush);
    void applyStrokes(Brush brush);
    void refresh();
    void startExport(std::vector<struct ExportJob> jobs, const QUrl& target);
    void loadSettings();
    void saveSettings() const;

    PhotoList photos_;
    ModelStore models_;
    int current_ = -1;
    Picture before_, after_;

    bool denoise_ = false;
    qreal denoiseStrength_ = 0.8;
    BackgroundEdit background_ = Keep;
    QColor backgroundColour_ = Qt::white;
    qreal blur_ = 0.4;
    bool blurByDepth_ = true;
    int upscale_ = 1;
    QString segmentModel_;
    QString upscaleModel_;

    bool loading_ = false;
    bool rendering_ = false;
    bool exporting_ = false;
    QString stage_;
    qreal progress_ = 0.0;
    int exportIndex_ = 0;
    int exportCount_ = 0;
    QUrl exportTarget_;

    bool useGpu_ = true;
    QString gpuProblem_;

    QThread thread_;
    Worker* worker_ = nullptr;
    int loadId_ = 0;
    int renderId_ = 0;
};
