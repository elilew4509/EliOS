// SPDX-License-Identifier: GPL-2.0-or-later
// The web, for sites that are apps (YouTube, Canvas) and for all others. A program of its own, since the engine is large
// and must only be loaded by those who need it. It runs in the sandbox for apps that are not part of EliOS
// (Applications::sandbox), and the engine has one more of its own around each page.
//   elios-web [--app youtube|canvas|https://...] [--id DESKTOP-ID] [https://...]
#include "awake.h"
#include "doorbell.h"
#include "shelf.h"
#include "../src/config.h"
#include "../src/images.h"
#include "../src/meanings.h"
#include "../src/shown.h"
#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QUrl>
#include <QtWebEngineQuick/qtwebenginequickglobal.h>
#include <dlfcn.h>

int main(int argc, char *argv[])
{
    if (!qEnvironmentVariableIsSet("QT_QUICK_BACKEND"))
        QQuickWindow::setSceneGraphBackend("software"); // project_log.md, D4
    if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "wayland");
    qputenv("QT_WAYLAND_DISABLE_WINDOWDECORATION", "1");
    // Pages that have a dark side show it when EliOS is dark. Without a desktop's theme Qt can't be told so; the engine can.
    const QByteArray scheme = qgetenv("ELIOS_LOOK").contains(" light ") ? ",preferredColorScheme=1" : ",preferredColorScheme=0";
    qputenv("QTWEBENGINE_CHROMIUM_FLAGS", ELIOS_WEB_FLAGS + scheme + ' ' + qgetenv("QTWEBENGINE_CHROMIUM_FLAGS"));
    // The engine's processes are Qt's own program. They take the same libraries for the GPU as this one: none (nogpu/meson.build).
    if (Dl_info egl; dladdr(dlsym(RTLD_DEFAULT, "eglGetDisplay"), &egl) && !qEnvironmentVariableIsSet("LD_LIBRARY_PATH"))
        qputenv("LD_LIBRARY_PATH", QFileInfo(QFile::decodeName(egl.dli_fname)).path().toUtf8());
    QtWebEngineQuick::initialize();

    QGuiApplication app(argc, argv);
    QCommandLineParser options;
    options.addOptions({{"app", {}, "site"}, {"id", {}, "id", "web"}});
    options.addPositionalArgument("address", {});
    options.process(app);
    app.setApplicationName("elios-web");
    app.setOrganizationName("elios");
    app.setDesktopFileName(options.value("id"));

    // The sandbox hides the user's settings. What the look needs comes with the environment.
    Config::shared()->look(qEnvironmentVariable("ELIOS_LOOK"));
    qmlRegisterSingletonType<Config>("EliOS.System", 1, 0, "Config", [](QQmlEngine *, QJSEngine *) -> QObject * {
        QJSEngine::setObjectOwnership(Config::shared(), QJSEngine::CppOwnership);
        return Config::shared();
    });
    qmlRegisterType<Awake>("EliOS.System", 1, 0, "Awake");
    qmlRegisterSingletonType<Meanings>("EliOS.System", 1, 0, "Meanings", [](QQmlEngine *, QJSEngine *) -> QObject * { return new Meanings(nullptr, false); });
    qmlRegisterType<Shown>("EliOS.System", 1, 0, "Shown");
    // Only addresses of the web: a file or a script is not what somebody meant to open here.
    QString address = options.positionalArguments().value(0);
    if (const QString scheme = QUrl(address).scheme(); scheme != "https" && scheme != "http")
        address.clear();
    QDir().mkpath(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation));
    Doorbell bell(options.value("id"));
    if (bell.answered(address))
        return 0;
    bell.listen();

    QQmlApplicationEngine engine;
    engine.addImageProvider("glyph", new GlyphProvider);
    engine.rootContext()->setContextProperty("StartApp", options.value("app"));
    engine.rootContext()->setContextProperty("StartAddress", address);
    engine.rootContext()->setContextProperty("Doorbell", &bell);
    Shelf shelf;
    engine.rootContext()->setContextProperty("Shelf", &shelf);
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("EliOS.Web", "Web");
    return app.exec();
}
