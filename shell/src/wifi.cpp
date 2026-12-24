// SPDX-License-Identifier: GPL-2.0-or-later
#include "wifi.h"
#include "dbustypes.h"
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>

static const QString SERVICE = "net.connman.iwd", AGENT = "/org/elios/wifi";

static QDBusConnection bus() { return QDBusConnection::systemBus(); }

static QDBusPendingCall call(const QString &path, const QString &interface, const QString &method,
                             const QVariantList &args = {}, int timeout = -1)
{
    QDBusMessage m = QDBusMessage::createMethodCall(SERVICE, path, interface, method);
    m.setArguments(args);
    return bus().asyncCall(m, timeout);
}

Wifi::Wifi(QObject *parent) : QObject(parent)
{
    qDBusRegisterMetaType<Interfaces>();
    qDBusRegisterMetaType<ManagedObjects>();
    bus().registerObject(AGENT, this, QDBusConnection::ExportScriptableSlots);
    bus().connect(SERVICE, "/", "org.freedesktop.DBus.ObjectManager", "InterfacesAdded", this, SLOT(refresh()));
    bus().connect(SERVICE, "/", "org.freedesktop.DBus.ObjectManager", "InterfacesRemoved", this, SLOT(refresh()));
    bus().connect(SERVICE, {}, "org.freedesktop.DBus.Properties", "PropertiesChanged", this,
                  SLOT(propertiesChanged(QString, QVariantMap, QStringList)));
    // iwd may start after us, or restart.
    auto *watcher = new QDBusServiceWatcher(SERVICE, bus(), QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(watcher, &QDBusServiceWatcher::serviceOwnerChanged, this, &Wifi::start);
    start();
}

void Wifi::start()
{
    call("/net/connman/iwd", SERVICE + ".AgentManager", "RegisterAgent",
         {QVariant::fromValue(QDBusObjectPath(AGENT))});
    refresh();
}

void Wifi::propertiesChanged(const QString &interface, const QVariantMap &, const QStringList &)
{
    if (interface.startsWith(SERVICE))
        refresh();
}

int Wifi::barsFor(int dbm)
{
    return dbm >= -60 ? 3 : dbm >= -72 ? 2 : dbm >= -84 ? 1 : 0;
}

void Wifi::refresh()
{
    if (m_refreshing) { // signals come in bursts: one read at a time, and one more after the last
        m_again = true;
        return;
    }
    m_refreshing = true;
    auto *w = new QDBusPendingCallWatcher(call("/", "org.freedesktop.DBus.ObjectManager", "GetManagedObjects"), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        w->deleteLater();
        const QDBusPendingReply<ManagedObjects> reply = *w;
        const ManagedObjects objects = reply.isError() ? ManagedObjects() : reply.value();
        m_device.clear();
        m_state.clear();
        m_powered = m_scanning = false;
        for (auto it = objects.begin(); it != objects.end(); ++it) {
            if (!m_device.isEmpty() || !it->contains(SERVICE + ".Device"))
                continue;
            const QVariantMap device = it->value(SERVICE + ".Device"), station = it->value(SERVICE + ".Station");
            m_device = it.key().path();
            m_powered = device["Powered"].toBool();
            m_state = station["State"].toString();
            m_scanning = station["Scanning"].toBool();
        }
        if (m_device.isEmpty() || m_state.isEmpty()) {
            m_networks.clear();
            m_network.clear();
            m_bars = 0;
            m_refreshing = false;
            emit changed();
            if (std::exchange(m_again, false))
                refresh();
            return;
        }
        auto *n = new QDBusPendingCallWatcher(call(m_device, SERVICE + ".Station", "GetOrderedNetworks"), this);
        connect(n, &QDBusPendingCallWatcher::finished, this, [this, n, objects] {
            n->deleteLater();
            m_networks.clear();
            m_network.clear();
            m_bars = 0;
            const QDBusMessage reply = n->reply();
            if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty()) {
                const QDBusArgument list = reply.arguments().first().value<QDBusArgument>();
                list.beginArray();
                while (!list.atEnd()) {
                    QDBusObjectPath path;
                    qint16 signal; // hundredths of a dBm
                    list.beginStructure();
                    list >> path >> signal;
                    list.endStructure();
                    const QVariantMap p = objects.value(path).value(SERVICE + ".Network");
                    const bool connected = p["Connected"].toBool();
                    const QString known = p["KnownNetwork"].value<QDBusObjectPath>().path();
                    m_networks << QVariantMap{{"path", path.path()}, {"name", p["Name"]}, {"connected", connected},
                        {"secure", p["Type"].toString() != "open"}, {"enterprise", p["Type"].toString() == "8021x"},
                        {"known", !known.isEmpty()}, {"bars", barsFor(signal / 100)}};
                    if (connected) {
                        m_network = p["Name"].toString();
                        m_bars = barsFor(signal / 100);
                    }
                }
                list.endArray();
            }
            m_refreshing = false;
            emit changed();
            if (std::exchange(m_again, false))
                refresh();
        });
    });
}

void Wifi::setError(const QString &text)
{
    m_error = text;
    emit changed();
}

void Wifi::setPowered(bool on)
{
    if (available())
        call(m_device, "org.freedesktop.DBus.Properties", "Set",
             {SERVICE + ".Device", "Powered", QVariant::fromValue(QDBusVariant(on))});
}

void Wifi::scan()
{
    if (available() && !m_scanning)
        call(m_device, SERVICE + ".Station", "Scan");
}

void Wifi::connectTo(const QString &path, const QString &passphrase)
{
    m_pendingPath = path;
    m_pendingPassphrase = passphrase;
    setError({});
    auto *w = new QDBusPendingCallWatcher(call(path, SERVICE + ".Network", "Connect", {}, 60000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, path] {
        w->deleteLater();
        if (path == m_pendingPath) {
            m_pendingPath.clear();
            m_pendingPassphrase.clear();
        }
        if (w->isError()) {
            const QString e = w->error().name();
            if (e.endsWith("Aborted"))
                return;
            setError(e.endsWith("NoAgent") ? tr("This network needs a password.")
                   : e.endsWith("InvalidFormat") ? tr("A Wi-Fi password has 8 to 63 characters.")
                   : tr("Could not connect. Check the password and try again."));
        }
    });
}

QString Wifi::RequestPassphrase(const QDBusObjectPath &network)
{
    // Only iwd itself may ask, and only about the network the user just chose.
    const QString owner = bus().interface()->serviceOwner(SERVICE);
    if (message().service() == owner && network.path() == m_pendingPath && !m_pendingPassphrase.isEmpty())
        return m_pendingPassphrase;
    sendErrorReply(SERVICE + ".Agent.Error.Canceled", "No passphrase");
    return {};
}

void Wifi::disconnect()
{
    if (available())
        call(m_device, SERVICE + ".Station", "Disconnect");
}

void Wifi::forget(const QString &path)
{
    auto *w = new QDBusPendingCallWatcher(
        call(path, "org.freedesktop.DBus.Properties", "Get", {SERVICE + ".Network", "KnownNetwork"}), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [w] {
        w->deleteLater();
        const QDBusPendingReply<QDBusVariant> reply = *w;
        if (!reply.isError())
            call(reply.value().variant().value<QDBusObjectPath>().path(), SERVICE + ".KnownNetwork", "Forget");
    });
}
