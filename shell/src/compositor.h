// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QLocalSocket>
#include <QObject>
#include <QVariantList>

// The shell's end of the compositor's control socket (docs/compositor-protocol.md).
class Compositor : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList windows READ windows NOTIFY windowsChanged)
    Q_PROPERTY(bool locked READ locked NOTIFY lockedChanged)
    Q_PROPERTY(int active READ active NOTIFY windowsChanged)
public:
    explicit Compositor(QObject *parent = nullptr);
    QVariantList windows() const { return m_windows; }
    int active() const { return m_active; }
    bool locked() const { return m_locked; }
    Q_INVOKABLE void send(const QString &command);

signals:
    void windowsChanged();
    void action(const QString &name); // a finished gesture
    void key(const QString &name);    // power, volume-up, volume-down, mute
    void lockedChanged();
    void unlockFailed(const QString &answer); // wrong, wait SECONDS, or anything else
    void typing(bool on);
    void idle();
    void wake();

private:
    void read();
    QLocalSocket m_socket;
    QVariantList m_windows;
    int m_active = 0;
    bool m_locked = false;
};
