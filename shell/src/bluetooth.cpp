// SPDX-License-Identifier: GPL-2.0-or-later
#include "bluetooth.h"
#include "dbustypes.h"
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QTimer>

static const QString SERVICE = "org.bluez", AGENT = "/org/elios/bluetooth";
static const QString A2DP_SOURCE = "0000110a-0000-1000-8000-00805f9b34fb", A2DP_SINK = "0000110b-0000-1000-8000-00805f9b34fb", REMOTE_CONTROL = "0000110e-0000-1000-8000-00805f9b34fb", REMOTE_CONTROLLED = "0000110c-0000-1000-8000-00805f9b34fb";
static const QString PROPERTIES = "org.freedesktop.DBus.Properties";

static QDBusConnection bus() { return QDBusConnection::systemBus(); }

static QDBusPendingCall call(const QString &path, const QString &interface, const QString &method,
                             const QVariantList &args = {}, int timeout = -1)
{
    QDBusMessage m = QDBusMessage::createMethodCall(SERVICE, path, interface, method);
    m.setArguments(args);
    return bus().asyncCall(m, timeout);
}

Bluetooth::Bluetooth(QObject *parent) : QObject(parent)
{
    qDBusRegisterMetaType<Interfaces>();
    qDBusRegisterMetaType<ManagedObjects>();
    bus().registerObject(AGENT, this, QDBusConnection::ExportScriptableSlots);
    bus().connect(SERVICE, "/", "org.freedesktop.DBus.ObjectManager", "InterfacesAdded", this, SLOT(refresh()));
    bus().connect(SERVICE, "/", "org.freedesktop.DBus.ObjectManager", "InterfacesRemoved", this, SLOT(refresh()));
    bus().connect(SERVICE, {}, PROPERTIES, "PropertiesChanged", this,
                  SLOT(propertiesChanged(QString, QVariantMap, QStringList)));
    auto *watcher = new QDBusServiceWatcher(SERVICE, bus(), QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(watcher, &QDBusServiceWatcher::serviceOwnerChanged, this, &Bluetooth::start);
    m_patience.setSingleShot(true);
    m_patience.setInterval(10000);
    connect(&m_patience, &QTimer::timeout, this, [this] { connectNow(std::exchange(m_waiting, {})); });
    m_volume.setSingleShot(true);
    m_volume.setInterval(4000);
    connect(&m_volume, &QTimer::timeout, this, [this] {
        for (auto it = m_deaf.cbegin(); it != m_deaf.cend(); ++it)
            if (int &tries = m_volumeTries[it.key()]; tries < 3) {
                if (++tries < 3)
                    call(it.key(), "org.bluez.Device1", "ConnectProfile", {it.value()});
                m_volume.start();
            }
        emit changed();
    });
    start();
}

void Bluetooth::start()
{
    const QVariant agent = QVariant::fromValue(QDBusObjectPath(AGENT));
    call("/org/bluez", "org.bluez.AgentManager1", "RegisterAgent", {agent, "DisplayYesNo"});
    call("/org/bluez", "org.bluez.AgentManager1", "RequestDefaultAgent", {agent});
    refresh();
}

void Bluetooth::propertiesChanged(const QString &interface, const QVariantMap &, const QStringList &)
{
    if (interface == "org.bluez.Adapter1" || interface == "org.bluez.Device1" || interface == "org.bluez.Battery1" || interface == "org.bluez.MediaControl1")
        refresh();
}

bool Bluetooth::volumeSettled() const
{
    for (auto it = m_deaf.cbegin(); it != m_deaf.cend(); ++it)
        if (m_volumeTries.value(it.key()) < 3)
            return false;
    return true;
}

void Bluetooth::refresh()
{
    if (m_refreshing) {
        m_again = true;
        return;
    }
    m_refreshing = true;
    auto *w = new QDBusPendingCallWatcher(call("/", "org.freedesktop.DBus.ObjectManager", "GetManagedObjects"), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        w->deleteLater();
        const QDBusPendingReply<ManagedObjects> reply = *w;
        const ManagedObjects objects = reply.isError() ? ManagedObjects() : reply.value();
        m_adapter.clear();
        m_powered = m_discovering = false;
        m_connected = 0;
        const bool wasReady = m_audioReady;
        if (m_audioConnected) // until this moment, however long ago the last look was
            m_lastSeen.start();
        m_audioPaired = m_audioConnected = m_audioReady = false;
        QVariantList paired, others;
        m_deaf.clear();
        for (auto it = objects.begin(); it != objects.end(); ++it) {
            if (m_adapter.isEmpty() && it->contains("org.bluez.Adapter1")) {
                const QVariantMap a = it->value("org.bluez.Adapter1");
                m_adapter = it.key().path();
                m_powered = a["Powered"].toBool();
                m_discovering = a["Discovering"].toBool();
                m_audioReady = a["UUIDs"].toStringList().contains(A2DP_SOURCE);
            }
        }
        for (auto it = objects.begin(); it != objects.end(); ++it) {
            if (m_adapter.isEmpty() || !it.key().path().startsWith(m_adapter + '/'))
                continue;
            const QVariantMap d = it->value("org.bluez.Device1");
            // Nameless devices are passing beacons; nobody could recognise one in a list.
            if (d.isEmpty() || d["Name"].toString().isEmpty())
                continue;
            const bool isPaired = d["Paired"].toBool(), connected = d["Connected"].toBool();
            m_connected += connected;
            const bool audio = d["UUIDs"].toStringList().contains(A2DP_SINK);
            m_audioPaired |= audio && isPaired;
            m_audioConnected |= audio && isPaired && connected;
            if (audio && isPaired && connected)
                m_lastAudio = it.key().path();
            // The volume has a channel of its own. BlueZ and the headphones both open it, and when they do so at the same moment, neither
            // may succeed. Then the headphones play, but don't hear of the slider, or the sound is made quiet twice.
            const QVariant remote = it->value("org.bluez.MediaControl1").value("Connected");
            if (!connected || remote.toBool())
                m_volumeTries.remove(it.key().path());
            else if (m_keepsAudio && audio && isPaired && m_audioReady && remote.isValid())
                for (const QString &way : {REMOTE_CONTROL, REMOTE_CONTROLLED})
                    if (d["UUIDs"].toStringList().contains(way)) {
                        m_deaf[it.key().path()] = way;
                        break;
                    }
            const QVariant battery = it->value("org.bluez.Battery1").value("Percentage");
            (isPaired ? paired : others) << QVariantMap{{"path", it.key().path()}, {"name", d["Alias"]},
                {"paired", isPaired}, {"connected", connected}, {"kind", d["Icon"]}, {"audio", audio},
                {"battery", battery.isValid() ? battery.toInt() : -1}};
        }
        m_devices = paired + others;
        if (m_deaf.isEmpty())
            m_volume.stop();
        else if (!m_volume.isActive())
            m_volume.start();
        m_refreshing = false;
        // Asked for before the adapter was known, or before it was switched on.
        const bool couldSearch = std::exchange(m_couldSearch, m_powered);
        if (m_searching && !m_discovering && m_powered && !couldSearch)
            discover(true);
        emit changed();
        // BlueZ reports the server's end and the lost connection in either order.
        if (m_keepsAudio && wasReady && !m_audioReady && m_powered && !m_lastAudio.isEmpty() && m_lastSeen.isValid() && m_lastSeen.elapsed() < 5000) {
            m_waiting = m_lastAudio;
            m_patience.start();
        }
        if (m_audioReady && !m_waiting.isEmpty())
            connectNow(std::exchange(m_waiting, {}));
        if (std::exchange(m_again, false))
            refresh();
    });
}

