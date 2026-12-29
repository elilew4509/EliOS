/* SPDX-License-Identifier: GPL-2.0-or-later
 * Something as large as the screen moves up with a finger, and by itself when that lets go. Only its place changes, so
 * nobody draws anything anew. By the clock, not by pictures: a slow moment costs pictures, not time. */
#include "server.h"

#define SLIDE_MS 240

static int end(void *data) {
	struct slide *l = data;
	l->start = 0;
	l->at = l->to;
	l->moved(l->server);
	l->done(l->server);
	return 0;
}

void slide_init(struct slide *l, struct server *s, void (*moved)(struct server *), void (*done)(struct server *)) {
	*l = (struct slide){.server = s, .moved = moved, .done = done};
	l->timer = wl_event_loop_add_timer(wl_display_get_event_loop(s->display), end, l);
}

/* At once, also out of a movement. */
void slide_put(struct slide *l, int at) {
	l->start = 0;
	wl_event_source_timer_update(l->timer, 0);
	l->at = at;
	l->moved(l->server);
}

void slide_to(struct slide *l, int to) {
	if (!l->server->output || l->server->blanked) {
		slide_put(l, to);
		l->done(l->server);
		return;
	}
	l->from = l->at;
	l->to = to;
	l->start = now_ms() | 1;
	wl_event_source_timer_update(l->timer, SLIDE_MS); /* the end comes with or without pictures */
	wlr_output_schedule_frame(l->server->output);
}

/* Before each picture. */
void slide_frame(struct slide *l) {
	if (!l->start) {
		return;
	}
	double left = 1 - (double)(now_ms() - l->start) / SLIDE_MS;
	left = left < 0 ? 0 : left > 1 ? 1 : left;
	l->at = l->to + (l->from - l->to) * left * left * left;
	l->moved(l->server);
	wlr_output_schedule_frame(l->server->output);
}
