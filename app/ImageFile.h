#pragma once

#include "transparent/Image.h"

#include <QImage>
#include <QString>
#include <QStringList>

// Between files, engine images, and QImage. Failures throw transparent::Error.
namespace ImageFile {

// Lower case, without the dot
QStringList readableExtensions();
bool isReadable(const QString& path);

// RGB or RGBA in sRGB, turned upright, 16-bit when the file is
transparent::Image load(const QString& path);
transparent::Image fromQImage(QImage image);

// Shares the pixels where Qt has a matching format
QImage toQImage(std::shared_ptr<const transparent::Image> image);

// The extension picks the format, quality runs from 1 to 100 and only matters for JPEG and WebP
void save(const std::shared_ptr<const transparent::Image>& image, const QString& path, int quality);

} // namespace ImageFile
