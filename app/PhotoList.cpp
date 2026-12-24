#include "PhotoList.h"

#include <QFileInfo>
#include <QPainter>
#include <QUrl>

#include <algorithm>

void BrushMask::rebuild(QSize size) {
    if (strokes.empty()) {
        image = nullptr;
        return;
    }
    auto mask = std::make_shared<transparent::Image>(
        transparent::Size{size.width(), size.height()}, transparent::PixelFormat::Gray8);
    QImage canvas(mask->row(0), size.width(), size.height(), mask->stride(),
                  QImage::Format_Grayscale8);
    canvas.fill(QColor(blank, blank, blank));
    QPainter painter(&canvas);
    painter.setRenderHint(QPainter::Antialiasing);
    for (const Stroke& stroke : strokes) {
        painter.setPen(QPen(QColor(stroke.value, stroke.value, stroke.value), stroke.width,
                            Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        if (stroke.points.size() == 1) {
            painter.drawPoint(stroke.points.front());
        } else {
            painter.drawPolyline(stroke.points);
        }
    }
    painter.end();
    image = std::move(mask);
}

int PhotoList::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : static_cast<int>(photos_.size());
}

QVariant PhotoList::data(const QModelIndex& index, int role) const {
    if (!checkIndex(index, CheckIndexOption::IndexIsValid)) {
        return {};
    }
    const Photo& photo = photos_[static_cast<std::size_t>(index.row())];
    switch (role) {
        case NameRole: return QFileInfo(photo.path).fileName();
        case UrlRole: return QUrl::fromLocalFile(photo.path);
        case StateRole: return static_cast<int>(photo.state);
        case ErrorRole: return photo.error;
        case AnimatedRole: return photo.animated;
        default: return {};
    }
}

QHash<int, QByteArray> PhotoList::roleNames() const {
    return {{NameRole, "name"},
            {UrlRole, "url"},
            {StateRole, "photoState"},
            {ErrorRole, "error"},
            {AnimatedRole, "animated"}};
}

int PhotoList::find(const QString& path) const {
    const auto found = std::find_if(photos_.begin(), photos_.end(),
                                    [&](const Photo& photo) { return photo.path == path; });
    return found == photos_.end() ? -1 : static_cast<int>(found - photos_.begin());
}

void PhotoList::add(Photo photo) {
    const int row = rowCount();
    beginInsertRows({}, row, row);
    photos_.push_back(std::move(photo));
    endInsertRows();
}

void PhotoList::remove(int row) {
    beginRemoveRows({}, row, row);
    photos_.erase(photos_.begin() + row);
    endRemoveRows();
}

void PhotoList::setState(int row, Photo::State state, const QString& error) {
    photos_[static_cast<std::size_t>(row)].state = state;
    photos_[static_cast<std::size_t>(row)].error = error;
    emit dataChanged(index(row), index(row), {StateRole, ErrorRole});
}
