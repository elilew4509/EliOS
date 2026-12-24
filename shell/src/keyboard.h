// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QElapsedTimer>
#include <QObject>
#include <QSet>
#include <QTimer>

struct zwp_virtual_keyboard_v1;

// What the on-screen keyboard (shell/TouchKeyboard.qml) types, sent to the app in front through the compositor's
// virtual keyboard protocol. Only EliOS's own programs may use that (compositor/guests.c).
class Keyboard : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool shown READ shown NOTIFY shownChanged)
public:
    enum Modifier { Shift = 1, Control = 4, Alt = 8 };
    Q_ENUM(Modifier)
    explicit Keyboard(QObject *parent = nullptr);
    ~Keyboard() override;
    bool shown() const { return m_shown; }
    Q_INVOKABLE void setShown(bool shown);
    Q_INVOKABLE void type(const QString &character, int modifiers = 0);
    // A key by its name in XKB ("BackSpace"), down until it is let go; the app repeats it.
    Q_INVOKABLE void press(const QString &name, int modifiers = 0);
    Q_INVOKABLE void release();

    static quint32 codeFor(const QString &characterOrName); // evdev's number; 0 if it can't be typed
    static QByteArray keymap();                             // for libxkbcommon

signals:
    void shownChanged();

private:
    bool ready();
    void send(quint32 code, bool down);
    void setModifiers(int modifiers);
    zwp_virtual_keyboard_v1 *m_keyboard = nullptr;
    quint32 m_held = 0;
    int m_modifiers = 0;
    bool m_shown = false, m_wanted = false, m_failed = false;
    QTimer m_timer;
    QElapsedTimer m_clock;
};
