/* SPDX-License-Identifier: GPL-2.0-or-later
 * Touch, keyboard and pointer input, edge gestures, and text field focus. */
#include "server.h"
#include "shortcut.h"
#include <libinput.h>
#include <linux/input-event-codes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wlr/backend/libinput.h>
#include <wlr/backend/session.h>
#include <wlr/interfaces/wlr_keyboard.h>
#include <wlr/types/wlr_compositor.h>
#include <wlr/types/wlr_data_device.h>
#include <wlr/types/wlr_input_device.h>
#include <wlr/types/wlr_pointer.h>
#include <wlr/types/wlr_primary_selection.h>
#include <wlr/types/wlr_touch.h>
#include <wlr/types/wlr_virtual_keyboard_v1.h>
#include <xkbcommon/xkbcommon.h>

#define EMULATED_TOUCH 1000 /* touch id of the mouse in a nested test session */

struct device {
	struct wl_list link;
	struct server *server;
	struct wlr_input_device *device;
	struct wlr_keyboard *keyboard;
	bool is_virtual;
	bool letters;       /* a real keyboard to write with */
	bool command_alone; /* the command key went down, and nothing after it */
	uint8_t taken[96];  /* bit by key code: keys that went down without an app hearing of it */
	struct wl_listener key, modifiers, destroy;
};

/* A finger on an app or panel: where its surface was when it came down. */
struct touch {
	struct wl_list link;
	int32_t id;
	double dx, dy, x0, y0;
	bool tap; /* so far, in the surface with the keyboard focus */
};

/* ---- focus ---- */

static struct wlr_surface *surface_at(struct server *s, double x, double y, double *sx, double *sy) {
	struct wlr_scene_node *node = wlr_scene_node_at(&s->scene->tree.node, x, y, sx, sy);
	if (!node || node->type != WLR_SCENE_NODE_BUFFER) {
		return NULL;
	}
	struct wlr_scene_surface *surface =
		wlr_scene_surface_try_from_buffer(wlr_scene_buffer_from_node(node));
	return surface ? surface->surface : NULL;
}

/* What apps are told is held: not the command key, which is the system's. */
static struct wlr_keyboard_modifiers modifiers_for_apps(const struct wlr_keyboard *keyboard) {
	struct wlr_keyboard_modifiers m = keyboard->modifiers;
	m.depressed &= ~(uint32_t)MOD_LOGO;
	m.latched &= ~(uint32_t)MOD_LOGO;
	return m;
}

void input_focus(struct server *s, struct wlr_surface *surface) {
	if (surface == s->seat->keyboard_state.focused_surface) {
		return;
	}
	if (!surface) {
		wlr_seat_keyboard_notify_clear_focus(s->seat);
		return;
	}
	struct wlr_keyboard *k = wlr_seat_get_keyboard(s->seat);
	struct wlr_keyboard_modifiers m = {0};
	if (k) {
		m = modifiers_for_apps(k);
	}
	wlr_seat_keyboard_notify_enter(s->seat, surface, k ? k->keycodes : NULL, k ? k->num_keycodes : 0, k ? &m : NULL);
}

/* ---- gestures ---- */

/* Press and release one key in the focused app. */
static void send_key(struct server *s, uint32_t key) {
	struct wlr_keyboard *previous = wlr_seat_get_keyboard(s->seat);
	uint32_t t = now_ms();
	wlr_seat_set_keyboard(s->seat, &s->keys);
	wlr_seat_keyboard_notify_key(s->seat, t, key, WL_KEYBOARD_KEY_STATE_PRESSED);
	wlr_seat_keyboard_notify_key(s->seat, t, key, WL_KEYBOARD_KEY_STATE_RELEASED);
	if (previous && previous != &s->keys) {
		wlr_seat_set_keyboard(s->seat, previous);
	}
}

void input_action(struct server *s, enum gesture_action action) {
	if (s->locked) {
		if (action == ACTION_HOME || action == ACTION_OVERVIEW) {
			lock_open(s); /* the home button, or a swipe up from the edge, also a slow one; does nothing if there is a PIN */
		}
		return;
	}
	switch (action) {
	case ACTION_NONE:
	case ACTION_COUNT:
		return;
	case ACTION_BACK:
		if (s->layer_focus) {
			ipc_event(s, "action", "back"); /* a panel is open: closing it is the shell's job */
		} else if (s->active) {
			send_key(s, KEY_BACK);
		}
		return;
	case ACTION_HOME:
		app_leave(s);
		break;
	case ACTION_OVERVIEW:
		app_picture(s); /* the app on screen needs one too */
		app_lift(s, 0);
		break;
	default:
		break;
	}
	ipc_event(s, "action", gesture_action_name(action));
}

