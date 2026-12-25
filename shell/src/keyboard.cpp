// SPDX-License-Identifier: GPL-2.0-or-later
#include "keyboard.h"
#include "virtual-keyboard-unstable-v1-client-protocol.h"
#include <QGuiApplication>
#include <QHash>
#include <cstring>
#include <sys/mman.h>
#include <unistd.h>
#include <wayland-client.h>

namespace {
// Everything that can be typed. What a US keyboard has without Shift is in its usual place, for programs that
// look at places; all else gets a free number. One symbol per key, so no Shift is needed to type a capital.
const QHash<QString, quint32> &table()
{
    static const QHash<QString, quint32> codes = [] {
        QHash<QString, quint32> t{{"Escape", 1}, {"BackSpace", 14}, {"Tab", 15}, {"Return", 28}, {"Control_L", 29}, {"Shift_L", 42},
            {"Alt_L", 56}, {" ", 57}, {"Home", 102}, {"Up", 103}, {"Prior", 104}, {"Left", 105}, {"Right", 106}, {"End", 107},
            {"Down", 108}, {"Next", 109}, {"Delete", 111}, {"XF86Copy", 133}, {"XF86Paste", 135}};
        const auto row = [&](quint32 first, const QString &characters) {
            for (const QChar c : characters)
                t.insert(c, first++);
        };
        row(2, "1234567890-=");
        row(16, "qwertyuiop[]");
        row(30, "asdfghjkl;'`");
        row(43, "\\zxcvbnm,./");
        const QString more = "QWERTYUIOPASDFGHJKLZXCVBNM!@#$%^&*()_+{}|:\"<>?~"
                             "àáâäãåæçèéêëęìíîïłñńòóôöõøœśšùúûüýÿžźżß"
                             "ÀÁÂÄÃÅÆÇÈÉÊËĘÌÍÎÏŁÑŃÒÓÔÖÕØŒŚŠÙÚÛÜÝŸŽŹŻ"
                             "€£¥§…–—„“”‘’«»°¿¡·•×÷";
        quint32 next = 59;
        const QList<quint32> used = t.values();
        const QSet<quint32> taken(used.begin(), used.end());
        for (const QChar c : more) {
            // 113 to 116 are the volume and power buttons.
            while (taken.contains(next) || (next >= 113 && next <= 116))
                next++;
            t.insert(c, next++);
        }
        return t;
    }();
    return codes;
}

void found(void *data, wl_registry *registry, uint32_t name, const char *interface, uint32_t)
{
    if (!strcmp(interface, zwp_virtual_keyboard_manager_v1_interface.name))
        *static_cast<void **>(data) = wl_registry_bind(registry, name, &zwp_virtual_keyboard_manager_v1_interface, 1);
}
void gone(void *, wl_registry *, uint32_t) {}
const wl_registry_listener registryListener = {found, gone};
}

quint32 Keyboard::codeFor(const QString &key) { return table().value(key); }

QByteArray Keyboard::keymap()
{
    QByteArray codes, symbols;
    for (auto it = table().begin(); it != table().end(); ++it) {
        const QByteArray name = "<K" + QByteArray::number(it.value()) + ">";
        codes += name + "=" + QByteArray::number(it.value() + 8) + ";\n";
        const QString &key = it.key();
        symbols += "key " + name + " {[" + (key.size() == 1 ? "U" + QByteArray::number(key[0].unicode(), 16).rightJustified(4, '0') : key.toLatin1()) + "]};\n";
    }
    return "xkb_keymap {\nxkb_keycodes \"elios\" {\nminimum=8;\nmaximum=255;\n" + codes + "};\n"
           "xkb_types \"elios\" { include \"complete\" };\nxkb_compatibility \"elios\" { include \"complete\" };\n"
           "xkb_symbols \"elios\" {\n" + symbols + "modifier_map Shift { <K42> };\nmodifier_map Control { <K29> };\nmodifier_map Mod1 { <K56> };\n};\n};\n";
}

Keyboard::Keyboard(QObject *parent) : QObject(parent)
{
    // Moving from one text field to the next is an "off" and an "on"; wait for the outcome, or
    // the whole screen would be laid out twice.
    m_timer.setSingleShot(true);
    m_timer.setInterval(80);
    connect(&m_timer, &QTimer::timeout, this, [this] {
        if (m_shown == m_wanted)
            return;
        m_shown = m_wanted;
        if (!m_shown)
            release();
        emit shownChanged();
    });
    m_clock.start();
}

Keyboard::~Keyboard() { release(); }

void Keyboard::setShown(bool shown)
{
    m_wanted = shown;
    m_timer.start();
}

bool Keyboard::ready()
{
    if (m_keyboard || m_failed)
        return m_keyboard;
    m_failed = true; // until the end of this function
    auto *app = qGuiApp ? qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>() : nullptr;
    if (!app || !app->display() || !app->seat())
        return false;
    // A queue of our own: Qt reads the default one.
    wl_event_queue *queue = wl_display_create_queue(app->display());
    auto *display = static_cast<wl_display *>(wl_proxy_create_wrapper(app->display()));
    wl_proxy_set_queue(reinterpret_cast<wl_proxy *>(display), queue);
    wl_registry *registry = wl_display_get_registry(display);
    void *manager = nullptr;
    wl_registry_add_listener(registry, &registryListener, &manager);
    wl_display_roundtrip_queue(app->display(), queue);
    wl_registry_destroy(registry);
    wl_proxy_wrapper_destroy(display);
    const QByteArray map = keymap();
    const int fd = memfd_create("keymap", MFD_CLOEXEC);
    if (manager && fd >= 0 && write(fd, map.constData(), map.size() + 1) == map.size() + 1) {
        m_keyboard = zwp_virtual_keyboard_manager_v1_create_virtual_keyboard(static_cast<zwp_virtual_keyboard_manager_v1 *>(manager), app->seat());
        zwp_virtual_keyboard_v1_keymap(m_keyboard, WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1, fd, map.size() + 1);
        m_failed = false;
    } else {
        qWarning("the on-screen keyboard can't type: no virtual keyboard");
    }
    if (fd >= 0)
        close(fd);
    return m_keyboard;
}

void Keyboard::send(quint32 code, bool down)
{
    zwp_virtual_keyboard_v1_key(m_keyboard, quint32(m_clock.elapsed()), code, down ? WL_KEYBOARD_KEY_STATE_PRESSED : WL_KEYBOARD_KEY_STATE_RELEASED);
}

void Keyboard::setModifiers(int modifiers)
{
    if (modifiers != m_modifiers)
        zwp_virtual_keyboard_v1_modifiers(m_keyboard, modifiers, 0, 0, 0);
    m_modifiers = modifiers;
}

void Keyboard::press(const QString &name, int modifiers)
{
    const quint32 code = codeFor(name);
    if (!code || !ready())
        return;
    release();
    setModifiers(modifiers);
    send(code, true);
    m_held = code;
    wl_display_flush(qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>()->display());
}

void Keyboard::release()
{
    if (!m_held)
        return;
    send(m_held, false);
    m_held = 0;
    setModifiers(0);
    wl_display_flush(qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>()->display());
}

void Keyboard::type(const QString &character, int modifiers)
{
    press(character, modifiers);
    release();
}
