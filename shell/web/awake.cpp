// SPDX-License-Identifier: GPL-2.0-or-later
#include "awake.h"
#include "idle-inhibit-unstable-v1-client-protocol.h"
#include <QGuiApplication>
#include <cstring>

static zwp_idle_inhibit_manager_v1 *manager = nullptr;

static void found(void *, wl_registry *registry, uint32_t name, const char *interface, uint32_t)
{
    if (!strcmp(interface, zwp_idle_inhibit_manager_v1_interface.name))
        manager = static_cast<zwp_idle_inhibit_manager_v1 *>(wl_registry_bind(registry, name, &zwp_idle_inhibit_manager_v1_interface, 1));
}
static void lost(void *, wl_registry *, uint32_t) { }

void Awake::setOn(bool on)
{
    if (on == m_on)
        return;
    m_on = on;
    emit onChanged();
    const auto *wayland = qGuiApp ? qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>() : nullptr;
    if (!wayland)
        return;
    if (on) {
        static bool asked = false;
        if (!asked) { // on a queue of its own, so that nothing of Qt's is handled in between
            asked = true;
            static const wl_registry_listener listener{found, lost};
            wl_event_queue *queue = wl_display_create_queue(wayland->display());
            auto *display = static_cast<wl_display *>(wl_proxy_create_wrapper(wayland->display()));
            wl_proxy_set_queue(reinterpret_cast<wl_proxy *>(display), queue);
            wl_registry *registry = wl_display_get_registry(display);
            wl_registry_add_listener(registry, &listener, nullptr);
            wl_display_roundtrip_queue(wayland->display(), queue);
            wl_registry_destroy(registry);
            wl_proxy_wrapper_destroy(display);
            if (manager)
                wl_proxy_set_queue(reinterpret_cast<wl_proxy *>(manager), nullptr);
            wl_event_queue_destroy(queue);
        }
        if (!manager)
            return;
        // The compositor asks whose request it is, not for which surface.
        m_surface = wl_compositor_create_surface(wayland->compositor());
        m_hold = zwp_idle_inhibit_manager_v1_create_inhibitor(manager, m_surface);
    } else {
        if (m_hold)
            zwp_idle_inhibitor_v1_destroy(m_hold);
        if (m_surface)
            wl_surface_destroy(m_surface);
        m_hold = nullptr;
        m_surface = nullptr;
    }
    wl_display_flush(wayland->display());
}