/* While a panel holds the keyboard, a touch beside it closes the panel and does nothing else.
 * So panels need no screen-sized transparent surface, which would cost 12 MB a buffer. */
static bool beside_panel(struct server *s, struct wlr_surface *surface, double x, double y) {
	if (s->locked || !s->layer_focus || (surface &&
			wlr_surface_get_root_surface(surface) == s->layer_focus->surface)) {
		return false;
	}
	double sx, sy;
	struct wlr_scene_node *node = wlr_scene_node_at(&s->scene->tree.node, x, y, &sx, &sy);
	for (; node; node = node->parent ? &node->parent->node : NULL) {
		if (node == &s->layers[2]->node || node == &s->layers[3]->node) {
			return false; /* the keyboard, the bars, a notification */
		}
	}
	return true;
}

static void deliver_down(struct server *s, int32_t id, uint32_t t, double x, double y) {
	double sx, sy;
	struct wlr_surface *surface = surface_at(s, x, y, &sx, &sy);
	if (beside_panel(s, surface, x, y)) {
		ipc_event(s, "action", "dismiss");
		return;
	}
	if (divider_down(s, id, x, y)) {
		return;
	}
	if (!surface || !wlr_surface_accepts_touch(surface, s->seat)) {
		return;
	}
	app_touched(s, surface);
	struct touch *touch = calloc(1, sizeof(*touch));
	if (!touch) {
		return;
	}
	*touch = (struct touch){.id = id, .dx = x - sx, .dy = y - sy, .x0 = x, .y0 = y,
		.tap = wlr_surface_get_root_surface(surface) == s->seat->keyboard_state.focused_surface};
	wl_list_insert(&s->touches, &touch->link);
	wlr_seat_touch_notify_down(s->seat, surface, t, id, sx, sy);
}

static struct touch *find_touch(struct server *s, int32_t id) {
	struct touch *touch;
	wl_list_for_each(touch, &s->touches, link) {
		if (touch->id == id) {
			return touch;
		}
	}
	return NULL;
}

static void deliver_motion(struct server *s, int32_t id, uint32_t t, double x, double y) {
	struct touch *touch = divider_motion(s, id, x, y) ? NULL : find_touch(s, id);
	if (touch) {
		touch->tap = touch->tap && hypot(x - touch->x0, y - touch->y0) < 12;
		wlr_seat_touch_notify_motion(s->seat, t, id, x - touch->dx, y - touch->dy);
	}
}

static void deliver_up(struct server *s, int32_t id, uint32_t t) {
	struct touch *touch = divider_up(s, id) ? NULL : find_touch(s, id);
	if (touch) {
		wlr_seat_touch_notify_up(s->seat, t, id);
		if (touch->tap && s->typing) {
			wl_event_source_timer_update(s->typing_timer, 200);
		}
		wl_list_remove(&touch->link);
		free(touch);
	}
}

/* Back, from the edge of one of two apps, is for that one. */
static void finish_gesture(struct server *s, enum gesture_action action) {
	double sx, sy;
	struct wlr_surface *surface = action == ACTION_BACK ? surface_at(s, s->gesture.x0, s->gesture.y0, &sx, &sy) : NULL;
	if (surface) {
		app_touched(s, surface);
	}
	input_action(s, action);
}

static void schedule_tick(struct server *s) {
	enum gesture_result result;
	enum gesture_action action;
	uint32_t t = now_ms();
	if (s->covered && s->gesture.phase == PHASE_ACTIVE) {
		return; /* the lock screen is held by a finger: it opens when that lets go, not when it rests */
	}
	uint32_t wait = gesture_tick(&s->gesture, t, &result, &action);
	if (result == GESTURE_REPLAY) {
		deliver_down(s, s->gesture.id, t, s->gesture.x0, s->gesture.y0);
		wlr_seat_touch_notify_frame(s->seat);
	}
	finish_gesture(s, action);
	wl_event_source_timer_update(s->gesture_timer, wait);
}

static void after_waiting_touches(void *data) {
	schedule_tick(data);
}

/* After a busy moment timers come before the touches that waited with them, and a swipe would pass for a finger
 * at rest. So the clock is looked at only when those are done. */
