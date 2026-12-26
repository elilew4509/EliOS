// SPDX-License-Identifier: GPL-2.0-or-later
#include "nowplaying.h"
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>

static const QString PREFIX = "org.mpris.MediaPlayer2.", OBJECT = "/org/mpris/MediaPlayer2", PLAYER = "org.mpris.MediaPlayer2.Player";
static const QString PROPERTIES = "org.freedesktop.DBus.Properties";

NowPlaying::NowPlaying(QObject *parent) : QObject(parent)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    m_watcher.setConnection(bus);
    m_watcher.setWatchMode(QDBusServiceWatcher::WatchForOwnerChange);
    m_watcher.addWatchedService(PREFIX.chopped(1) + '*');
    connect(&m_watcher, &QDBusServiceWatcher::serviceOwnerChanged, this, [this](const QString &name, const QString &, const QString &owner) {
        if (!owner.isEmpty())
            follow(name); // the latest one counts
        else if (name == m_service)
            follow({});
    });
    if (bus.interface())
        for (const QString &name : bus.interface()->registeredServiceNames().value())
            if (name.startsWith(PREFIX))
                follow(name);
    connect(&m_web, &WebSound::told, this, [this](const QString &id, const QString &state, const QString &title, const QString &from) {
        set(id, {state, title, from, id});
    });
}

void NowPlaying::setBrowsers(const QStringList &ids)
{
    if (ids == m_browsers)
        return;
    m_browsers = ids;
    m_web.watch(ids);
    emit changed();
}

void NowPlaying::set(const QString &id, const Source &s)
{
    const bool begins = s.state == "Playing" && m_sources.value(id).state != "Playing";
    if (s.state.isEmpty())
        m_sources.remove(id);
    else
        m_sources[id] = s;
    if (begins) {
        m_now = id;
        for (auto i = m_sources.cbegin(); i != m_sources.cend(); ++i)
            if (i.key() != id && i->state == "Playing")
                send(i.key(), "Pause");
    } else if (!m_sources.contains(m_now)) {
        m_now = m_sources.isEmpty() ? QString() : m_sources.firstKey();
    }
    emit changed();
}

void NowPlaying::follow(const QString &service)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!m_service.isEmpty())
        bus.disconnect(m_service, OBJECT, PROPERTIES, "PropertiesChanged", this, SLOT(propertiesChanged(QString, QVariantMap, QStringList)));
    m_service = service;
    m_bus = {};
    set({}, {});
    if (service.isEmpty())
        return;
    bus.connect(service, OBJECT, PROPERTIES, "PropertiesChanged", this, SLOT(propertiesChanged(QString, QVariantMap, QStringList)));
    for (const QString &interface : {PLAYER, PREFIX.chopped(1)}) {
        QDBusMessage m = QDBusMessage::createMethodCall(service, OBJECT, PROPERTIES, "GetAll");
        m << interface;
        auto *w = new QDBusPendingCallWatcher(bus.asyncCall(m, 3000), this);
        connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, service] {
            const QDBusPendingReply<QVariantMap> reply = *w;
            w->deleteLater();
            if (reply.isValid() && service == m_service)
                take(reply.value());
        });
    }
}

void NowPlaying::propertiesChanged(const QString &interface, const QVariantMap &values, const QStringList &)
{
    if (interface == PLAYER)
        take(values);
}

void NowPlaying::take(const QVariantMap &values)
{
    if (values.contains("PlaybackStatus"))
        m_bus.state = values["PlaybackStatus"].toString();
    if (values.contains("DesktopEntry"))
        m_bus.app = values["DesktopEntry"].toString().left(200);
    if (values.contains("Metadata")) {
        const QVariantMap m = qdbus_cast<QVariantMap>(values["Metadata"]);
        m_bus.title = m["xesam:title"].toString().left(200);
        m_bus.artist = qdbus_cast<QStringList>(m["xesam:artist"]).join(", ").left(200);
    }
    Source s = m_bus;
    if (s.state != "Playing" && s.state != "Paused")
        s.state.clear();
    set({}, s);
}

void NowPlaying::send(const QString &command) { send(m_now, command); }

void NowPlaying::send(const QString &id, const QString &command)
{
    if (!id.isEmpty())
        m_web.send(id, command);
    else if (!m_service.isEmpty())
        QDBusConnection::sessionBus().asyncCall(QDBusMessage::createMethodCall(m_service, OBJECT, PLAYER, command));
}
