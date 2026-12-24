#include "ImageFile.h"

#include "transparent/Error.h"
#include "transparent/ImageOps.h"

#include <QColorSpace>
#include <QCoreApplication>
#include <QFileInfo>
#include <QImageReader>
#include <QImageWriter>
#include <QSaveFile>

#include <cstring>

using namespace transparent;

namespace ImageFile {

QStringList readableExtensions() {
    static const QStringList extensions = [] {
        QStringList result;
        for (const QByteArray& format : QImageReader::supportedImageFormats()) {
            // Documents and icons are not photos
            if (format != "pdf" && format != "svg" && format != "svgz" && format != "ico" &&
                format != "icns" && format != "cur") {
                result << QString::fromLatin1(format).toLower();
            }
        }
        return result;
    }();
    return extensions;
}

bool isReadable(const QString& path) {
    return readableExtensions().contains(QFileInfo(path).suffix().toLower());
}

Image load(const QString& path) {
    QImageReader reader(path);
    reader.setAutoTransform(true);
    reader.setDecideFormatFromContent(true);
    QImage image = reader.read();
    if (image.isNull()) {
        throw Error(QCoreApplication::translate("ImageFile", "Could not open %1: %2")
                        .arg(QFileInfo(path).fileName(), reader.errorString())
                        .toStdString());
    }
    return fromQImage(std::move(image));
}

Image fromQImage(QImage image) {
    const bool deep = image.depth() > 32 || image.format() == QImage::Format_Grayscale16 ||
                      image.format() == QImage::Format_RGB30 ||
                      image.format() == QImage::Format_BGR30;
    const bool alpha = image.hasAlphaChannel();
    const QColorSpace space = image.colorSpace();
    if (space.isValid() && space != QColorSpace::SRgb) {
        image.convertToColorSpace(QColorSpace::SRgb);
    }
    image.convertTo(deep ? QImage::Format_RGBA64
                         : (alpha ? QImage::Format_RGBA8888 : QImage::Format_RGB888));
    const Size size{image.width(), image.height()};
    if (!deep) {
        return Image::copyOf({image.constBits(), size, image.bytesPerLine(),
                              alpha ? PixelFormat::Rgba8 : PixelFormat::Rgb8});
    }
    if (alpha) {
        return Image::copyOf({image.constBits(), size, image.bytesPerLine(), PixelFormat::Rgba16});
    }
    Image result(size, PixelFormat::Rgb16);
    for (int y = 0; y < size.height; ++y) {
        const uchar* source = image.constScanLine(y);
        std::uint8_t* target = result.row(y);
        for (int x = 0; x < size.width; ++x) {
            std::memcpy(target + x * 6, source + x * 8, 6);
        }
    }
    return result;
}

QImage toQImage(std::shared_ptr<const Image> image) {
    const Size size = image->size();
    if (image->format() == PixelFormat::Rgb16) {
        QImage result(size.width, size.height, QImage::Format_RGBX64);
        for (int y = 0; y < size.height; ++y) {
            const std::uint8_t* source = image->row(y);
            uchar* target = result.scanLine(y);
            for (int x = 0; x < size.width; ++x) {
                std::memcpy(target + x * 8, source + x * 6, 6);
                std::memset(target + x * 8 + 6, 0xff, 2);
            }
        }
        result.setColorSpace(QColorSpace::SRgb);
        return result;
    }
    const auto format = [&] {
        switch (image->format()) {
            case PixelFormat::Gray8: return QImage::Format_Grayscale8;
            case PixelFormat::Rgba8: return QImage::Format_RGBA8888;
            case PixelFormat::Rgba16: return QImage::Format_RGBA64;
            default: return QImage::Format_RGB888;
        }
    }();
    auto* owner = new std::shared_ptr<const Image>(image);
    QImage result(image->row(0), size.width, size.height, image->stride(), format,
                  [](void* data) { delete static_cast<std::shared_ptr<const Image>*>(data); },
                  owner);
    result.setColorSpace(QColorSpace::SRgb);
    return result;
}

void save(const std::shared_ptr<const Image>& image, const QString& path, int quality) {
    const QByteArray format = QFileInfo(path).suffix().toLower().toLatin1();
    const bool jpeg = format == "jpg" || format == "jpeg";
    std::shared_ptr<const Image> source = image;
    if (jpeg && channelCount(image->format()) == 4) {
        source = std::make_shared<const Image>(flatten(*image, {255, 255, 255}));
    }
    const auto fail = [&](const QString& reason) {
        throw Error(QCoreApplication::translate("ImageFile", "Could not save %1: %2")
                        .arg(QFileInfo(path).fileName(), reason)
                        .toStdString());
    };
    // Writes beside the target first, so a failure never damages an existing file
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        fail(file.errorString());
    }
    QImageWriter writer(&file, format);
    if (jpeg || format == "webp") {
        writer.setQuality(quality);
    }
    writer.setOptimizedWrite(jpeg);
    if (!writer.write(toQImage(source))) {
        fail(writer.errorString());
    }
    if (!file.commit()) {
        fail(file.errorString());
    }
}

} // namespace ImageFile
