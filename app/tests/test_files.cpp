#include "Gif.h"
#include "ImageFile.h"
#include "ModelStore.h"
#include "transparent/Error.h"

#include <QColorSpace>
#include <QImageWriter>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <cstring>

using namespace transparent;

class TestFiles : public QObject {
    Q_OBJECT

private slots:
    void loadsEveryDepth_data() {
        QTest::addColumn<QImage::Format>("stored");
        QTest::addColumn<int>("expected");
        QTest::newRow("rgb") << QImage::Format_RGB888 << int(PixelFormat::Rgb8);
        QTest::newRow("rgba") << QImage::Format_RGBA8888 << int(PixelFormat::Rgba8);
        QTest::newRow("deep") << QImage::Format_RGBX64 << int(PixelFormat::Rgb16);
        QTest::newRow("deep alpha") << QImage::Format_RGBA64 << int(PixelFormat::Rgba16);
        QTest::newRow("grey") << QImage::Format_Grayscale8 << int(PixelFormat::Rgb8);
    }

    void loadsEveryDepth() {
        QFETCH(QImage::Format, stored);
        QFETCH(int, expected);
        QImage image(31, 17, stored);
        image.fill(QColor(200, 200, 200));
        const QString path = folder_.filePath("depth.png");
        QVERIFY(image.save(path));
        const auto loaded = std::make_shared<const Image>(ImageFile::load(path));
        QCOMPARE(int(loaded->format()), expected);
        QCOMPARE(ImageFile::toQImage(loaded).pixelColor(30, 16).red(), 200);

        const QString copy = folder_.filePath("copy.png");
        ImageFile::save(loaded, copy, 90);
        QCOMPARE(int(ImageFile::load(copy).format()), expected);
    }

    void convertsToSrgb() {
        QImage image(8, 8, QImage::Format_RGB888);
        image.fill(QColor(0, 200, 0));
        image.setColorSpace(QColorSpace::DisplayP3);
        const Image converted = ImageFile::fromQImage(image);
        QVERIFY(converted.row(0)[1] > 200);
    }

    void jpegGetsWhiteBehindTransparency() {
        auto clear = std::make_shared<Image>(Size{16, 16}, PixelFormat::Rgba8);
        std::memset(clear->row(0), 0, 16 * 16 * 4);
        const QString path = folder_.filePath("clear.jpg");
        ImageFile::save(clear, path, 95);
        QVERIFY(QImage(path).pixelColor(8, 8).lightness() > 250);
    }

    void webpKeepsTransparency() {
        auto half = std::make_shared<Image>(Size{16, 16}, PixelFormat::Rgba8);
        std::memset(half->row(0), 128, 16 * 16 * 4);
        const QString path = folder_.filePath("half.webp");
        ImageFile::save(half, path, 90);
        QCOMPARE(QImage(path).pixelColor(8, 8).alpha(), 128);
    }

    void failuresKeepTheOldFile() {
        const QString path = folder_.filePath("old.unknown");
        QFile old(path);
        QVERIFY(old.open(QIODevice::WriteOnly));
        old.write("old");
        old.close();
        const auto image = std::make_shared<Image>(Size{4, 4}, PixelFormat::Rgb8);
        QVERIFY_THROWS_EXCEPTION(Error, ImageFile::save(image, path, 90));
        QCOMPARE(QFileInfo(path).size(), 3);
        QVERIFY_THROWS_EXCEPTION(Error, ImageFile::load(path));
    }

    void gifSurvivesARoundTrip_data() {
        QTest::addColumn<QSize>("size");
        QTest::newRow("tiny") << QSize(1, 1);
        QTest::newRow("small") << QSize(37, 21);
        QTest::newRow("fills the code table") << QSize(500, 400);
    }

