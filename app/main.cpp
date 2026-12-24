#include "Editor.h"

#include <QGuiApplication>
#include <QIcon>
#include <QNetworkProxyFactory>
#include <QQmlApplicationEngine>
#include <QQuickStyle>

int main(int argc, char** argv) {
#ifdef Q_OS_LINUX
    // KDE's own dialogs only work in Qt Widgets programs, the portal shows the same ones to all
    qputenv("QT_QPA_PLATFORMTHEME", "xdgdesktopportal");
#endif
    QGuiApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("transparent"));
    QCoreApplication::setApplicationName(QStringLiteral("transparent"));
    QCoreApplication::setApplicationVersion(QStringLiteral(TRANSPARENT_VERSION));
    QGuiApplication::setApplicationDisplayName(QStringLiteral("Transparent"));
    QGuiApplication::setDesktopFileName(QStringLiteral("transparent"));
    QGuiApplication::setWindowIcon(QIcon(QStringLiteral(":/icon.png")));
    QNetworkProxyFactory::setUseSystemConfiguration(true);
    QQuickStyle::setStyle(QStringLiteral("Basic"));

    QQmlApplicationEngine engine;
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("Transparent", "Main");
    QList<QUrl> files;
    for (const QString& argument : app.arguments().mid(1)) {
        files << QUrl::fromUserInput(argument, QDir::currentPath(), QUrl::AssumeLocalFile);
    }
    if (!files.isEmpty()) {
        engine.singletonInstance<Editor*>("Transparent", "Editor")->open(files);
    }
    return QGuiApplication::exec();
}
