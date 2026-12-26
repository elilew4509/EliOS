/* SPDX-License-Identifier: GPL-2.0-or-later
 * Text fields: which one is being typed in, and what stands before its cursor. */
#include "server.h"
#include "text-input-unstable-v3-protocol.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct text_input {
	struct server *server;
	struct wlr_text_input_v3 *input;
	struct wl_listener enable, commit, disable, destroy;
};

/* Qt enables text input for every window it enters, and never disables it when a field loses the
 * focus. A real field also describes itself, and its cursor has a size. Of a web page without a field Qt names only
 * the kind of text: that alone is no field. (SDL does so too, for programs that don't tell it where they write.) */
static bool in_text_field(const struct wlr_text_input_v3 *input) {
	const struct wlr_text_input_v3_state *state = &input->current;
	return input->focused_surface && input->current_enabled && state->features &&
		(state->features & WLR_TEXT_INPUT_V3_FEATURE_CURSOR_RECTANGLE ? state->cursor_rectangle.height > 0 :
			(state->features & WLR_TEXT_INPUT_V3_FEATURE_SURROUNDING_TEXT) != 0);
}

static struct wlr_text_input_v3 *focused_field(struct server *s) {
	struct wlr_text_input_v3 *input;
	wl_list_for_each(input, &s->text_inputs->text_inputs, link) {
		if (in_text_field(input)) {
			return input;
		}
	}
	return NULL;
}

/* ---- words, for the on-screen keyboard's suggestions ---- */

/* The text before the cursor, as far as the field tells it. False for passwords and the like, and while text is
 * selected: nothing of those leaves the compositor. */
static bool text_before(const struct wlr_text_input_v3 *input, const char **text, size_t *len) {
	const struct wlr_text_input_v3_state *state = &input->current;
	const uint32_t secret = ZWP_TEXT_INPUT_V3_CONTENT_HINT_HIDDEN_TEXT | ZWP_TEXT_INPUT_V3_CONTENT_HINT_SENSITIVE_DATA;
	uint32_t purpose = state->content_type.purpose;
	if (state->content_type.hint & secret ||
			purpose == ZWP_TEXT_INPUT_V3_CONTENT_PURPOSE_PASSWORD || purpose == ZWP_TEXT_INPUT_V3_CONTENT_PURPOSE_PIN ||
			state->surrounding.cursor != state->surrounding.anchor) {
		return false;
	}
	*text = state->surrounding.text ? state->surrounding.text : ""; /* Qt says nothing about an empty field */
	size_t all = strlen(*text);
	*len = state->surrounding.cursor < all ? state->surrounding.cursor : all;
	return true;
}

/* Tell whoever asked for it. The same thing is not said twice, for fields report every move of the cursor's picture. */
static void update_words(struct server *s) {
	if (!ipc_wants_words(s)) {
		return;
	}
	struct wlr_text_input_v3 *input = focused_field(s);
	const char *text = NULL;
	size_t len = 0;
	bool open = input && text_before(input, &text, &len);
	/* A sentence is enough. Whole characters only. */
	size_t from = open && len > 160 ? len - 160 : 0;
	while (from < len && (text[from] & 0xC0) == 0x80) {
		from++;
	}
	char before[164] = "";
	memcpy(before, open ? text + from : "", len - from);
	/* A letter follows, so this is the middle of a word. */
	unsigned char next = open ? text[len] : 0;
	bool inside = next >= 0x80 || (unsigned char)((next | 32) - 'a') < 26 || (next >= '0' && next <= '9');
	uint32_t hint = input ? input->current.content_type.hint : 0, purpose = input ? input->current.content_type.purpose : 0;
	if (open == s->words.open && inside == s->words.inside && hint == s->words.hint && purpose == s->words.purpose &&
			(from > 0) == s->words.cut && strcmp(before, s->words.before) == 0) {
		return;
	}
	s->words.open = open;
	s->words.inside = inside;
	s->words.cut = from > 0;
	s->words.hint = hint;
	s->words.purpose = purpose;
	strcpy(s->words.before, before);
	ipc_words(s);
}

void typing_words_wanted(struct server *s) {
	s->words.hint = UINT32_MAX; /* whoever is new has heard nothing yet */
	update_words(s);
}

/* Put word in the place of its beginning, which must still be what stands before the cursor. */
bool typing_complete(struct server *s, const char *start, const char *word) {
	struct wlr_text_input_v3 *input = focused_field(s);
	const char *text;
	size_t len, n = strlen(start);
	if (s->locked || !input || !text_before(input, &text, &len) || n > len || memcmp(text + len - n, start, n) != 0) {
		return false;
	}
	char with_space[128];
	if (snprintf(with_space, sizeof(with_space), "%s ", word) >= (int)sizeof(with_space)) {
		return false;
	}
	wlr_text_input_v3_send_delete_surrounding_text(input, n, 0);
	wlr_text_input_v3_send_commit_string(input, with_space);
	wlr_text_input_v3_send_done(input);
	return true;
}

static void update_typing(struct server *s) {
	bool typing = focused_field(s) != NULL;
	if (typing != s->typing) {
		s->typing = typing;
		ipc_event(s, "typing", typing ? "on" : "off");
	}
	update_words(s);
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

void typing_init(struct server *s) {
	s->text_inputs = wlr_text_input_manager_v3_create(s->display);
	s->typing_timer = wl_event_loop_add_timer(wl_display_get_event_loop(s->display), tapped_while_typing, s);
	s->new_text_input.notify = new_text_input;
	wl_signal_add(&s->text_inputs->events.new_text_input, &s->new_text_input);
	s->keyboard_focus.notify = on_keyboard_focus;
	wl_signal_add(&s->seat->keyboard_state.events.focus_change, &s->keyboard_focus);
}
