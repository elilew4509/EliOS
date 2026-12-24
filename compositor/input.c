/* SPDX-License-Identifier: GPL-2.0-or-later
 * Touch, keyboard and pointer input, edge gestures, and text field focus. */
#include "server.h"
#include <linux/input-event-codes.h>
#include <math.h>
#include <stdlib.h>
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
	struct wl_listener key, modifiers, destroy;
};

/* A finger on an app or panel: where its surface was when it came down. */
struct touch {
	struct wl_list link;
	int32_t id;
	double dx, dy, x0, y0;
	bool tap; /* so far, in the surface with the keyboard focus */
};

struct text_input {
	struct server *server;
	struct wlr_text_input_v3 *input;
	struct wl_listener enable, commit, disable, destroy;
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

void input_focus(struct server *s, struct wlr_surface *surface) {
	if (surface == s->seat->keyboard_state.focused_surface) {
		return;
	}
	if (!surface) {
		wlr_seat_keyboard_notify_clear_focus(s->seat);
		return;
	}
	struct wlr_keyboard *k = wlr_seat_get_keyboard(s->seat);
	wlr_seat_keyboard_notify_enter(s->seat, surface, k ? k->keycodes : NULL,
		k ? k->num_keycodes : 0, k ? &k->modifiers : NULL);
}

/* Qt enables text input for every window it enters, and never disables it when a field loses the
 * focus. A real field also describes itself, and its cursor has a size. */
static bool in_text_field(const struct wlr_text_input_v3 *input) {
	const struct wlr_text_input_v3_state *state = &input->current;
	return input->focused_surface && input->current_enabled && state->features &&
		(!(state->features & WLR_TEXT_INPUT_V3_FEATURE_CURSOR_RECTANGLE) ||
			state->cursor_rectangle.height > 0);
}

static void update_typing(struct server *s) {
	bool typing = false;
	struct wlr_text_input_v3 *input;
	wl_list_for_each(input, &s->text_inputs->text_inputs, link) {
		typing |= in_text_field(input);
	}
	if (typing != s->typing) {
		s->typing = typing;
		ipc_event(s, "typing", typing ? "on" : "off");
	}
}

/* A tap beside or in the field that has the focus: whoever put the keyboard away may want it back. Not at once,
 * for the tap may have been on something that ends the typing. */
static int tapped_while_typing(void *data) {
	struct server *s = data;
	if (s->typing) {
		ipc_event(s, "typing", "on");
	}
	return 0;
}

/* Text fields follow the keyboard focus. */
static void on_keyboard_focus(struct wl_listener *listener, void *data) {
	struct server *s = wl_container_of(listener, s, keyboard_focus);
	struct wlr_seat_keyboard_focus_change_event *event = data;
	struct wlr_surface *surface = event->new_surface;
	struct wlr_text_input_v3 *input;
	wl_list_for_each(input, &s->text_inputs->text_inputs, link) {
		if (input->focused_surface && input->focused_surface != surface) {
			wlr_text_input_v3_send_leave(input);
		}
		if (surface && !input->focused_surface && wl_resource_get_client(input->resource) ==
				wl_resource_get_client(surface->resource)) {
			wlr_text_input_v3_send_enter(input, surface);
		}
	}
	update_typing(s);
}

static void text_input_enable(struct wl_listener *listener, void *data) {
	struct text_input *t = wl_container_of(listener, t, enable);
	(void)data;
	update_typing(t->server);
}

static void text_input_commit(struct wl_listener *listener, void *data) {
	struct text_input *t = wl_container_of(listener, t, commit);
	(void)data;
	update_typing(t->server);
}

static void text_input_disable(struct wl_listener *listener, void *data) {
	struct text_input *t = wl_container_of(listener, t, disable);
	(void)data;
	update_typing(t->server);
}

static int text_input_gone(void *data) {
	update_typing(data);
	return 0;
}

static void text_input_destroy(struct wl_listener *listener, void *data) {
	struct text_input *t = wl_container_of(listener, t, destroy);
	(void)data;
	wl_list_remove(&t->enable.link);
	wl_list_remove(&t->commit.link);
	wl_list_remove(&t->disable.link);
	wl_list_remove(&t->destroy.link);
	/* It is still in the list now; look again once it is gone. */
	wl_event_loop_add_idle(wl_display_get_event_loop(t->server->display),
		(wl_event_loop_idle_func_t)(void (*)(void))text_input_gone, t->server);
	free(t);
}

static void new_text_input(struct wl_listener *listener, void *data) {
	struct server *s = wl_container_of(listener, s, new_text_input);
	struct wlr_text_input_v3 *input = data;
	struct text_input *t = calloc(1, sizeof(*t));
	if (!t) {
		return;
	}
	t->server = s;
	t->input = input;
	t->enable.notify = text_input_enable;
	wl_signal_add(&input->events.enable, &t->enable);
	t->commit.notify = text_input_commit;
	wl_signal_add(&input->events.commit, &t->commit);
	t->disable.notify = text_input_disable;
	wl_signal_add(&input->events.disable, &t->disable);
	t->destroy.notify = text_input_destroy;
	wl_signal_add(&input->events.destroy, &t->destroy);
	struct wlr_surface *surface = s->seat->keyboard_state.focused_surface;
	if (surface && wl_resource_get_client(input->resource) ==
			wl_resource_get_client(surface->resource)) {
		wlr_text_input_v3_send_enter(input, surface);
	}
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
		app_show(s, NULL);
		break;
	case ACTION_OVERVIEW:
		app_picture(s); /* the app on screen needs one too */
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
	if (!surface || !wlr_surface_accepts_touch(surface, s->seat)) {
		return;
	}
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
	struct touch *touch = find_touch(s, id);
	if (touch) {
		touch->tap = touch->tap && hypot(x - touch->x0, y - touch->y0) < 12;
		wlr_seat_touch_notify_motion(s->seat, t, id, x - touch->dx, y - touch->dy);
	}
}

static void deliver_up(struct server *s, int32_t id, uint32_t t) {
	struct touch *touch = find_touch(s, id);
	if (touch) {
		wlr_seat_touch_notify_up(s->seat, t, id);
		if (touch->tap && s->typing) {
			wl_event_source_timer_update(s->typing_timer, 200);
		}
		wl_list_remove(&touch->link);
		free(touch);
	}
}

static void schedule_tick(struct server *s) {
	enum gesture_result result;
	enum gesture_action action;
	uint32_t t = now_ms();
	uint32_t wait = gesture_tick(&s->gesture, t, &result, &action);
	if (result == GESTURE_REPLAY) {
		deliver_down(s, s->gesture.id, t, s->gesture.x0, s->gesture.y0);
		wlr_seat_touch_notify_frame(s->seat);
	}
	input_action(s, action);
	wl_event_source_timer_update(s->gesture_timer, wait);
}

int input_gesture_timer(void *data) {
	schedule_tick(data);
	return 0;
}

void input_touch_down(struct server *s, int32_t id, uint32_t t, double x, double y) {
	if (activity(s)) {
		s->swallowing = true;
		s->swallowed_touch = id;
		return;
	}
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
		break;
	}
	input_action(s, action);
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

static bool system_key(struct server *s, xkb_keysym_t sym, bool pressed) {
	const char *name = NULL;
	switch (sym) {
	case XKB_KEY_XF86PowerOff: name = "power"; break;
	case XKB_KEY_XF86AudioRaiseVolume: name = "volume-up"; break;
	case XKB_KEY_XF86AudioLowerVolume: name = "volume-down"; break;
	case XKB_KEY_XF86AudioMute: name = "mute"; break;
	case XKB_KEY_XF86AudioPlay:
	case XKB_KEY_XF86AudioPause: name = "play-pause"; break;
	case XKB_KEY_XF86AudioNext: name = "next"; break;
	case XKB_KEY_XF86AudioPrev: name = "previous"; break;
	case XKB_KEY_XF86HomePage:
	case XKB_KEY_Super_L:
		if (pressed) {
			input_action(s, ACTION_HOME);
		}
		return true;
	default:
		if (sym >= XKB_KEY_XF86Switch_VT_1 && sym <= XKB_KEY_XF86Switch_VT_12) {
			if (pressed && s->session && !s->locked) { /* someone may be logged in there */
				wlr_session_change_vt(s->session, sym - XKB_KEY_XF86Switch_VT_1 + 1);
			}
			return true;
		}
		return false;
	}
	if (pressed) {
		ipc_event(s, "key", name);
	}
	return true;
}

static void on_key(struct wl_listener *listener, void *data) {
	struct device *d = wl_container_of(listener, d, key);
	struct server *s = d->server;
	struct wlr_keyboard_key_event *event = data;
	bool pressed = event->state == WL_KEYBOARD_KEY_STATE_PRESSED;
	const xkb_keysym_t *syms;
	int n = d->keyboard->xkb_state
		? xkb_state_key_get_syms(d->keyboard->xkb_state, event->keycode + 8, &syms) : 0;
	bool power = n > 0 && syms[0] == XKB_KEY_XF86PowerOff;
	/* The buttons on headphones: no reason to light the screen. */
	bool media = n > 0 && (syms[0] == XKB_KEY_XF86AudioPlay || syms[0] == XKB_KEY_XF86AudioPause ||
		syms[0] == XKB_KEY_XF86AudioNext || syms[0] == XKB_KEY_XF86AudioPrev);
	if (!d->is_virtual && !power && !media && activity(s)) {
		return; /* only woke the screen; the power key's meaning is the shell's choice */
	}
	for (int i = 0; i < n && !d->is_virtual; i++) {
		if (system_key(s, syms[i], pressed)) {
			return;
		}
	}
	wlr_seat_set_keyboard(s->seat, d->keyboard);
	wlr_seat_keyboard_notify_key(s->seat, event->time_msec, event->keycode, event->state);
}

static void on_modifiers(struct wl_listener *listener, void *data) {
	struct device *d = wl_container_of(listener, d, modifiers);
	(void)data;
	wlr_seat_set_keyboard(d->server->seat, d->keyboard);
	wlr_seat_keyboard_notify_modifiers(d->server->seat, &d->keyboard->modifiers);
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
}

static void set_keymap(struct wlr_keyboard *keyboard) {
	/* Layout from the environment (XKB_DEFAULT_LAYOUT and friends). */
	struct xkb_context *context = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
	struct xkb_keymap *keymap = context
		? xkb_keymap_new_from_names(context, NULL, XKB_KEYMAP_COMPILE_NO_FLAGS) : NULL;
	if (keymap) {
		wlr_keyboard_set_keymap(keyboard, keymap);
	}
	xkb_keymap_unref(keymap);
	xkb_context_unref(context);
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
			set_keymap(d->keyboard);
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
	s->text_inputs = wlr_text_input_manager_v3_create(s->display);
	wlr_keyboard_init(&s->keys, &keys, "elios-keys");
	set_keymap(&s->keys);
	wlr_seat_set_keyboard(s->seat, &s->keys);
	update_capabilities(s);
#define LISTEN(signal, field, handler) \
	s->field.notify = handler; \
	wl_signal_add(&(signal), &s->field)
	LISTEN(s->backend->events.new_input, new_input, new_input);
	s->typing_timer = wl_event_loop_add_timer(wl_display_get_event_loop(s->display), tapped_while_typing, s);
	LISTEN(wlr_virtual_keyboard_manager_v1_create(s->display)->events.new_virtual_keyboard,
		new_virtual_keyboard, new_virtual_keyboard);
	LISTEN(s->text_inputs->events.new_text_input, new_text_input, new_text_input);
	LISTEN(s->seat->keyboard_state.events.focus_change, keyboard_focus, on_keyboard_focus);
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
