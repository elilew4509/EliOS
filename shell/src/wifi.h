// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QDBusContext>
#include <QDBusObjectPath>
#include <QObject>
#include <QVariantList>

// Wi-Fi through iwd (net.connman.iwd on the system bus).
class Wifi : public QObject, protected QDBusContext {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "net.connman.iwd.Agent")
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(bool powered READ powered WRITE setPowered NOTIFY changed)
    Q_PROPERTY(bool scanning READ scanning NOTIFY changed)
    Q_PROPERTY(QString state READ state NOTIFY changed) // iwd's: connected, connecting, disconnected...
    Q_PROPERTY(QString network READ network NOTIFY changed)
    Q_PROPERTY(int bars READ bars NOTIFY changed) // 0 to 3
    Q_PROPERTY(QVariantList networks READ networks NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
public:
    explicit Wifi(QObject *parent = nullptr);
    bool available() const { return !m_device.isEmpty(); }
    bool powered() const { return m_powered; }
    void setPowered(bool on);
    bool scanning() const { return m_scanning; }
    QString state() const { return m_state; }
    QString network() const { return m_network; }
    int bars() const { return m_bars; }
    QVariantList networks() const { return m_networks; }
    QString error() const { return m_error; }

    Q_INVOKABLE void scan();
    // The passphrase is needed only for a protected network that isn't known yet.
    Q_INVOKABLE void connectTo(const QString &path, const QString &passphrase = {});
    Q_INVOKABLE void disconnect();
    Q_INVOKABLE void forget(const QString &path);
    static int barsFor(int dbm);

public slots: // net.connman.iwd.Agent, called by iwd
    Q_SCRIPTABLE void Release() {}
    Q_SCRIPTABLE QString RequestPassphrase(const QDBusObjectPath &network);
    Q_SCRIPTABLE void Cancel(const QString &) {}

signals:
    void changed();

private slots:
    void refresh();
    void propertiesChanged(const QString &interface, const QVariantMap &values, const QStringList &);

private:
    void start();
    void readNetworks();
    void setError(const QString &text);
    QString m_device, m_state, m_network, m_error, m_pendingPath, m_pendingPassphrase;
    bool m_powered = false, m_scanning = false, m_refreshing = false, m_again = false;
    int m_bars = 0;
    QVariantList m_networks;
};
