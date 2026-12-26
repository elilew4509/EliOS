// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QElapsedTimer>
#include <QObject>
#include <QProcess>
#include <QTimer>

// Bluetooth headphones, in the shell only. Runs the sound server while it is wanted, sets its volume from the
// settings, and turns the apps' default output to it while headphones are connected.
// The speakers never go through it: their safe volume is in the hardware mixer (audio.h).
class Headphones : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool wanted READ wanted WRITE setWanted NOTIFY changed)
    Q_PROPERTY(bool connected READ connected WRITE setConnected NOTIFY changed)
    Q_PROPERTY(bool settled MEMBER m_settled) // nothing more is to come that changes their volume by itself
public:
    explicit Headphones(QObject *parent = nullptr);
    ~Headphones() override;
    bool wanted() const { return m_wanted; }
    void setWanted(bool on);
    bool connected() const { return m_connected; }
    void setConnected(bool on);
    // ALSA settings of this user, which every app reads when it starts to play. Not a system-wide file: root's
    // programs would read that too, and ALSA settings can load code.
    static QString routeFile();
    static bool routed(); // the file is there, and ours
    static double parseVolume(const QString &answer); // "Volume: 0.40 [MUTED]"; below 0 if it isn't one

signals:
    void changed();
    void noSound(); // connected, but not for music

private slots:
    void transportChanged(const QString &interface, const QVariantMap &values, const QStringList &);

private:
    void start();
    void setRoute(bool on);
    void applyVolume();
    void readVolume();
    void judge(double volume);
    bool isFresh() const; // just connected
    bool isLoud(double volume) const;
    double target() const;
    bool m_settled = true;
    bool m_wanted = false, m_connected = false, m_again = false;
    int m_tries = 0, m_delay = 1000;
    QProcess m_server, m_control;
    int m_steady = 0, m_corrections = 0;
    QTimer m_restart, m_retry, m_check, m_limit;
    QElapsedTimer m_since; // the connection, the server's start, or the switch to them
};