void Bluetooth::setPowered(bool on)
{
    if (available())
        call(m_adapter, PROPERTIES, "Set", {"org.bluez.Adapter1", "Powered", QVariant::fromValue(QDBusVariant(on))});
}

void Bluetooth::discover(bool on)
{
    m_searching = on;
    if (available() && m_powered && m_discovering != on)
        call(m_adapter, "org.bluez.Adapter1", on ? "StartDiscovery" : "StopDiscovery");
}

void Bluetooth::finishConnect(const QString &path)
{
    // Headphones connect for music only if there is a sound server, which the shell starts when they are paired.
    bool audio = false;
    for (const QVariant &d : std::as_const(m_devices))
        audio |= d.toMap()["path"] == path && d.toMap()["audio"].toBool();
    if (audio && !m_audioReady) {
        m_waiting = path;
        m_patience.start();
    } else {
        connectNow(path);
    }
}

void Bluetooth::connectAudio()
{
    for (const QVariant &d : std::as_const(m_devices))
        if (d.toMap()["connected"].toBool() && d.toMap()["audio"].toBool()) {
            const QString path = d.toMap()["path"].toString();
            call(path, "org.bluez.Device1", "ConnectProfile", {A2DP_SINK});
        }
}

void Bluetooth::connectNow(const QString &path)
{
    m_patience.stop();
    if (path.isEmpty())
        return;
    auto *w = new QDBusPendingCallWatcher(call(path, "org.bluez.Device1", "Connect", {}, 60000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        w->deleteLater();
        m_busy.clear();
        m_error = w->isError() ? tr("Could not connect. Is the device on and nearby?") : QString();
        emit changed();
    });
}

