/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "../compositor/shortcut.h"
#include <linux/input-event-codes.h>
#include <stdio.h>
#include <string.h>
static int failed, checks;
#define CHECK(c) do { checks++; if (!(c)) { failed++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static struct shortcut at(xkb_keysym_t sym, uint32_t mods) { return shortcut_find(sym, mods, false); }
static bool says(struct shortcut s, const char *name) { return s.kind == SHORTCUT_EVENT && strcmp(s.name, name) == 0; }
static bool gives(struct shortcut s, uint32_t key, uint32_t mods) { return s.kind == SHORTCUT_KEY && s.key == key && s.modifiers == mods; }

int main(void) {
	/* Ordinary typing is none of our business, with any modifier an app knows. */
	for (xkb_keysym_t sym = XKB_KEY_space; sym <= XKB_KEY_ydiaeresis; sym++) {
		for (uint32_t mods = 0; mods < 16; mods++) {
			CHECK(at(sym, mods).kind == SHORTCUT_NONE);
		}
	}
	CHECK(at(XKB_KEY_Tab, 0).kind == SHORTCUT_NONE && at(XKB_KEY_ISO_Left_Tab, MOD_SHIFT).kind == SHORTCUT_NONE);
	CHECK(at(XKB_KEY_Tab, MOD_CTRL).kind == SHORTCUT_NONE && at(XKB_KEY_Escape, 0).kind == SHORTCUT_NONE);
	CHECK(at(XKB_KEY_F4, 0).kind == SHORTCUT_NONE && at(XKB_KEY_Left, MOD_ALT).kind == SHORTCUT_NONE);
	/* The system's. */
	CHECK(at(XKB_KEY_h, MOD_LOGO).kind == SHORTCUT_HOME && at(XKB_KEY_XF86HomePage, 0).kind == SHORTCUT_HOME);
	CHECK(at(XKB_KEY_Tab, MOD_LOGO).kind == SHORTCUT_NEXT_APP && at(XKB_KEY_Tab, MOD_ALT).kind == SHORTCUT_NEXT_APP);
	CHECK(at(XKB_KEY_ISO_Left_Tab, MOD_LOGO | MOD_SHIFT).kind == SHORTCUT_PREVIOUS_APP);
	CHECK(at(XKB_KEY_q, MOD_LOGO).kind == SHORTCUT_CLOSE && at(XKB_KEY_w, MOD_LOGO).kind == SHORTCUT_CLOSE && at(XKB_KEY_F4, MOD_ALT).kind == SHORTCUT_CLOSE);
	CHECK(says(at(XKB_KEY_space, MOD_LOGO), "search") && says(at(XKB_KEY_comma, MOD_LOGO), "settings"));
	CHECK(says(at(XKB_KEY_q, MOD_LOGO | MOD_CTRL), "power") && says(at(XKB_KEY_XF86ScreenSaver, 0), "power"));
	CHECK(says(at(XKB_KEY_numbersign, MOD_LOGO | MOD_SHIFT), "screenshot") && says(at(XKB_KEY_Print, 0), "screenshot"));
	CHECK(says(at(XKB_KEY_XF86AudioRaiseVolume, 0), "volume-up") && says(at(XKB_KEY_XF86MonBrightnessDown, 0), "brightness-down"));
	CHECK(at(XKB_KEY_XF86Switch_VT_3, MOD_CTRL | MOD_ALT).kind == SHORTCUT_CONSOLE && at(XKB_KEY_XF86Switch_VT_3, 0).number == 3);
	/* Command for Ctrl. */
	CHECK(gives(at(XKB_KEY_c, MOD_LOGO), 0, MOD_CTRL) && gives(at(XKB_KEY_Z, MOD_LOGO | MOD_SHIFT), 0, MOD_CTRL | MOD_SHIFT));
	CHECK(gives(shortcut_find(XKB_KEY_c, MOD_LOGO, true), 0, MOD_CTRL | MOD_SHIFT) && gives(shortcut_find(XKB_KEY_a, MOD_LOGO, true), 0, MOD_CTRL));
	CHECK(gives(at(XKB_KEY_Left, MOD_LOGO), KEY_HOME, 0) && gives(at(XKB_KEY_Right, MOD_LOGO | MOD_SHIFT), KEY_END, MOD_SHIFT));
	CHECK(gives(at(XKB_KEY_Up, MOD_LOGO), KEY_HOME, MOD_CTRL) && gives(at(XKB_KEY_Down, MOD_LOGO), KEY_END, MOD_CTRL));
	/* Nothing else with it reaches an app. */
	CHECK(at(XKB_KEY_F1, MOD_LOGO).kind == SHORTCUT_IGNORE && at(XKB_KEY_c, MOD_LOGO | MOD_CTRL).kind == SHORTCUT_IGNORE);
	/* Caps Lock and Num Lock are held, in a way. */
	CHECK(at(XKB_KEY_h, MOD_LOGO | 2 | 16).kind == SHORTCUT_HOME && at(XKB_KEY_A, 2).kind == SHORTCUT_NONE);
	printf("%d checks, %d failed\n", checks, failed);
	return failed != 0;
}
