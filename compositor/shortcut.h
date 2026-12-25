/* SPDX-License-Identifier: GPL-2.0-or-later
 * What the keys of a real keyboard mean to the system. Needs nothing but libxkbcommon, so that it can be tested alone. */
#ifndef ELIOS_SHORTCUT_H
#define ELIOS_SHORTCUT_H
#include <stdbool.h>
#include <stdint.h>
#include <xkbcommon/xkbcommon.h>

/* As in wlr_keyboard.h and in the usual XKB keymaps. */
enum { MOD_SHIFT = 1, MOD_CTRL = 4, MOD_ALT = 8, MOD_LOGO = 64 };

enum shortcut_kind {
	SHORTCUT_NONE,    /* the app's own business */
	SHORTCUT_IGNORE,  /* nobody's */
	SHORTCUT_HOME,
	SHORTCUT_BACK,
	SHORTCUT_OVERVIEW,
	SHORTCUT_NEXT_APP,
	SHORTCUT_PREVIOUS_APP,
	SHORTCUT_CLOSE,
	SHORTCUT_CONSOLE, /* number: which */
	SHORTCUT_EVENT,   /* name: a "key" event for the shell */
	SHORTCUT_KEY,     /* the app gets key (0: the same one) with these modifiers instead */
};

struct shortcut {
	enum shortcut_kind kind;
	const char *name;
	int number;
	uint32_t key, modifiers;
};

/* sym is what the key gives with the modifiers that are held. terminal: Ctrl+C means something else there. */
struct shortcut shortcut_find(xkb_keysym_t sym, uint32_t modifiers, bool terminal);
#endif