int input_gesture_timer(void *data) {
	struct server *s = data;
	wl_event_loop_add_idle(wl_display_get_event_loop(s->display), after_waiting_touches, s);
	return 0;
}

void input_touch_down(struct server *s, int32_t id, uint32_t t, double x, double y) {
	if (activity(s)) {
		s->swallowing = true;
		s->swallowed_touch = id;
		return;
	}
	/* A finger that comes from below the screen is first felt somewhat above its edge. But keys at the edge must answer at once. */
	s->gesture.config.bottom_size = keyboard_shown(s) ? 0 : 26;
	switch (gesture_down(&s->gesture, id, t, x, y)) {
	case GESTURE_REPLAY:
		deliver_down(s, s->gesture.id, t, s->gesture.x0, s->gesture.y0);
		/* fallthrough */
	case GESTURE_PASS:
		deliver_down(s, id, t, x, y);
		break;
	case GESTURE_HOLD:
	case GESTURE_CONSUME:
		break;
	}
	schedule_tick(s);
}

void input_touch_motion(struct server *s, int32_t id, uint32_t t, double x, double y) {
	if (s->swallowing && id == s->swallowed_touch) {
		return;
	}
	activity(s);
	switch (gesture_motion(&s->gesture, id, t, x, y)) {
	case GESTURE_REPLAY:
		deliver_down(s, id, t, s->gesture.x0, s->gesture.y0);
		/* fallthrough */
	case GESTURE_PASS:
		deliver_motion(s, id, t, x, y);
		break;
	case GESTURE_HOLD:
	case GESTURE_CONSUME:
		if (s->covered && s->gesture.phase == PHASE_ACTIVE && s->gesture.edge == EDGE_BOTTOM) {
			lock_lift(s, s->gesture.y0 - y > 1 ? s->gesture.y0 - y : 1);
		} else if (s->active && !s->locked && !s->layer_focus && s->gesture.phase == PHASE_ACTIVE && s->gesture.edge == EDGE_BOTTOM &&
				s->gesture.config.bottom == ACTION_HOME) {
			app_lift(s, s->gesture.y0 - y > 1 ? s->gesture.y0 - y : 1);
		}
		break;
	}
}

void input_touch_up(struct server *s, int32_t id, uint32_t t) {
	if (s->swallowing && id == s->swallowed_touch) {
		s->swallowing = false;
		return;
	}
	enum gesture_action action;
	switch (gesture_up(&s->gesture, id, t, &action)) {
	case GESTURE_REPLAY:
		deliver_down(s, id, t, s->gesture.x0, s->gesture.y0);
		/* fallthrough */
	case GESTURE_PASS:
		deliver_up(s, id, t);
		break;
	case GESTURE_HOLD:
	case GESTURE_CONSUME:
		if (action == ACTION_NONE && s->lock_slide.at >= s->gesture.config.commit_distance) {
			action = ACTION_HOME; /* whatever the edge does otherwise */
		} else if (action == ACTION_NONE) {
			lock_lift(s, 0); /* not far enough */
			app_lift(s, 0);
		}
		break;
	}
	finish_gesture(s, action);
}

static void on_touch_down(struct wl_listener *listener, void *data) {
	struct server *s = wl_container_of(listener, s, touch_down);
	struct wlr_touch_down_event *event = data;
	double x, y;
	wlr_cursor_absolute_to_layout_coords(s->cursor, &event->touch->base, event->x, event->y, &x, &y);
	wlr_cursor_unset_image(s->cursor);
	input_touch_down(s, event->touch_id, event->time_msec, x, y);
}

static void on_touch_motion(struct wl_listener *listener, void *data) {
	struct server *s = wl_container_of(listener, s, touch_motion);
	struct wlr_touch_motion_event *event = data;
	double x, y;
	wlr_cursor_absolute_to_layout_coords(s->cursor, &event->touch->base, event->x, event->y, &x, &y);
	input_touch_motion(s, event->touch_id, event->time_msec, x, y);
}

static void on_touch_up(struct wl_listener *listener, void *data) {
	struct server *s = wl_container_of(listener, s, touch_up);
	struct wlr_touch_up_event *event = data;
	input_touch_up(s, event->touch_id, event->time_msec);
}

/* The touch controller was reset or a palm was seen: drop everything in progress. */
static void on_touch_cancel(struct wl_listener *listener, void *data) {
	struct server *s = wl_container_of(listener, s, touch_cancel);
	(void)data;
	input_cancel(s);
}