void Bluetooth::connectTo(const QString &path)
{
    m_error.clear();
    m_busy = path;
    emit changed();
    bool paired = false;
    for (const QVariant &d : std::as_const(m_devices))
        paired |= d.toMap()["path"] == path && d.toMap()["paired"].toBool();
    if (paired) {
        finishConnect(path);
        return;
    }
    auto *w = new QDBusPendingCallWatcher(call(path, "org.bluez.Device1", "Pair", {}, 90000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, path] {
        w->deleteLater();
        setPrompt({});
        if (w->isError()) {
            m_busy.clear();
            m_error = tr("Pairing did not work. Put the device in pairing mode and try again.");
            emit changed();
            return;
        }
        // Trusted: it may reconnect by itself, as a keyboard does when a key is pressed.
        call(path, PROPERTIES, "Set", {"org.bluez.Device1", "Trusted", QVariant::fromValue(QDBusVariant(true))});
        finishConnect(path);
    });
}

void Bluetooth::disconnect(const QString &path)
{
    m_lastAudio.clear();
    m_waiting.clear();
    call(path, "org.bluez.Device1", "Disconnect");
}

void Bluetooth::remove(const QString &path)
{
    if (available())
        call(m_adapter, "org.bluez.Adapter1", "RemoveDevice", {QVariant::fromValue(QDBusObjectPath(path))});
}

QString Bluetooth::nameOf(const QString &path) const
{
    for (const QVariant &d : m_devices)
        if (d.toMap()["path"] == path)
            return d.toMap()["name"].toString();
    return tr("A device");
}

void Bluetooth::setPrompt(const QString &text)
{
    m_prompt = text;
    m_typed = -1;
    if (text.isEmpty())
        m_question = {};
    emit changed();
}

void Bluetooth::answer(bool yes)
{
    if (promptNeedsAnswer())
        bus().send(yes ? m_question.createReply()
                       : m_question.createErrorReply("org.bluez.Error.Rejected", "Rejected by the user"));
    setPrompt({});
}

bool Bluetooth::fromBluez()
{
    if (message().service() == bus().interface()->serviceOwner(SERVICE))
        return true;
    sendErrorReply(QDBusError::AccessDenied, "Only bluetoothd may call this");
    return false;
}

void Bluetooth::DisplayPinCode(const QDBusObjectPath &device, const QString &code)
{
    if (fromBluez())
        setPrompt(tr("Type %1 on %2, then Enter.").arg(code, nameOf(device.path())));
}

void Bluetooth::DisplayPasskey(const QDBusObjectPath &device, uint passkey, ushort entered)
{
    if (!fromBluez())
        return;
    // Asked for again after each key of the other side.
    setPrompt(tr("Type %1 on %2, then Enter.").arg(QStringLiteral("%1").arg(passkey, 6, 10, QChar('0')), nameOf(device.path())));
    m_typed = entered;
    emit changed();
}

void Bluetooth::RequestConfirmation(const QDBusObjectPath &device, uint passkey)
{
    if (!fromBluez())
        return;
    setDelayedReply(true);
    m_question = message();
    setPrompt(tr("Does %1 show %2?").arg(nameOf(device.path())).arg(passkey, 6, 10, QChar('0')));
}

void Bluetooth::RequestAuthorization(const QDBusObjectPath &device)
{
    if (!fromBluez())
        return;
    setDelayedReply(true);
    m_question = message();
    setPrompt(tr("Let %1 pair with this iPad?").arg(nameOf(device.path())));
}

void Bluetooth::AuthorizeService(const QDBusObjectPath &device, const QString &)
{
    if (!fromBluez())
        return;
    // Paired devices are trusted when they pair; anything else has no business here.
    for (const QVariant &d : std::as_const(m_devices))
        if (d.toMap()["path"] == device.path() && d.toMap()["paired"].toBool())
            return;
    sendErrorReply("org.bluez.Error.Rejected", "Not paired");
}

void Bluetooth::Cancel()
{
    if (fromBluez())
        setPrompt({});
}
