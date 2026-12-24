#include "Editor.h"
#include "Gif.h"

#include <QGuiApplication>
#include <QPainter>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

namespace {

QtMessageHandler previousHandler = nullptr;
QStringList qmlWarnings;

void collectWarnings(QtMsgType type, const QMessageLogContext& context, const QString& text) {
    if (text.contains(".qml")) {
        qmlWarnings << text;
    }
    previousHandler(type, context, text);
}

} // namespace

// Drives the real window. Set TRANSPARENT_SCREENSHOTS to a folder to keep pictures of each state,
// and TRANSPARENT_TEST_PHOTO to use a real photo in them.
class TestApp : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() {
        previousHandler = qInstallMessageHandler(collectWarnings);
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName("transparent-test");
        QCoreApplication::setApplicationName("transparent-test");
        QCoreApplication::setApplicationVersion("test");
        QDir(modelFolder()).removeRecursively();
        QSettings().clear();
        const QString source = qEnvironmentVariable("TRANSPARENT_TEST_MODELS");
        qputenv("TRANSPARENT_MODEL_SOURCE", QUrl::fromLocalFile(source + '/').toEncoded());
        hasModels_ = !source.isEmpty();

        QQuickStyle::setStyle("Basic");
        engine_.loadFromModule("Transparent", "Main");
        QCOMPARE(engine_.rootObjects().size(), 1);
        window_ = qobject_cast<QQuickWindow*>(engine_.rootObjects().front());
        editor_ = engine_.singletonInstance<Editor*>("Transparent", "Editor");
        QVERIFY(editor_);
        QVERIFY(QTest::qWaitForWindowExposed(window_));

