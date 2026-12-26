/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "shortcut.h"
#include <linux/input-event-codes.h>
#include <stddef.h>

static const struct {
	xkb_keysym_t sym;
	enum shortcut_kind kind;
	const char *name;
} buttons[] = {
	{XKB_KEY_XF86PowerOff, SHORTCUT_EVENT, "power"},
	{XKB_KEY_XF86ScreenSaver, SHORTCUT_EVENT, "power"}, /* the lock key of keyboards for tablets */
	{XKB_KEY_XF86Sleep, SHORTCUT_EVENT, "power"},
	{XKB_KEY_XF86AudioRaiseVolume, SHORTCUT_EVENT, "volume-up"},
	{XKB_KEY_XF86AudioLowerVolume, SHORTCUT_EVENT, "volume-down"},
	{XKB_KEY_XF86AudioMute, SHORTCUT_EVENT, "mute"},
	{XKB_KEY_XF86AudioPlay, SHORTCUT_EVENT, "play-pause"},
	{XKB_KEY_XF86AudioPause, SHORTCUT_EVENT, "play-pause"},
	{XKB_KEY_XF86AudioNext, SHORTCUT_EVENT, "next"},
	{XKB_KEY_XF86AudioPrev, SHORTCUT_EVENT, "previous"},
	{XKB_KEY_XF86MonBrightnessUp, SHORTCUT_EVENT, "brightness-up"},
	{XKB_KEY_XF86MonBrightnessDown, SHORTCUT_EVENT, "brightness-down"},
	{XKB_KEY_Print, SHORTCUT_EVENT, "screenshot"},
	{XKB_KEY_XF86Search, SHORTCUT_EVENT, "search"},
	{XKB_KEY_XF86HomePage, SHORTCUT_HOME, NULL},
	{XKB_KEY_XF86LaunchB, SHORTCUT_HOME, NULL},     /* F4 of Apple's keyboards: all apps */
	{XKB_KEY_XF86LaunchA, SHORTCUT_OVERVIEW, NULL}, /* F3: all windows */
	{XKB_KEY_XF86TaskPane, SHORTCUT_OVERVIEW, NULL},
};

static struct shortcut as_key(uint32_t key, uint32_t modifiers) {
	return (struct shortcut){.kind = SHORTCUT_KEY, .key = key, .modifiers = modifiers};
}

struct shortcut shortcut_find(xkb_keysym_t sym, uint32_t modifiers, bool terminal) {
	uint32_t mods = modifiers & (MOD_SHIFT | MOD_CTRL | MOD_ALT | MOD_LOGO);
	for (size_t i = 0; i < sizeof(buttons) / sizeof(*buttons); i++) {
		if (buttons[i].sym == sym) {
			return (struct shortcut){.kind = buttons[i].kind, .name = buttons[i].name};
		}
	}
	if (sym >= XKB_KEY_XF86Switch_VT_1 && sym <= XKB_KEY_XF86Switch_VT_12) {
		return (struct shortcut){.kind = SHORTCUT_CONSOLE, .number = sym - XKB_KEY_XF86Switch_VT_1 + 1};
	}
	bool tab = sym == XKB_KEY_Tab || sym == XKB_KEY_ISO_Left_Tab;
	if (tab && ((mods & ~MOD_SHIFT) == MOD_LOGO || (mods & ~MOD_SHIFT) == MOD_ALT)) {
		return (struct shortcut){.kind = mods & MOD_SHIFT ? SHORTCUT_PREVIOUS_APP : SHORTCUT_NEXT_APP};
	}
	if (sym == XKB_KEY_F4 && mods == MOD_ALT) {
		return (struct shortcut){.kind = SHORTCUT_CLOSE};
	}
	if (!(mods & MOD_LOGO)) {
		return (struct shortcut){.kind = SHORTCUT_NONE};
	}
	/* The command key: as on the iPad for the system, and Ctrl for the apps, which know nothing of it. */
	sym = xkb_keysym_to_lower(sym);
	uint32_t others = mods & ~MOD_LOGO;
	switch (sym) {
	case XKB_KEY_Left: return as_key(KEY_HOME, others);
	case XKB_KEY_Right: return as_key(KEY_END, others);
	case XKB_KEY_Up: return as_key(KEY_HOME, others | MOD_CTRL);
	case XKB_KEY_Down: return as_key(KEY_END, others | MOD_CTRL);
	}
	if (sym == XKB_KEY_q && others == MOD_CTRL) {
		return (struct shortcut){.kind = SHORTCUT_EVENT, .name = "power"};
	}
	if (others == MOD_SHIFT && (sym == XKB_KEY_3 || sym == XKB_KEY_numbersign || sym == XKB_KEY_section)) {
		return (struct shortcut){.kind = SHORTCUT_EVENT, .name = "screenshot"}; /* as on a Mac and an iPad; what Shift makes of the 3 depends on the layout */
	}
	if (others == 0) {
		switch (sym) {
		case XKB_KEY_h: return (struct shortcut){.kind = SHORTCUT_HOME};
		case XKB_KEY_bracketleft: return (struct shortcut){.kind = SHORTCUT_BACK};
		case XKB_KEY_q:
		case XKB_KEY_w: return (struct shortcut){.kind = SHORTCUT_CLOSE};
		case XKB_KEY_space: return (struct shortcut){.kind = SHORTCUT_EVENT, .name = "search"};
		case XKB_KEY_comma: return (struct shortcut){.kind = SHORTCUT_EVENT, .name = "settings"};
		}
	}
	bool letter = (sym >= XKB_KEY_a && sym <= XKB_KEY_z) || (sym >= XKB_KEY_0 && sym <= XKB_KEY_9) ||
		sym == XKB_KEY_plus || sym == XKB_KEY_minus || sym == XKB_KEY_equal || sym == XKB_KEY_Return;
	if (letter && !(others & MOD_CTRL)) {
		/* foot copies and pastes with Ctrl+Shift, as terminals do. */
		bool clip = terminal && (sym == XKB_KEY_c || sym == XKB_KEY_v);
		return as_key(0, others | MOD_CTRL | (clip ? MOD_SHIFT : 0));
	}
	return (struct shortcut){.kind = SHORTCUT_IGNORE};
}
