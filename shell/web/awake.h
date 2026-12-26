// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <QObject>

// Keeps the screen on while a video plays, by the Wayland protocol that the compositor honours for the app in front
// (project_log.md, D31). The engine itself would ask over D-Bus, which its sandbox has none of.
class Awake : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool on READ on WRITE setOn NOTIFY onChanged)
public:
    using QObject::QObject;
    ~Awake() override { setOn(false); }
    bool on() const { return m_on; }
    void setOn(bool on);
signals:
    void onChanged();
private:
    bool m_on = false;
    struct wl_surface *m_surface = nullptr;
    struct zwp_idle_inhibitor_v1 *m_hold = nullptr;
};