        photo_ = folder_.filePath("ball.png");
        QImage image(640, 420, QImage::Format_RGB888);
        QPainter painter(&image);
        QLinearGradient sky(0, 0, 640, 0);
        sky.setColorAt(0, QColor(70, 130, 150));
        sky.setColorAt(1, QColor(80, 190, 150));
        painter.fillRect(image.rect(), sky);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        QRadialGradient ball(280, 170, 200);
        ball.setColorAt(0, QColor(255, 120, 90));
        ball.setColorAt(1, QColor(130, 20, 20));
        painter.setBrush(ball);
        painter.drawEllipse(QPoint(320, 210), 130, 130);
        painter.end();
        QVERIFY(image.save(photo_));
        QVERIFY(image.save(folder_.filePath("second.png")));
        const QString real = qEnvironmentVariable("TRANSPARENT_TEST_PHOTO");
        if (!real.isEmpty()) {
            photo_ = real;
        }
    }

    void cleanupTestCase() {
        QDir(modelFolder()).removeRecursively();
        QCOMPARE(qmlWarnings, QStringList());
    }

    void startsEmpty() {
        QCOMPARE(editor_->current(), -1);
        shoot("1-welcome");
    }

    void opensPhotos() {
        editor_->open({QUrl::fromLocalFile(photo_)});
        waitUntilIdle();
        QVERIFY(!before().isEmpty());
        QVERIFY(after().isEmpty());
        QVERIFY(!editor_->isEdited());
    }

    void waitsForModels() {
        editor_->setProperty("background", Editor::Remove);
        QTest::qWait(50);
        QVERIFY(!editor_->property("rendering").toBool());
        shoot("2-model-needed");
    }

    void removesTheBackground() {
        if (!install({"ben2", "vitmatte-small"})) {
            QSKIP("needs TRANSPARENT_TEST_MODELS");
        }
        waitUntilIdle();
        QVERIFY(after().full().hasAlphaChannel());
        QCOMPARE(after().size(), before().size());
        QVERIFY(after().full().pixelColor(3, 3).alpha() < 20);
        shoot("3-removed");
    }

    void brushesCorrectTheCutout() {
        if (!install({"ben2", "vitmatte-small"})) {
            QSKIP("needs TRANSPARENT_TEST_MODELS");
        }
        editor_->stroke(Editor::KeepBrush, QPolygonF({{5, 5}, {40, 5}}), 20);
        waitUntilIdle();
        QCOMPARE(after().full().pixelColor(10, 5).alpha(), 255);
        QVERIFY(editor_->hasTouchUpStrokes());
        editor_->undoStroke(Editor::KeepBrush);
        waitUntilIdle();
        QVERIFY(after().full().pixelColor(10, 5).alpha() < 20);
    }

    void blursAndColours() {
        if (!install({"depth-anything-v2-small"})) {
            QSKIP("needs TRANSPARENT_TEST_MODELS");
        }
        editor_->setProperty("background", Editor::Blur);
        waitUntilIdle();
        QVERIFY(!after().full().hasAlphaChannel());
        shoot("4-blur");
        editor_->setProperty("background", Editor::Colour);
        editor_->setProperty("backgroundColour", QColor(Qt::blue));
        waitUntilIdle();
        QVERIFY(after().full().pixelColor(3, 3).blue() > 230);
    }

    void erasesWithTheMouse() {
        if (!install({"lama-inpaint"})) {
            QSKIP("needs TRANSPARENT_TEST_MODELS");
        }
        editor_->setProperty("background", Editor::Keep);
        QTest::qWait(100);
        QVERIFY2(after().isEmpty(), "an older result replaced the original");
        QObject* panel = findWith("brushSize", "brush");
        QVERIFY(panel);
        panel->setProperty("brush", int(Editor::EraseBrush));
        const QPoint middle(460, 400);
        QTest::mousePress(window_, Qt::LeftButton, {}, middle);
        QTest::mouseMove(window_, middle + QPoint(60, 10));
        QTest::qWait(20);
        shoot("5-erasing");
        QTest::mouseRelease(window_, Qt::LeftButton, {}, middle + QPoint(60, 10));
        QVERIFY(editor_->hasEraseStrokes());
        waitUntilIdle();
        QVERIFY(!after().isEmpty());
        shoot("5-erased");
        panel->setProperty("brush", -1);
        editor_->clearStrokes(Editor::EraseBrush);
        waitUntilIdle();
        QVERIFY(after().isEmpty());
    }

    void enlargesAndExports() {
        if (!install({"compact-2x"})) {
            QSKIP("needs TRANSPARENT_TEST_MODELS");
        }
        editor_->setProperty("upscaleModel", "compact-2x");
        editor_->setProperty("upscale", 2);
        waitUntilIdle();
        QCOMPARE(after().size(), before().size() * 2);
        shoot("6-enlarged");

        const QString target = folder_.filePath("out.jpg");
        QSignalSpy notice(editor_, &Editor::notice);
        editor_->exportCurrent(QUrl::fromLocalFile(target), 90);
        waitUntilIdle();
        QCOMPARE(notice.size(), 1);
        QCOMPARE(notice.at(0).at(1).toBool(), false);
        QCOMPARE(QImage(target).size(), before().size() * 2);
    }

    void exportsEveryPhoto() {
        if (!install({"compact-2x"})) {
            QSKIP("needs TRANSPARENT_TEST_MODELS");
        }
        editor_->open({QUrl::fromLocalFile(folder_.filePath("ball.png")),
                       QUrl::fromLocalFile(folder_.filePath("second.png"))});
        waitUntilIdle();
        const int count = editor_->photos()->rowCount();
        shoot("7-several");
        QVERIFY(QDir(folder_.path()).mkdir("all"));
        const QDir out(folder_.filePath("all"));
        editor_->exportAll(QUrl::fromLocalFile(out.path()), "webp", 90);
        waitUntilIdle();
        QCOMPARE(int(out.entryList({"*-edited.webp"}).size()), count);
        QCOMPARE(QImage(out.filePath("second-edited.webp")).size(), QSize(1280, 840));
    }

    void opensSheets() {
        for (const auto& [property, name] : {std::pair{"format", "8-export"},
                                             {"importError", "9-settings"}}) {
            QObject* sheet = findWith(property, "title");
            QVERIFY(sheet);
            QMetaObject::invokeMethod(sheet, "open");
            QTRY_VERIFY(sheet->property("opened").toBool());
            shoot(name);
            QMetaObject::invokeMethod(sheet, "close");
            QTRY_VERIFY(!sheet->property("visible").toBool());
        }
    }

    void editsAnimations() {
        if (!install({"ben2", "vitmatte-small"})) {
            QSKIP("needs TRANSPARENT_TEST_MODELS");
        }
        editor_->resetEdits();
        const QString source = folder_.filePath("moving.gif");
        Gif::Writer writer(source);
        for (int i = 0; i < 4; ++i) {
            QImage frame(200, 140, QImage::Format_RGBA8888);
            frame.fill(QColor(60, 150, 170));
            QPainter painter(&frame);
            painter.setBrush(QColor(230, 80, 60));
            painter.drawEllipse(30 + 20 * i, 30, 80, 80);
            painter.end();
            writer.add({frame, 10});
        }
        writer.finish();
        editor_->open({QUrl::fromLocalFile(source)});
        waitUntilIdle();
        QVERIFY(editor_->property("animated").toBool());
        QVERIFY(editor_->exportFormats().contains("gif"));
        editor_->setProperty("background", Editor::Remove);
        waitUntilIdle();
        const QString target = folder_.filePath("cut.gif");
        editor_->exportCurrent(QUrl::fromLocalFile(target), 90);
        waitUntilIdle();
        Gif::Reader reader(target);
        QCOMPARE(reader.count(), 4);
        for (int i = 0; i < 4; ++i) {
            const auto frame = reader.next();
            QVERIFY(frame);
            QCOMPARE(frame->image.pixelColor(2, 2).alpha(), 0);
            QCOMPARE(frame->image.pixelColor(70 + 20 * i, 70).alpha(), 255);
        }
    }

    void closesPhotos() {
        editor_->resetEdits();
        QVERIFY(!editor_->isEdited());
        while (editor_->photos()->rowCount()) {
            const int count = editor_->photos()->rowCount();
            editor_->close(0);
            QCOMPARE(editor_->photos()->rowCount(), count - 1);
            QCOMPARE(editor_->current(), count > 1 ? std::max(editor_->current(), 0) : -1);
            waitUntilIdle();
        }
        QVERIFY(before().isEmpty());

        QSignalSpy notice(editor_, &Editor::notice);
        editor_->open({QUrl::fromLocalFile("/nowhere/missing.png")});
        QCOMPARE(notice.size(), 1);
        QCOMPARE(editor_->photos()->rowCount(), 0);
    }