void input_cancel(struct server *s) {
	gesture_cancel(&s->gesture);
	s->swallowing = false;
	if (s->dividing) { /* back to where it was */
		s->dividing = false;
		apps_arrange(s);
	}
	struct wlr_touch_point *point, *next;
	wl_list_for_each_safe(point, next, &s->seat->touch_state.touch_points, link) {
		if (point->client) {
			wlr_seat_touch_notify_cancel(s->seat, point->client);
			break; /* cancels every point of that client; the rest end with their "up" */
		}
	}
	struct touch *touch, *tmp;
	wl_list_for_each_safe(touch, tmp, &s->touches, link) {
		wl_list_remove(&touch->link);
		free(touch);
	}
}

static void on_touch_frame(struct wl_listener *listener, void *data) {
	struct server *s = wl_container_of(listener, s, touch_frame);
	(void)data;
	wlr_seat_touch_notify_frame(s->seat);
}

/* ---- keyboards ---- */

/* The app in front, or the ones behind it, most recently used first. While the command key stays down the next Tab
 * goes further back: the oldest one is always the one not seen yet. */
static void switch_app(struct server *s, bool backwards) {
	struct app *app, *next = NULL;
	int at = 0;
	wl_list_for_each(app, &s->apps, link) {
		if (!app->mapped || app->toplevel->parent || app == s->active) {
			continue;
		}
		if (at++ > s->switched && !backwards) {
			break;
		}
		next = app;
	}
	if (next) {
		s->switched++;
		app_show(s, next);
	}
}

static void run_shortcut(struct server *s, struct device *d, const struct shortcut *shortcut, uint32_t code, uint32_t t) {
	bool media = shortcut->kind == SHORTCUT_EVENT && (strncmp(shortcut->name, "volume", 6) == 0 || strcmp(shortcut->name, "mute") == 0 ||
		strcmp(shortcut->name, "power") == 0 || strcmp(shortcut->name, "play-pause") == 0 || strcmp(shortcut->name, "next") == 0 ||
		strcmp(shortcut->name, "previous") == 0 || strncmp(shortcut->name, "brightness", 10) == 0);
	if (s->locked && !media && shortcut->kind != SHORTCUT_KEY && shortcut->kind != SHORTCUT_HOME) {
		return; /* someone may be logged in on another console, too */
	}
	switch (shortcut->kind) {
	case SHORTCUT_NONE:
	case SHORTCUT_IGNORE:
		break;
	case SHORTCUT_HOME: input_action(s, ACTION_HOME); break;
	case SHORTCUT_BACK: input_action(s, ACTION_BACK); break;
	case SHORTCUT_OVERVIEW: input_action(s, ACTION_OVERVIEW); break;
	case SHORTCUT_NEXT_APP: switch_app(s, false); break;
	case SHORTCUT_PREVIOUS_APP: switch_app(s, true); break;
	case SHORTCUT_CLOSE:
		if (s->active && !s->layer_focus) {
			wlr_xdg_toplevel_send_close(app_dialog(s->active)->toplevel);
		}
		break;
	case SHORTCUT_CONSOLE:
		if (s->session) {
			wlr_session_change_vt(s->session, shortcut->number);
		}
		break;
	case SHORTCUT_EVENT: ipc_event(s, "key", shortcut->name); break;
	case SHORTCUT_KEY: {
		struct wlr_keyboard_modifiers m = modifiers_for_apps(d->keyboard);
		uint32_t key = shortcut->key ? shortcut->key : code;
		m.depressed = shortcut->modifiers;
		wlr_seat_set_keyboard(s->seat, d->keyboard);
		wlr_seat_keyboard_notify_modifiers(s->seat, &m);
		wlr_seat_keyboard_notify_key(s->seat, t, key, WL_KEYBOARD_KEY_STATE_PRESSED);
		wlr_seat_keyboard_notify_key(s->seat, t, key, WL_KEYBOARD_KEY_STATE_RELEASED);
		m = modifiers_for_apps(d->keyboard);
		wlr_seat_keyboard_notify_modifiers(s->seat, &m);
		break;
	}
	}
}

/* On the home screen no surface has the keyboard. Whoever types there is looking for an app. Enter, Backspace, Escape
 * and the space count as well: the shell may need a moment to open its search, and they must not get lost meanwhile. */