    void gifSurvivesARoundTrip() {
        QFETCH(QSize, size);
        const QString path = folder_.filePath("animation.gif");
        std::vector<QImage> frames;
        Gif::Writer writer(path);
        for (int i = 0; i < 3; ++i) {
            QImage frame(size, QImage::Format_RGBA8888);
            unsigned state = 7u + static_cast<unsigned>(i);
            for (int y = 0; y < size.height(); ++y) {
                for (int x = 0; x < size.width(); ++x) {
                    state = state * 1103515245u + 12345u;
                    const int level = static_cast<int>(state >> 16) % 6 * 51;
                    const bool visible = x > 0 || y > 0 || size.width() == 1;
                    frame.setPixelColor(x, y, visible ? QColor(level, 255 - level, 40)
                                                      : QColor(0, 0, 0, 0));
                }
            }
            frames.push_back(frame);
            writer.add({frame, 5 + i});
        }
        writer.finish();

        QCOMPARE(Gif::isAnimated(path), true);
        Gif::Reader reader(path);
        QCOMPARE(reader.count(), 3);
        for (const QImage& expected : frames) {
            const auto frame = reader.next();
            QVERIFY(frame.has_value());
            const QImage actual = frame->image.convertToFormat(QImage::Format_RGBA8888);
            QCOMPARE(actual.size(), size);
            for (int y = 0; y < size.height(); ++y) {
                for (int x = 0; x < size.width(); ++x) {
                    if (actual.pixelColor(x, y).alpha() || expected.pixelColor(x, y).alpha()) {
                        QCOMPARE(actual.pixelColor(x, y), expected.pixelColor(x, y));
                    }
                }
            }
        }
        QVERIFY(!reader.next());
    }

    void modelsAreDownloadedAndChecked() {
        const QString source = qEnvironmentVariable("TRANSPARENT_TEST_MODELS");
        if (source.isEmpty()) {
            QSKIP("needs TRANSPARENT_TEST_MODELS");
        }
        const QDir folder(folder_.filePath("models"));
        ModelStore models(folder, QUrl::fromLocalFile(source + '/'));
        QVERIFY(models.path("compact-2x").isEmpty());
        QSignalSpy finished(&models, &ModelStore::finished);
        models.install("compact-2x");
        QVERIFY(models.progress("compact-2x") >= 0.0);
        QVERIFY(finished.wait());
        QCOMPARE(finished.at(0).at(1).toString(), QString());
        QVERIFY(QFileInfo::exists(models.path("compact-2x")));
        QCOMPARE(models.installedBytes(), models.bytes("compact-2x"));

        // Another file of the right size but the wrong content must not be accepted
        QTemporaryDir damaged;
        QFile file(damaged.filePath("scunet-denoise.onnx"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(QByteArray(models.bytes("scunet-denoise"), 'x'));
        file.close();
        ModelStore wrong(folder, QUrl::fromLocalFile(damaged.path() + '/'));
        QSignalSpy failed(&wrong, &ModelStore::finished);
        wrong.install("scunet-denoise");
        QVERIFY(failed.wait());
        QVERIFY(!failed.at(0).at(1).toString().isEmpty());
        QVERIFY(!wrong.isInstalled("scunet-denoise"));
        QVERIFY(!QFileInfo::exists(folder.filePath("scunet-denoise.onnx")));

        const QString own = folder_.filePath("my-upscaler.onnx");
        QVERIFY(QFile::copy(source + "/compact-2x.onnx", own));
        QCOMPARE(models.import(QUrl::fromLocalFile(own)), QString());
        QVERIFY(models.keysFor("upscale").contains("my-upscaler"));
        QVERIFY(!models.import(QUrl::fromLocalFile(own)).isEmpty());
        models.remove("my-upscaler");
        QVERIFY(!models.keysFor("upscale").contains("my-upscaler"));
        models.remove("compact-2x");
        QVERIFY(!models.isInstalled("compact-2x"));
    }

private:
    QTemporaryDir folder_;
};

QTEST_GUILESS_MAIN(TestFiles)
#include "test_files.moc"
