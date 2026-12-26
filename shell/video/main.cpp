// SPDX-License-Identifier: GPL-2.0-or-later
// Videos: plays films from files. A program of its own, in the sandbox for apps that are not part of EliOS
// (Applications::sandbox): decoders of films have had many holes, and a file may come from anywhere. It has no network, and
// sees the user's folders only to read.
//   elios-video [FILE]
#include "../src/config.h"
#include "../src/images.h"
#include "../src/meanings.h"
#include "../src/shown.h"
#include "../web/awake.h"
#include "film.h"
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>

int main(int argc, char *argv[])
{
    if (!qEnvironmentVariableIsSet("QT_QUICK_BACKEND"))
        QQuickWindow::setSceneGraphBackend("software"); // project_log.md, D4
    if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "wayland");
    qputenv("QT_WAYLAND_DISABLE_WINDOWDECORATION", "1");
    Shown::prepare();
    QGuiApplication app(argc, argv);
    app.setApplicationName("elios-video");
    app.setOrganizationName("elios");
    app.setDesktopFileName("video");
    Config::shared()->look(qEnvironmentVariable("ELIOS_LOOK"));
    qmlRegisterSingletonType<Config>("EliOS.System", 1, 0, "Config", [](QQmlEngine *, QJSEngine *) -> QObject * {
        QJSEngine::setObjectOwnership(Config::shared(), QJSEngine::CppOwnership);
        return Config::shared();
    });
    qmlRegisterSingletonType<Meanings>("EliOS.System", 1, 0, "Meanings", [](QQmlEngine *, QJSEngine *) -> QObject * { return new Meanings(nullptr, false); });
    qmlRegisterType<Shown>("EliOS.System", 1, 0, "Shown");
    qmlRegisterType<Awake>("EliOS.System", 1, 0, "Awake");
    qmlRegisterType<Film>("EliOS.System", 1, 0, "Film");
    qmlRegisterSingletonType<Shelf>("EliOS.System", 1, 0, "Shelf", [](QQmlEngine *, QJSEngine *) -> QObject * { return new Shelf; });
    QQmlApplicationEngine engine;
    engine.addImageProvider("glyph", new GlyphProvider);
    engine.rootContext()->setContextProperty("Arguments", app.arguments().mid(1));
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("EliOS.Video", "Videos");
    return app.exec();
}