private:
    static QString modelFolder() {
        return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/models";
    }

    Picture before() const { return editor_->property("before").value<Picture>(); }
    Picture after() const { return editor_->property("after").value<Picture>(); }

    void waitUntilIdle() {
        QTRY_VERIFY_WITH_TIMEOUT(!editor_->property("loading").toBool() &&
                                     !editor_->property("rendering").toBool() &&
                                     !editor_->property("exporting").toBool(),
                                 60000);
    }

    bool install(const QStringList& keys) {
        if (!hasModels_) {
            return false;
        }
        for (const QString& key : keys) {
            editor_->models()->install(key);
        }
        return QTest::qWaitFor([&] {
            return std::all_of(keys.begin(), keys.end(), [this](const QString& key) {
                return editor_->models()->isInstalled(key);
            });
        });
    }

    QObject* findWith(const char* first, const char* second) const {
        for (QObject* object : window_->findChildren<QObject*>()) {
            if (object->metaObject()->indexOfProperty(first) >= 0 &&
                object->metaObject()->indexOfProperty(second) >= 0) {
                return object;
            }
        }
        return nullptr;
    }

    void shoot(const QString& name) {
        const QString folder = qEnvironmentVariable("TRANSPARENT_SCREENSHOTS");
        if (!folder.isEmpty()) {
            QTest::qWait(400);
            QVERIFY(window_->grabWindow().save(QDir(folder).filePath(name + ".png")));
        }
    }

    QQmlApplicationEngine engine_;
    QQuickWindow* window_ = nullptr;
    Editor* editor_ = nullptr;
    QTemporaryDir folder_;
    QString photo_;
    bool hasModels_ = false;
};

QTEST_MAIN(TestApp)
#include "test_app.moc"