static void typed_at_home(struct server *s, struct device *d, uint32_t code, uint32_t modifiers) {
	char text[8];
	int n = xkb_state_key_get_utf8(d->keyboard->xkb_state, code + 8, text, sizeof(text));
	if (!s->locked && !s->active && !s->layer_focus && !(modifiers & (MOD_CTRL | MOD_ALT | MOD_LOGO)) &&
			n > 0 && n < (int)sizeof(text) && ((unsigned char)text[0] > ' ' || strchr("\r\b\x1b ", text[0])) && text[0] != 0x7f) {
		ipc_text(s, "text", text);
	}
}

static void on_key(struct wl_listener *listener, void *data) {
	struct device *d = wl_container_of(listener, d, key);
	struct server *s = d->server;
	struct wlr_keyboard_key_event *event = data;
	bool pressed = event->state == WL_KEYBOARD_KEY_STATE_PRESSED;
	uint32_t code = event->keycode;
	if (d->is_virtual || code >= sizeof(d->taken) * 8 || !d->keyboard->xkb_state) {
		wlr_seat_set_keyboard(s->seat, d->keyboard);
		wlr_seat_keyboard_notify_key(s->seat, event->time_msec, code, event->state);
		return;
	}
	const xkb_keysym_t *syms;
	int n = xkb_state_key_get_syms(d->keyboard->xkb_state, code + 8, &syms);
	xkb_keysym_t sym = n > 0 ? syms[0] : XKB_KEY_NoSymbol;
	bool command = sym == XKB_KEY_Super_L || sym == XKB_KEY_Super_R;
	if (sym == XKB_KEY_XF86AudioRaiseVolume || sym == XKB_KEY_XF86AudioLowerVolume) {
		s->volume_held = pressed;
	}
	if (!pressed) {
		if (command) {
			s->switched = 0;
			if (d->command_alone && !activity(s)) {
				input_action(s, ACTION_HOME); /* pressed and let go with nothing in between */
			}
			d->command_alone = false;
		} else if (sym == XKB_KEY_Alt_L || sym == XKB_KEY_Meta_L) {
			s->switched = 0;
		}
		/* An app hears of a key's end only if it heard of its start. */
		bool taken = d->taken[code / 8] & 1 << code % 8;
		d->taken[code / 8] &= ~(1 << code % 8);
		if (!taken) {
			wlr_seat_set_keyboard(s->seat, d->keyboard);
			wlr_seat_keyboard_notify_key(s->seat, event->time_msec, code, event->state);
		}
		return;
	}
	d->command_alone = false;
	struct app *front = s->active && !s->layer_focus ? s->active : NULL;
	bool terminal = front && front->toplevel->app_id && strcmp(front->toplevel->app_id, "foot") == 0;
	uint32_t modifiers = wlr_keyboard_get_modifiers(d->keyboard);
	struct shortcut shortcut = shortcut_find(sym, modifiers, terminal);
	if (sym == XKB_KEY_XF86PowerOff && s->volume_held && !s->locked && !s->blanked) {
		shortcut.name = "screenshot";
	}
	if (sym == XKB_KEY_Escape && s->layer_focus && !s->locked && !(modifiers & (MOD_SHIFT | MOD_CTRL | MOD_ALT | MOD_LOGO))) {
		shortcut.kind = SHORTCUT_BACK; /* out of any panel */
	}
	/* The buttons on headphones are no reason to light the screen, and what the power key means then is the shell's choice. */
	bool dark = shortcut.kind == SHORTCUT_EVENT && (sym == XKB_KEY_XF86PowerOff || sym == XKB_KEY_XF86AudioPlay ||
		sym == XKB_KEY_XF86AudioPause || sym == XKB_KEY_XF86AudioNext || sym == XKB_KEY_XF86AudioPrev);
	bool woke = !dark && activity(s);
	if (woke || command || shortcut.kind != SHORTCUT_NONE) {
		d->taken[code / 8] |= 1 << code % 8;
		d->command_alone = command && !woke;
		if (!woke && !command) {
			run_shortcut(s, d, &shortcut, code, event->time_msec);
		}
		return;
	}
	wlr_seat_set_keyboard(s->seat, d->keyboard);
	wlr_seat_keyboard_notify_key(s->seat, event->time_msec, code, event->state);
	if (!s->seat->keyboard_state.focused_surface) {
		typed_at_home(s, d, code, modifiers);
	}
}

