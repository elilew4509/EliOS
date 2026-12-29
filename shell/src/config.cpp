// SPDX-License-Identifier: GPL-2.0-or-later
#include "config.h"
#include <QDir>
#include <QFileInfo>
#include <QLockFile>
#include <QSettings>
#include <QStandardPaths>
#include <QTimeZone>
#include <ctime>

const QVariantMap &Config::defaults()
{
    static const QVariantMap map{
        {"darkTheme", true},
        {"phosphor", "green"},        // Theme.qml; or "#rrggbb"
        {"wallpaper", "scan"},
        {"lockWithoutPin", true},       // a lock screen that a swipe opens
        {"lockPond", true},             // fish on the lock screen; pond.h says what the others are
        {"fishColors", "natural"},      // or "theme", or "#rrggbb"
        {"fishTypes", QStringList{"kohaku", "sanke", "showa", "tancho", "ogon"}},
        {"fishSize", 1.0},
        {"fishSpeed", 1.0},
        {"fishCount", 6},
        {"fishShy", true},
        {"fishRipples", true},
        {"fishLeaves", true},
        {"clock24h", true},
        {"showMeters", true},         // processor and GPU in the status bar
        {"brightness", 0.6},
        {"volume", 0.75},             // of the speakers; about -18 dB, as at the start
        {"headphoneVolume", 0.4},     // of Bluetooth headphones
        {"headphoneMuted", false},
        {"autoRotate", true},
        {"rotation", "90"},           // the panel is portrait; 90 is landscape
        {"screenOffSeconds", 120},
        {"sleepSeconds", 0},          // 0: never. Off until tested on our own iPad.
        {"showKeyboard", true},
        {"keyboardLayout", "qwerty"},
        {"suggestions", "en"},          // words.h; "" for none
        {"spelling", true},             // Notes marks misspelled English words
        {"learnWords", true},
        {"capitals", true},             // at the start of a sentence
        {"hardwareLayout", "us -"},     // of real keyboards: XKB's layout and variant
        {"capsLock", ""},               // or "ctrl:nocaps", "caps:escape": XKB options
        {"keyboardAlways", false},      // the on-screen keyboard also beside a real one
        {"bookSize", 100},              // percent, of the text of books in Reader
        {"doNotDisturb", false},
        {"offlineApps", QStringList{}}, // apps without network
        {"openWith", QStringList{}},   // "type=app": the user's choice in Files
        {"fileApps", QStringList{}},    // apps that see the user's folders
        {"dock", QStringList{"elios-files", "elios-settings", "foot"}},
        {"homeToday", true},            // appointments and alarms on the home screen
        {"homeOrder", QStringList{}},   // apps on the home screen, in the user's order; new ones come after them
        {"homeHidden", QStringList{"foot"}},  // apps that only the search shows; the terminal is in the dock
        {"doubleSpaced", false},        // Word and PDF files made of notes
        {"gestureBottom", "home"},
        {"gestureBottomHold", "overview"},
        {"gestureLeft", "back"},
        {"gestureRight", "back"},
        {"gestureTopLeft", "notifications"},
        {"gestureTopRight", "control-center"},
        {"developer", false},
        {"timeZone", ""},               // as in /usr/share/zoneinfo; "" is the system's, UTC
        {"alarms", QStringList{}},      // alarms.h
        {"timerEnd", 0.0},              // milliseconds since 1970; 0: not running
        {"timerLeft", 0.0},             // milliseconds, while paused
        {"timerLength", 300.0},         // seconds
        {"stopwatchStart", 0.0},        // as timerEnd
        {"stopwatchBefore", 0.0},       // milliseconds measured before the last start
        {"stopwatchLaps", QStringList{}},
    };
    return map;
}

Config *Config::shared()
{
    static auto *config = new Config; // for as long as the process
    return config;
}

Config::Config(QObject *parent) : QQmlPropertyMap(this, parent)
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/elios";
    QDir().mkpath(dir);
    m_path = dir + "/settings.conf";
    load();
    applyTimeZone();
    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(150); // a slider being dragged is one write, not fifty
    connect(&m_saveTimer, &QTimer::timeout, this, &Config::save);
    connect(this, &QQmlPropertyMap::valueChanged, this, [this](const QString &key) {
        if (!m_dirty.contains(key))
            m_dirty << key;
        m_saveTimer.start();
        if (key == "timeZone")
            applyTimeZone();
        emit updated(key);
    });
    // QSettings replaces the file, so watch the directory.
    m_watcher.addPath(dir);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, &Config::load);
}

// For this process and the apps it starts.
void Config::applyTimeZone()
{
    static const QByteArray before = qgetenv("TZ");
    const QByteArray zone = value("timeZone").toString().toUtf8();
    if (!zone.isEmpty() && QTimeZone::isTimeZoneIdAvailable(zone))
        qputenv("TZ", zone);
    else if (before.isEmpty())
        qunsetenv("TZ");
    else
        qputenv("TZ", before);
    tzset();
}

QStringList Config::timeZones() const
{
    QStringList out;
    for (const QByteArray &id : QTimeZone::availableTimeZoneIds())
        if (id.contains('/') && !id.startsWith("Etc/") && !id.startsWith("SystemV/") && !id.startsWith("US/"))
            out << QString::fromUtf8(id);
    return out;
}

QString Config::currentZone() const
{
    const QString mine = value("timeZone").toString(), system = QString::fromUtf8(QTimeZone::systemTimeZoneId());
    return !mine.isEmpty() ? mine : system.contains('/') && !system.startsWith("Etc/") ? system : QString();
}

void Config::load()
{
    const QSettings file(m_path, QSettings::IniFormat);
    const QVariantMap &d = defaults();
    for (auto it = d.begin(); it != d.end(); ++it) {
        if (m_dirty.contains(it.key()))
            continue; // ours is newer
        QVariant v = file.value(it.key(), it.value());
        // The file holds text; give each value the type of its default, or the default itself.
        if (it.value().typeId() == QMetaType::QStringList)
            v = v.toStringList();
        else if (!v.convert(it.value().metaType()))
            v = it.value();
        if (value(it.key()) != v) {
            insert(it.key(), v);
            if (it.key() == "timeZone")
                applyTimeZone(); // here, because QML hears of the change before any C++ that is connected to it
            emit updated(it.key());
        }
    }
}

void Config::save()
{
    {
        QSettings file(m_path, QSettings::IniFormat);
        for (const QString &key : std::as_const(m_dirty)) {
            QVariant v = value(key);
            const QVariant &d = defaults().value(key);
            if (d.isValid() && v.convert(d.metaType()) && v != d)
                file.setValue(key, v);
            else
                file.remove(key); // defaults stay out of the file, so updates can change them
        }
    }
    m_dirty.clear();
}

void Config::reset(const QString &key)
{
    if (defaults().contains(key))
        set(key, defaults().value(key));
}

void Config::look(const QString &how)
{
    const QStringList parts = how.split(' ');
    if (parts.size() != 3)
        return;
    set("phosphor", parts[0]);
    set("darkTheme", parts[1] == "dark");
    set("clock24h", parts[2] == "24");
}

void Config::set(const QString &key, const QVariant &value)
{
    insert(key, value); // unlike a change from QML, this doesn't say valueChanged
    if (!m_dirty.contains(key))
        m_dirty << key;
    m_saveTimer.start();
    emit updated(key);
}
