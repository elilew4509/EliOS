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
    Q_PROPERTY(bool pinNeeded READ pinNeeded NOTIFY pinNeededChanged) // to open it; else "open" is enough
    Q_PROPERTY(bool keyboard READ keyboard NOTIFY keyboardChanged) // a real one, to write with
    Q_PROPERTY(int active READ active NOTIFY windowsChanged)
    Q_PROPERTY(int beside READ beside NOTIFY windowsChanged) // shares the screen with it, or 0
public:
    explicit Compositor(QObject *parent = nullptr);
    QVariantList windows() const { return m_windows; }
    int active() const { return m_active; }
    int beside() const { return m_beside; }
    bool locked() const { return m_locked; }
    bool pinNeeded() const { return m_pinNeeded; }
    bool keyboard() const { return m_keyboard; }
    Q_INVOKABLE void send(const QString &command);

signals:
    void windowsChanged();
    void action(const QString &name); // a finished gesture
    void key(const QString &name);    // power, volume-up, volume-down, mute
    void lockedChanged();
    void pinNeededChanged();
    void unlockFailed(const QString &answer); // wrong, wait SECONDS, or anything else
    void typing(bool on);
    void keyboardChanged();
    void text(const QString &text); // typed on the home screen
    // What stands before the cursor, if "words on" was sent: open, before, inside, cut, hint (docs/compositor-protocol.md).
    void words(const QVariantMap &field);
    void stats(int frames, double ms, double longest); // answer to "stats": drawn since the last one
    void idle();
    void wake();

private:
    void read();
    QLocalSocket m_socket;
    QVariantList m_windows;
    int m_active = 0, m_beside = 0;
    bool m_locked = false, m_pinNeeded = true, m_keyboard = false;
};