static void on_modifiers(struct wl_listener *listener, void *data) {
	struct device *d = wl_container_of(listener, d, modifiers);
	(void)data;
	struct wlr_keyboard_modifiers m = modifiers_for_apps(d->keyboard);
	wlr_seat_set_keyboard(d->server->seat, d->keyboard);
	wlr_seat_keyboard_notify_modifiers(d->server->seat, &m);
}

/* Is there a keyboard to write with? Buttons on the case and on headphones are keyboards too, to Linux. */
static void update_letters(struct server *s) {
	bool letters = false;
	struct device *d;
	wl_list_for_each(d, &s->devices, link) {
		letters |= d->letters;
	}
	if (letters != s->letters) {
		s->letters = letters;
		ipc_event(s, "keyboard", letters ? "on" : "off");
	}
}

static void update_capabilities(struct server *s) {
	uint32_t caps = WL_SEAT_CAPABILITY_KEYBOARD | WL_SEAT_CAPABILITY_TOUCH;
	struct device *d;
	wl_list_for_each(d, &s->devices, link) {
		if (d->device->type == WLR_INPUT_DEVICE_POINTER && !s->pointer_is_touch) {
			caps |= WL_SEAT_CAPABILITY_POINTER;
		}
	}
	wlr_seat_set_capabilities(s->seat, caps);
}

static void add_device(struct server *s, struct wlr_input_device *device, bool is_virtual);

static void on_device_destroy(struct wl_listener *listener, void *data) {
	struct device *d = wl_container_of(listener, d, destroy);
	struct server *s = d->server;
	(void)data;
	if (d->keyboard) {
		wl_list_remove(&d->key.link);
		wl_list_remove(&d->modifiers.link);
		if (wlr_seat_get_keyboard(s->seat) == d->keyboard) {
			wlr_seat_set_keyboard(s->seat, &s->keys);
		}
	}
	wl_list_remove(&d->destroy.link);
	wl_list_remove(&d->link);
	free(d);
	update_capabilities(s);
	update_letters(s);
}

/* The layout the user chose, or else the environment's (XKB_DEFAULT_LAYOUT and friends). */
static struct xkb_keymap *make_keymap(const char *layout, const char *variant, const char *options) {
	const struct xkb_rule_names names = {.layout = layout, .variant = variant, .options = options};
	struct xkb_context *context = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
	struct xkb_keymap *keymap = context
		? xkb_keymap_new_from_names(context, &names, XKB_KEYMAP_COMPILE_NO_FLAGS) : NULL;
	xkb_context_unref(context);
	return keymap;
}

static void set_keymap(struct server *s, struct wlr_keyboard *keyboard) {
	if (!s->keymap) {
		s->keymap = make_keymap(NULL, NULL, NULL);
	}
	if (s->keymap) {
		wlr_keyboard_set_keymap(keyboard, s->keymap);
	}
}

bool input_set_layout(struct server *s, const char *layout, const char *variant, const char *options) {
	struct xkb_keymap *keymap = make_keymap(layout, variant, options);
	if (!keymap) {
		return false;
	}
	xkb_keymap_unref(s->keymap);
	s->keymap = keymap;
	struct device *d;
	wl_list_for_each(d, &s->devices, link) {
		if (d->keyboard && !d->is_virtual) {
			set_keymap(s, d->keyboard);
		}
	}
	return true;
}

/* ---- for tests: a keyboard that isn't there ---- */

static struct wlr_keyboard *test_keyboard;

bool input_test_keyboard(struct server *s, const char *what) {
	static const struct wlr_keyboard_impl impl = {.name = "elios-test"};
	int code, down;
	if (strcmp(what, "on") == 0 && !test_keyboard) {
		test_keyboard = calloc(1, sizeof(*test_keyboard));
		if (test_keyboard) {
			wlr_keyboard_init(test_keyboard, &impl, "elios-test");
			add_device(s, &test_keyboard->base, false);
		}
		return test_keyboard;
	}
	if (strcmp(what, "off") == 0 && test_keyboard) {
		wlr_keyboard_finish(test_keyboard);
		free(test_keyboard);
		test_keyboard = NULL;
		return true;
	}
	if (!test_keyboard || sscanf(what, "%d %d", &code, &down) != 2) {
		return false;
	}
	struct wlr_keyboard_key_event event = {.time_msec = now_ms(), .keycode = code, .update_state = true,
		.state = down ? WL_KEYBOARD_KEY_STATE_PRESSED : WL_KEYBOARD_KEY_STATE_RELEASED};
	wlr_keyboard_notify_key(test_keyboard, &event);
	return true;
}

