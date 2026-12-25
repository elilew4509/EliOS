/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copied text outlives the app it came from. In Wayland the app itself hands it over at every paste, so it would be
 * lost when the app is closed, and on a small tablet apps are closed often. Text only, up to a limit; what an app
 * marks as secret is not kept. */
#define _GNU_SOURCE
#include "server.h"
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <wlr/types/wlr_data_device.h>

#define MOST (1024 * 1024)

/* Shared by the clipboard and the pastes still being written. */
struct text {
	int users;
	size_t len;
	char data[];
};

struct paste {
	struct text *text;
	size_t done;
	struct wl_event_source *source;
};

static struct text *kept;              /* what was copied last, once it is read */
static struct wl_event_source *reader; /* reading it */
static int reader_fd = -1;
static char *in;
static size_t in_len;
static struct wl_event_source *offer_later;

static const char *const types[] = {"text/plain;charset=utf-8", "text/plain", "UTF8_STRING", "TEXT", "STRING"};

static void drop(struct text *text) {
	if (text && --text->users == 0) {
		explicit_bzero(text->data, text->len);
		free(text);
	}
}

static void stop_reading(void) {
	if (reader) {
		wl_event_source_remove(reader);
		close(reader_fd);
	}
	reader = NULL;
	reader_fd = -1;
	free(in);
	in = NULL;
	in_len = 0;
}

void clipboard_forget(void) {
	stop_reading();
	drop(kept);
	kept = NULL;
}

static int on_readable(int fd, uint32_t mask, void *data) {
	(void)mask;
	(void)data;
	char part[16384];
	ssize_t n;
	while ((n = read(fd, part, sizeof(part))) > 0) {
		char *more = in_len + n <= MOST ? realloc(in, in_len + n) : NULL;
		if (!more) {
			stop_reading(); /* too long: it lasts as long as its app */
			return 0;
		}
		in = more;
		memcpy(in + in_len, part, n);
		in_len += n;
	}
	if (n < 0 && (errno == EAGAIN || errno == EINTR)) {
		return 0;
	}
	if (n == 0 && in_len) {
		struct text *text = malloc(sizeof(*text) + in_len);
		if (text) {
			text->users = 1;
			text->len = in_len;
			memcpy(text->data, in, in_len);
			drop(kept);
			kept = text;
		}
	}
	stop_reading();
	return 0;
}

/* ---- handing it out, once the app is gone ---- */

static void end_paste(struct paste *paste, int fd) {
	if (paste->source) {
		wl_event_source_remove(paste->source);
	}
	close(fd);
	drop(paste->text);
	free(paste);
}

static int on_writable(int fd, uint32_t mask, void *data) {
	struct paste *paste = data;
	(void)mask;
	ssize_t n = write(fd, paste->text->data + paste->done, paste->text->len - paste->done);
	if (n < 0 && (errno == EAGAIN || errno == EINTR)) {
		return 0;
	}
	paste->done += n > 0 ? n : 0;
	if (n <= 0 || paste->done == paste->text->len) {
		end_paste(paste, fd);
	}
	return 0;
}

struct own_source {
	struct wlr_data_source base;
	struct wl_event_loop *loop;
	struct text *text;
};

static void own_send(struct wlr_data_source *base, const char *type, int32_t fd) {
	struct own_source *own = wl_container_of(base, own, base);
	(void)type;
	struct paste *paste = calloc(1, sizeof(*paste));
	if (!paste) {
		close(fd);
		return;
	}
	paste->text = own->text;
	paste->text->users++;
	fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
	paste->source = wl_event_loop_add_fd(own->loop, fd, WL_EVENT_WRITABLE, on_writable, paste);
	if (!paste->source) {
		end_paste(paste, fd);
	}
}

static void own_destroy(struct wlr_data_source *base) {
	struct own_source *own = wl_container_of(base, own, base);
	drop(own->text);
	free(own);
}

static const struct wlr_data_source_impl own_impl = {.send = own_send, .destroy = own_destroy};

static void offer(void *data) {
	struct server *s = data;
	offer_later = NULL;
	if (s->seat->selection_source || !kept) {
		return;
	}
	struct own_source *own = calloc(1, sizeof(*own));
	if (!own) {
		return;
	}
	wlr_data_source_init(&own->base, &own_impl);
	own->loop = wl_display_get_event_loop(s->display);
	own->text = kept;
	own->text->users++;
	for (size_t i = 0; i < sizeof(types) / sizeof(*types); i++) {
		char **slot = wl_array_add(&own->base.mime_types, sizeof(*slot));
		if (slot) {
			*slot = strdup(types[i]);
		}
	}
	wlr_seat_set_selection(s->seat, &own->base, wl_display_next_serial(s->display));
}

static void on_selection(struct wl_listener *listener, void *data) {
	struct server *s = wl_container_of(listener, s, set_selection);
	(void)data;
	struct wlr_data_source *source = s->seat->selection_source;
	if (!source) {
		if (!offer_later) { /* not from within the signal */
			offer_later = wl_event_loop_add_idle(wl_display_get_event_loop(s->display), offer, s);
		}
		return;
	}
	if (source->impl == &own_impl) {
		return;
	}
	clipboard_forget();
	const char *best = NULL;
	char **type;
	wl_array_for_each(type, &source->mime_types) {
		if (strcmp(*type, "x-kde-passwordManagerHint") == 0) {
			return;
		}
		for (size_t i = 0; i < 3; i++) {
			if (strcmp(*type, types[i]) == 0 && (!best || i == 0)) {
				best = types[i];
			}
		}
	}
	int ends[2];
	if (!best || pipe2(ends, O_CLOEXEC) != 0) {
		return;
	}
	fcntl(ends[0], F_SETFL, O_NONBLOCK);
	reader_fd = ends[0];
	reader = wl_event_loop_add_fd(wl_display_get_event_loop(s->display), ends[0], WL_EVENT_READABLE, on_readable, s);
	if (!reader) {
		close(ends[0]);
		close(ends[1]);
		return;
	}
	wlr_data_source_send(source, best, ends[1]); /* closes it */
}

void clipboard_init(struct server *s) {
	s->set_selection.notify = on_selection;
	wl_signal_add(&s->seat->events.set_selection, &s->set_selection);
}
