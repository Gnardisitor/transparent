#pragma once

#include "transparent/Image.h"

#include <QAbstractListModel>
#include <QPolygonF>
#include <QQmlEngine>
#include <QSize>

#include <memory>
#include <vector>

struct Stroke {
    QPolygonF points;
    qreal width = 0.0;
    int value = 255; // what the brush writes into the mask
};

// A mask and the strokes that made it, so that strokes can be undone
struct BrushMask {
    int blank = 0;
    std::vector<Stroke> strokes;
    std::shared_ptr<const transparent::Image> image; // null without strokes

    void rebuild(QSize size);
};

struct Photo {
    enum State { Open, Exported, Failed };

    QString path;
    bool animated = false;
    State state = Open;
    QString error;
    QSize size; // known once shown
    BrushMask erase{0, {}, {}};
    BrushMask touchUp{128, {}, {}};
};

class PhotoList : public QAbstractListModel {
    Q_OBJECT
    QML_ANONYMOUS

public:
    enum Role { NameRole = Qt::UserRole + 1, UrlRole, StateRole, ErrorRole, AnimatedRole };

    using QAbstractListModel::QAbstractListModel;

    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    std::vector<Photo>& photos() { return photos_; }
    const std::vector<Photo>& photos() const { return photos_; }
    int find(const QString& path) const;
    void add(Photo photo);
    void remove(int row);
    void setState(int row, Photo::State state, const QString& error = {});

private:
    std::vector<Photo> photos_;
};
