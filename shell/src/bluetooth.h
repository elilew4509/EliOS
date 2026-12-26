// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QDBusContext>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QTimer>
#include <QVariantList>

// Bluetooth through BlueZ (org.bluez on the system bus).
class Bluetooth : public QObject, protected QDBusContext {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.bluez.Agent1")
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(bool powered READ powered WRITE setPowered NOTIFY changed)
    Q_PROPERTY(bool discovering READ discovering NOTIFY changed)
    Q_PROPERTY(int connectedCount READ connectedCount NOTIFY changed)
    Q_PROPERTY(bool audioPaired READ audioPaired NOTIFY changed)       // headphones or a loudspeaker
    Q_PROPERTY(bool audioConnected READ audioConnected NOTIFY changed)
    // Connect headphones again that were lost because the sound server ended. For one process only, the shell.
    Q_PROPERTY(bool volumeSettled READ volumeSettled NOTIFY changed) // the headphones hear of the volume, or never will
    Q_PROPERTY(bool keepsAudio MEMBER m_keepsAudio)
    Q_PROPERTY(QVariantList devices READ devices NOTIFY changed)
    Q_PROPERTY(QString prompt READ prompt NOTIFY changed)       // pairing text to show, if any
    Q_PROPERTY(int promptTyped READ promptTyped NOTIFY changed) // digits of the code that arrived; -1: not known
    Q_PROPERTY(QString busy READ busy NOTIFY changed)           // the device that is being paired or connected
    Q_PROPERTY(bool promptNeedsAnswer READ promptNeedsAnswer NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
public:
    explicit Bluetooth(QObject *parent = nullptr);
    bool available() const { return !m_adapter.isEmpty(); }
    bool powered() const { return m_powered; }
    void setPowered(bool on);
    bool discovering() const { return m_discovering; }
    int connectedCount() const { return m_connected; }
    bool audioPaired() const { return m_audioPaired; }
    bool audioConnected() const { return m_audioConnected; }
    bool volumeSettled() const;
    QVariantList devices() const { return m_devices; }
    QString prompt() const { return m_prompt; }
    bool promptNeedsAnswer() const { return m_question.type() == QDBusMessage::MethodCallMessage; }
    int promptTyped() const { return m_typed; }
    QString busy() const { return m_busy; }
    QString error() const { return m_error; }

    Q_INVOKABLE void discover(bool on);
    Q_INVOKABLE void connectTo(const QString &path); // pairs first if needed
    Q_INVOKABLE void connectAudio(); // for headphones that came before the sound server
    Q_INVOKABLE void disconnect(const QString &path);
    Q_INVOKABLE void remove(const QString &path);
    Q_INVOKABLE void answer(bool yes);

public slots: // org.bluez.Agent1, called by bluetoothd
    Q_SCRIPTABLE void Release() {}
    Q_SCRIPTABLE void DisplayPinCode(const QDBusObjectPath &device, const QString &code);
    Q_SCRIPTABLE void DisplayPasskey(const QDBusObjectPath &device, uint passkey, ushort entered);
    Q_SCRIPTABLE void RequestConfirmation(const QDBusObjectPath &device, uint passkey);
    Q_SCRIPTABLE void RequestAuthorization(const QDBusObjectPath &device);
    Q_SCRIPTABLE void AuthorizeService(const QDBusObjectPath &device, const QString &uuid);
    Q_SCRIPTABLE void Cancel();

signals:
    void changed();

private slots:
    void refresh();
    void propertiesChanged(const QString &interface, const QVariantMap &values, const QStringList &);

private:
    void start();
    bool fromBluez();
    void setPrompt(const QString &text);
    void finishConnect(const QString &path);
    void connectNow(const QString &path);
    QString nameOf(const QString &path) const;
    QString m_adapter, m_prompt, m_error, m_busy;
    int m_typed = -1;
    bool m_powered = false, m_discovering = false, m_refreshing = false, m_again = false;
    bool m_searching = false, m_couldSearch = false; // a search is wanted; it was possible at the last look
    bool m_audioPaired = false, m_audioConnected = false, m_audioReady = false; // ready: the sound server is there
    QString m_waiting; // to be connected when it is
    QString m_lastAudio; // headphones that are connected, or were at m_lastSeen
    QElapsedTimer m_lastSeen;
    bool m_keepsAudio = false;
    QTimer m_patience;
    QTimer m_volume; // before headphones without a channel for the volume are asked for it
    QHash<QString, QString> m_deaf; // those, and the service to ask for
    QHash<QString, int> m_volumeTries;
    int m_connected = 0;
    QVariantList m_devices;
    QDBusMessage m_question;
};
