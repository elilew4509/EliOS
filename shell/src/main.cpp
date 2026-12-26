// SPDX-License-Identifier: GPL-2.0-or-later
// One program for the shell and every EliOS app, chosen by the name it is started with
// (elios-shell, elios-settings, ...). Running apps then share its code in memory.
#include "alarms.h"
#include "arrivals.h"
#include "applications.h"
#include "audio.h"
#include "bluetooth.h"
#include "calendar.h"
#include "catalogue.h"
#include "compositor.h"
#include "config.h"
#include "device.h"
#include "document.h"
#include "exchange.h"
#include "../web/awake.h"
#include "marks.h"
#include "shown.h"
#include "files.h"
#include "filework.h"
#include "finder.h"
#include "headphones.h"
#include "images.h"
#include "keyboard.h"
#include "meters.h"
#include "meanings.h"
#include "notes.h"
#include "notifications.h"
#include "nowplaying.h"
#include "paper.h"
#include "pictures.h"
#include "pin.h"
#include "player.h"
#include "report.h"
#include "screenshot.h"
#include "storage.h"
#include "pond.h"
#include "sketchpad.h"
#include "spelling.h"
#include "textfile.h"
#include "wifi.h"
#include "words.h"
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <functional>

// Created when QML first uses it: the calculator needs no Bluetooth.
template <typename T> static void singleton(const char *name)
{
    qmlRegisterSingletonType<T>("EliOS.System", 1, 0, name, [](QQmlEngine *, QJSEngine *) -> QObject * { return new T; });
}

