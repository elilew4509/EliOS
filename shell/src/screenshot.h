// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QObject>

// Pictures of the screen, made by grim. Only EliOS's own programs may ask the compositor for them (compositor/guests.c).
class Screenshot : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    Q_INVOKABLE void take();
signals:
    void taken(const QString &path); // empty: it didn't work
private:
    bool m_busy = false;
};