static void add_device(struct server *s, struct wlr_input_device *device, bool is_virtual) {
	struct device *d = calloc(1, sizeof(*d));
	if (!d) {
		return;
	}
	d->server = s;
	d->device = device;
	d->is_virtual = is_virtual;
	d->destroy.notify = on_device_destroy;
	wl_signal_add(&device->events.destroy, &d->destroy);
	wl_list_insert(&s->devices, &d->link);
	if (device->type == WLR_INPUT_DEVICE_KEYBOARD) {
		d->keyboard = wlr_keyboard_from_input_device(device);
		if (!is_virtual) {
			set_keymap(s, d->keyboard);
			struct libinput_device *real = wlr_input_device_is_libinput(device) ? wlr_libinput_get_device_handle(device) : NULL;
			d->letters = real ? libinput_device_keyboard_has_key(real, KEY_Q) == 1 && libinput_device_keyboard_has_key(real, KEY_SPACE) == 1
				: device->name && strcmp(device->name, "elios-test") == 0;
			wlr_keyboard_set_repeat_info(d->keyboard, 25, 500);
		}
		d->key.notify = on_key;
		wl_signal_add(&d->keyboard->events.key, &d->key);
		d->modifiers.notify = on_modifiers;
		wl_signal_add(&d->keyboard->events.modifiers, &d->modifiers);
	} else if (device->type == WLR_INPUT_DEVICE_TOUCH || device->type == WLR_INPUT_DEVICE_POINTER) {
		wlr_cursor_attach_input_device(s->cursor, device);
	}
	update_capabilities(s);
	update_letters(s);
	input_map_devices(s);
}

/* Touch positions are relative to the panel, so they must turn with the output. */
void input_map_devices(struct server *s) {
	struct device *d;
	wl_list_for_each(d, &s->devices, link) {
		if (d->device->type == WLR_INPUT_DEVICE_TOUCH && s->output) {
			wlr_cursor_map_input_to_output(s->cursor, d->device, s->output);
		}
	}
}

static void new_input(struct wl_listener *listener, void *data) {
	struct server *s = wl_container_of(listener, s, new_input);
	add_device(s, data, false);
}

static void new_virtual_keyboard(struct wl_listener *listener, void *data) {
	struct server *s = wl_container_of(listener, s, new_virtual_keyboard);
	struct wlr_virtual_keyboard_v1 *keyboard = data;
	add_device(s, &keyboard->keyboard.base, true);
}

/* ---- pointer ---- */

static void pointer_moved(struct server *s, uint32_t t) {
	double x = s->cursor->x, y = s->cursor->y, sx, sy;
	if (s->pointer_is_touch) {
		if (s->emulated_down) {
			input_touch_motion(s, EMULATED_TOUCH, t, x, y);
			wlr_seat_touch_notify_frame(s->seat);
		}
		return;
	}
	activity(s);
	struct wlr_surface *surface = surface_at(s, x, y, &sx, &sy);
	if (surface) {
		wlr_seat_pointer_notify_enter(s->seat, surface, sx, sy);
		wlr_seat_pointer_notify_motion(s->seat, t, sx, sy);
	} else {
		wlr_seat_pointer_notify_clear_focus(s->seat);
		wlr_cursor_set_xcursor(s->cursor, s->cursors, "default");
	}
}

static void on_motion(struct wl_listener *listener, void *data) {
	struct server *s = wl_container_of(listener, s, motion);
	struct wlr_pointer_motion_event *event = data;
	wlr_cursor_move(s->cursor, &event->pointer->base, event->delta_x, event->delta_y);
	pointer_moved(s, event->time_msec);
}

static void on_motion_absolute(struct wl_listener *listener, void *data) {
	struct server *s = wl_container_of(listener, s, motion_absolute);
	struct wlr_pointer_motion_absolute_event *event = data;
	wlr_cursor_warp_absolute(s->cursor, &event->pointer->base, event->x, event->y);
	pointer_moved(s, event->time_msec);
}