int main(int argc, char *argv[])
{
    QString name = QFileInfo(QString::fromLocal8Bit(argv[0])).fileName();
    const QHash<QString, QString> apps{{"elios-settings", "Settings"}, {"elios-monitor", "Monitor"},
        {"elios-calculator", "Calculator"}, {"elios-files", "Files"}, {"elios-text", "Editor"}, {"elios-viewer", "Viewer"},
        {"elios-store", "Store"}, {"elios-notes", "NotesApp"}, {"elios-clock", "ClockApp"}, {"elios-calendar", "CalendarApp"}, {"elios-sketch", "Sketch"}, {"elios-music", "MusicApp"}, {"elios-reader", "Reader"}, {"elios-dictionary", "Dictionary"}};
    const bool shell = name == "elios-shell";
    if (!shell && !apps.contains(name)) {
        fprintf(stderr, "Start EliOS programs by their own name, such as elios-shell or elios-settings.\n");
        return 2;
    }
    if (name == "elios-calendar" && argc == 3 && !qstrcmp(argv[1], "--update")) { // no window: fetches the calendars the user follows
        QCoreApplication app(argc, argv);
        return Feed::fetch(atoi(argv[2]));
    }
    // Drawing on the CPU is the design, not a fallback (project_log.md, D4). Set
    // QT_QUICK_BACKEND=rhi to try the GPU.
    if (!qEnvironmentVariableIsSet("QT_QUICK_BACKEND"))
        QQuickWindow::setSceneGraphBackend("software");
    if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "wayland");
    qputenv("QT_WAYLAND_DISABLE_WINDOWDECORATION", "1");
    if (QQuickWindow::sceneGraphBackend() == "software")
        qputenv("QT_WAYLAND_DISABLE_HW_INTEGRATION", "1"); // it would look for a GPU
    if (!shell)
        Shown::prepare();

    QGuiApplication app(argc, argv);
    app.setApplicationName(name);
    app.setApplicationVersion(ELIOS_VERSION);
    app.setDesktopFileName(name);
    app.setQuitOnLastWindowClosed(!shell);
    if (QIcon::themeName().isEmpty() || QIcon::themeName() == "hicolor")
        QIcon::setThemeName("Adwaita");
    QIcon::setFallbackThemeName("hicolor");

    qmlRegisterSingletonType<Config>("EliOS.System", 1, 0, "Config", [](QQmlEngine *, QJSEngine *) -> QObject * {
        QJSEngine::setObjectOwnership(Config::shared(), QJSEngine::CppOwnership);
        return Config::shared();
    });
    singleton<Device>("Device");
    singleton<Meters>("Meters");
    singleton<Wifi>("Wifi");
    singleton<Bluetooth>("Bluetooth");
    singleton<Audio>("Audio");
    singleton<Applications>("Applications");
    singleton<Files>("FileSystem");
    singleton<FileWork>("FileWork");
    singleton<Exchange>("Exchange");
    qmlRegisterType<Awake>("EliOS.System", 1, 0, "Awake");
    singleton<TextFile>("TextFile");
    singleton<Pin>("Pin");
    singleton<Catalogue>("Catalogue");
    singleton<Alarms>("Alarms");
    qmlRegisterSingletonType<Calendar>("EliOS.System", 1, 0, "Calendar", [](QQmlEngine *, QJSEngine *) -> QObject * {
        QJSEngine::setObjectOwnership(Calendar::shared(), QJSEngine::CppOwnership);
        return Calendar::shared();
    });
    singleton<Notes>("Notes");
    singleton<Meanings>("Meanings");
    qmlRegisterSingletonType<Spelling>("EliOS.System", 1, 0, "Spelling", [](QQmlEngine *, QJSEngine *) -> QObject * {
        QJSEngine::setObjectOwnership(Spelling::shared(), QJSEngine::CppOwnership);
        return Spelling::shared();
    });
    qmlRegisterType<Asked>("EliOS.System", 1, 0, "Asked");
    singleton<Paper>("Paper");
    qmlRegisterType<NoteStyle>("EliOS.System", 1, 0, "NoteStyle");
    qmlRegisterType<Shown>("EliOS.System", 1, 0, "Shown");
    qmlRegisterType<Pond>("EliOS.System", 1, 0, "Pond");
    qmlRegisterType<SketchPad>("EliOS.System", 1, 0, "SketchPad");
    singleton<Player>("Player");
    qmlRegisterType<MarkPad>("EliOS.System", 1, 0, "MarkPad");
    qmlRegisterSingletonType<Marks>("EliOS.System", 1, 0, "Marks", [](QQmlEngine *, QJSEngine *) -> QObject * {
        QJSEngine::setObjectOwnership(Marks::shared(), QJSEngine::CppOwnership);
        return Marks::shared();
    });
    qmlRegisterSingletonType<Document>("EliOS.System", 1, 0, "Document", [](QQmlEngine *, QJSEngine *) -> QObject * {
        QJSEngine::setObjectOwnership(Document::shared(), QJSEngine::CppOwnership);
        return Document::shared();
    });
    singleton<Songs>("Songs");
    singleton<Words>("Words");
    singleton<Storage>("Storage");
    singleton<Report>("Report");
    if (shell || name == "elios-settings")
        singleton<Compositor>("Compositor"); // Settings only measures with it
    if (shell) {
        singleton<NowPlaying>("NowPlaying");
        singleton<Finder>("Finder");
        singleton<Notifications>("Notifications");
        singleton<Keyboard>("Keyboard");
        singleton<Headphones>("Headphones");
        singleton<Screenshot>("Screenshot");
        singleton<Arrivals>("Arrivals");
    }
    QQmlApplicationEngine engine;
    engine.addImageProvider("icon", new IconProvider);
    engine.addImageProvider("glyph", new GlyphProvider);
    if (name == "elios-music")
        engine.addImageProvider("cover", new CoverProvider);
    if (name == "elios-viewer" || name == "elios-sketch")
        engine.addImageProvider("picture", new PictureProvider);
    if (name == "elios-reader")
        engine.addImageProvider("page", new PageProvider), engine.addImageProvider("marks", new MarksProvider);
    engine.rootContext()->setContextProperty("Arguments", app.arguments().mid(1));
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule(shell ? "EliOS.Shell" : "EliOS.Apps", shell ? "Shell" : apps[name]);
    return app.exec();
}