static void on_button(struct wl_listener *listener, void *data) {
	struct server *s = wl_container_of(listener, s, button);
	struct wlr_pointer_button_event *event = data;
	bool pressed = event->state == WL_POINTER_BUTTON_STATE_PRESSED;
	if (!s->pointer_is_touch) {
		if (!activity(s)) {
			wlr_seat_pointer_notify_button(s->seat, event->time_msec, event->button, event->state);
		}
		return;
	}
	if (event->button != BTN_LEFT || pressed == s->emulated_down) {
		return;
	}
	s->emulated_down = pressed;
	if (pressed) {
		input_touch_down(s, EMULATED_TOUCH, event->time_msec, s->cursor->x, s->cursor->y);
	} else {
		input_touch_up(s, EMULATED_TOUCH, event->time_msec);
	}
	wlr_seat_touch_notify_frame(s->seat);
}

static void on_axis(struct wl_listener *listener, void *data) {
	struct server *s = wl_container_of(listener, s, axis);
	struct wlr_pointer_axis_event *event = data;
	wlr_seat_pointer_notify_axis(s->seat, event->time_msec, event->orientation, event->delta,
		event->delta_discrete, event->source, event->relative_direction);
}

static void on_pointer_frame(struct wl_listener *listener, void *data) {
	struct server *s = wl_container_of(listener, s, pointer_frame);
	(void)data;
	wlr_seat_pointer_notify_frame(s->seat);
}

static void on_request_cursor(struct wl_listener *listener, void *data) {
	struct server *s = wl_container_of(listener, s, request_cursor);
	struct wlr_seat_pointer_request_set_cursor_event *event = data;
	if (s->seat->pointer_state.focused_client == event->seat_client) {
		wlr_cursor_set_surface(s->cursor, event->surface, event->hotspot_x, event->hotspot_y);
	}
}

static void on_request_selection(struct wl_listener *listener, void *data) {
	struct server *s = wl_container_of(listener, s, request_selection);
	struct wlr_seat_request_set_selection_event *event = data;
	if (!event->source) {
		clipboard_forget(); /* emptied on purpose, by a password manager for instance */
	}
	wlr_seat_set_selection(s->seat, event->source, event->serial);
}

static void on_request_primary(struct wl_listener *listener, void *data) {
	struct server *s = wl_container_of(listener, s, request_primary);
	struct wlr_seat_request_set_primary_selection_event *event = data;
	wlr_seat_set_primary_selection(s->seat, event->source, event->serial);
}

void input_init(struct server *s) {
	static const struct wlr_keyboard_impl keys = {.name = "elios-keys"};
	wl_list_init(&s->devices);
	wl_list_init(&s->touches);
	s->pointer_is_touch = getenv("ELIOS_POINTER_IS_TOUCH") != NULL;
	s->test_input = getenv("ELIOS_TEST") != NULL;
	s->cursor = wlr_cursor_create();
	wlr_cursor_attach_output_layout(s->cursor, s->layout);
	s->cursors = wlr_xcursor_manager_create(NULL, 24);
	s->seat = wlr_seat_create(s->display, "seat0");
	typing_init(s);
	clipboard_init(s);
	wlr_keyboard_init(&s->keys, &keys, "elios-keys");
	set_keymap(s, &s->keys);
	wlr_seat_set_keyboard(s->seat, &s->keys);
	update_capabilities(s);
#define LISTEN(signal, field, handler) \
	s->field.notify = handler; \
	wl_signal_add(&(signal), &s->field)
	LISTEN(s->backend->events.new_input, new_input, new_input);
	LISTEN(wlr_virtual_keyboard_manager_v1_create(s->display)->events.new_virtual_keyboard,
		new_virtual_keyboard, new_virtual_keyboard);
	LISTEN(s->seat->events.request_set_cursor, request_cursor, on_request_cursor);
	LISTEN(s->seat->events.request_set_selection, request_selection, on_request_selection);
	LISTEN(s->seat->events.request_set_primary_selection, request_primary, on_request_primary);
	LISTEN(s->cursor->events.touch_down, touch_down, on_touch_down);
	LISTEN(s->cursor->events.touch_up, touch_up, on_touch_up);
	LISTEN(s->cursor->events.touch_motion, touch_motion, on_touch_motion);
	LISTEN(s->cursor->events.touch_cancel, touch_cancel, on_touch_cancel);
	LISTEN(s->cursor->events.touch_frame, touch_frame, on_touch_frame);
	LISTEN(s->cursor->events.motion, motion, on_motion);
	LISTEN(s->cursor->events.motion_absolute, motion_absolute, on_motion_absolute);
	LISTEN(s->cursor->events.button, button, on_button);
	LISTEN(s->cursor->events.axis, axis, on_axis);
	LISTEN(s->cursor->events.frame, pointer_frame, on_pointer_frame);
#undef LISTEN
}
