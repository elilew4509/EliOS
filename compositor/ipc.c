/* SPDX-License-Identifier: GPL-2.0-or-later
 * The control socket between the compositor and the shell.
 *
 * $XDG_RUNTIME_DIR/elios-DISPLAY.sock, for the session's user only. Commands are lines of plain
 * words; events are lines of JSON. See docs/compositor-protocol.md. */
#define _GNU_SOURCE
#include "server.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#define MAX_PENDING (256 * 1024)

struct client {
	struct wl_list link;
	struct server *server;
	int fd;
	struct wl_event_source *source;
	char in[512];
	size_t in_len;
	char *out; /* not yet written */
	size_t out_len;
	bool awake;   /* it wants the screen to stay on, until it says otherwise or goes */
	bool blanker; /* it switched the screen off, so its end switches it on */
	bool words;   /* it wants to know what stands before the cursor */
	bool gone;    /* nothing more is said to it; on_client() frees it */
};

/* Only from on_client(), when nothing else can still be looking at it. */
static void client_close(struct client *c) {
	c->gone = true;
	wl_list_remove(&c->link);
	wl_event_source_remove(c->source);
	close(c->fd);
	if (c->blanker) {
		set_blank(c->server, false);
	}
	free(c->out);
	free(c);
}

/* Its own command may be what is being answered, so it is not freed here: the closed socket calls on_client(). */
static void client_drop(struct client *c) {
	c->gone = true;
	shutdown(c->fd, SHUT_RDWR);
}

/* Never blocks: a hung shell must not stop the screen. */
static void client_send(struct client *c, const char *data, size_t len) {
	if (c->gone) {
		return;
	}
	if (c->out_len == 0) {
		ssize_t n = send(c->fd, data, len, MSG_NOSIGNAL | MSG_DONTWAIT);
		if (n < 0 && errno != EAGAIN && errno != EINTR) {
			client_drop(c);
			return;
		}
		n = n < 0 ? 0 : n;
		data += n;
		len -= n;
	}
	if (len == 0) {
		return;
	}
	char *out = c->out_len + len <= MAX_PENDING ? realloc(c->out, c->out_len + len) : NULL;
	if (!out) {
		client_drop(c);
		return;
	}
	memcpy(out + c->out_len, data, len);
	c->out = out;
	c->out_len += len;
	wl_event_source_fd_update(c->source, WL_EVENT_READABLE | WL_EVENT_WRITABLE);
}

static void broadcast(struct server *s, const char *data, size_t len) {
	struct client *c;
	wl_list_for_each(c, &s->ipc_clients, link) {
		client_send(c, data, len);
	}
}

/* The length of the UTF-8 character at p, 0 if there is none: apps can call themselves anything. */
static int character(const unsigned char *p) {
	int n = *p < 0x80 ? 1 : *p >= 0xc2 && *p < 0xe0 ? 2 : *p >= 0xe0 && *p < 0xf0 ? 3 : *p >= 0xf0 && *p < 0xf5 ? 4 : 0;
	for (int i = 1; i < n; i++) {
		if ((p[i] & 0xc0) != 0x80) {
			return 0;
		}
	}
	bool wrong = (*p == 0xe0 && p[1] < 0xa0) || (*p == 0xed && p[1] > 0x9f) || (*p == 0xf0 && p[1] < 0x90) || (*p == 0xf4 && p[1] > 0x8f);
	return wrong ? 0 : n;
}

static void put_string(FILE *f, const char *text) {
	fputc('"', f);
	for (const unsigned char *p = (const unsigned char *)(text ? text : ""); *p; p++) {
		int n = character(p);
		if (n != 1) {
			fwrite(n ? (const char *)p : "?", 1, n ? n : 1, f);
			p += n ? n - 1 : 0;
		} else if (*p == '"' || *p == '\\') {
			fprintf(f, "\\%c", *p);
		} else if (*p < 0x20) {
			fprintf(f, "\\u%04x", *p);
		} else {
			fputc(*p, f);
		}
	}
	fputc('"', f);
}

void ipc_event(struct server *s, const char *event, const char *value) {
	char line[128];
	int n = value ? snprintf(line, sizeof(line), "{\"event\":\"%s\",\"value\":\"%s\"}\n", event, value)
		: snprintf(line, sizeof(line), "{\"event\":\"%s\"}\n", event);
	broadcast(s, line, n);
}

void ipc_text(struct server *s, const char *event, const char *value) {
	char *text = NULL;
	size_t len;
	FILE *f = open_memstream(&text, &len);
	if (!f) {
		return;
	}
	fprintf(f, "{\"event\":\"%s\",\"value\":", event);
	put_string(f, value);
	fputs("}\n", f);
	fclose(f);
	broadcast(s, text, len);
	free(text);
}

bool ipc_wants_words(struct server *s) {
	struct client *c;
	wl_list_for_each(c, &s->ipc_clients, link) {
		if (c->words) {
			return true;
		}
	}
	return false;
}

void ipc_words(struct server *s) {
	char *text = NULL;
	size_t len;
	FILE *f = open_memstream(&text, &len);
	if (!f) {
		return;
	}
	fprintf(f, "{\"event\":\"words\",\"open\":%s,\"inside\":%s,\"cut\":%s,\"hint\":%u,\"purpose\":%u,\"before\":",
		s->words.open ? "true" : "false", s->words.inside ? "true" : "false", s->words.cut ? "true" : "false",
		s->words.hint, s->words.purpose);
	put_string(f, s->words.before);
	fputs("}\n", f);
	fclose(f);
	struct client *c;
	wl_list_for_each(c, &s->ipc_clients, link) {
		if (c->words) {
			client_send(c, text, len);
		}
	}
	explicit_bzero(text, len);
	free(text);
}

static char *apps_json(struct server *s, size_t *len) {
	char *text = NULL;
	FILE *f = open_memstream(&text, len);
	if (!f) {
		return NULL;
	}
	fprintf(f, "{\"event\":\"apps\",\"active\":%u,\"beside\":%u,\"apps\":[", s->active ? s->active->id : 0,
		app_partner(s->active) ? app_partner(s->active)->id : 0);
	const char *separator = "";
	struct app *app;
	wl_list_for_each(app, &s->apps, link) {
		if (!app->mapped || app->toplevel->parent) {
			continue;
		}
		fprintf(f, "%s{\"id\":%u,\"pid\":%d,\"app_id\":", separator, app->id, (int)app->pid);
		put_string(f, app->toplevel->app_id);
		fputs(",\"title\":", f);
		put_string(f, app->toplevel->title);
		fputs(",\"thumbnail\":", f);
		put_string(f, app->thumbnail);
		fputc('}', f);
		separator = ",";
	}
	fputs("]}\n", f);
	fclose(f);
	return text;
}

void ipc_apps(struct server *s) {
	if (wl_list_empty(&s->ipc_clients)) {
		return;
	}
	size_t len;
	char *text = apps_json(s, &len);
	if (text) {
		broadcast(s, text, len);
		free(text);
	}
}

bool ipc_awake(struct server *s) {
	struct client *c;
	wl_list_for_each(c, &s->ipc_clients, link) {
		if (c->awake) {
			return true;
		}
	}
	return false;
}

static bool parse_on(const char *word, bool *on) {
	*on = word && strcmp(word, "on") == 0;
	return *on || (word && strcmp(word, "off") == 0);
}

/* "touch down|move|up ID X Y", for tests: runs through the same path as a real finger. */
static bool test_touch(struct server *s, char **save) {
	const char *kind = strtok_r(NULL, " ", save);
	int id;
	double x = 0, y = 0;
	int n = sscanf(*save ? *save : "", "%d %lf %lf", &id, &x, &y);
	if (!kind || n < 1) {
		return false;
	}
	uint32_t t = now_ms();
	if (strcmp(kind, "up") == 0) {
		input_touch_up(s, id, t);
	} else if (n == 3 && strcmp(kind, "down") == 0) {
		input_touch_down(s, id, t, x, y);
	} else if (n == 3 && strcmp(kind, "move") == 0) {
		input_touch_motion(s, id, t, x, y);
	} else {
		return false;
	}
	wlr_seat_touch_notify_frame(s->seat);
	return true;
}

static void run_command(struct client *c, char *line) {
	struct server *s = c->server;
	char *save = NULL;
	const char *command = strtok_r(line, " ", &save);
	bool ok = false, on;
	if (!command) {
		return;
	}
	if (strcmp(command, "key") == 0 && s->test_input && save && *save) {
		ipc_event(s, "key", save); /* for tests: a button on the case */
		return;
	}
	if (strcmp(command, "unlock") == 0) {
		ok = save && *save && unlock(s, save); /* no word after it: save is NULL */
		if (save) {
			explicit_bzero(save, strlen(save));
		}
	} else if (strcmp(command, "keyboard") == 0) {
		ok = s->test_input && save && input_test_keyboard(s, save);
	} else if (strcmp(command, "touch") == 0) {
		ok = s->test_input && test_touch(s, &save);
	} else {
		const char *a = strtok_r(NULL, " ", &save), *b = strtok_r(NULL, " ", &save);
		struct app *app = a ? app_by_id(s, strtoul(a, NULL, 10)) : NULL;
		enum gesture_action action;
		enum wl_output_transform transform;
		if (strcmp(command, "lock") == 0) {
			ok = lock(s, false);
		} else if (strcmp(command, "cover") == 0) {
			ok = lock(s, true);
		} else if (strcmp(command, "open") == 0) {
			ok = lock_open(s);
		} else if (strcmp(command, "lift") == 0 && a) {
			ok = lock_lift(s, atoi(a));
		} else if (strcmp(command, "home") == 0) {
			app_show(s, NULL);
			ok = true;
		} else if (strcmp(command, "show") == 0 && app && app->mapped) {
			app_show(s, app);
			ok = true;
		} else if (strcmp(command, "beside") == 0 && app && app->mapped) {
			ok = app_beside(s, app);
		} else if (strcmp(command, "alone") == 0 && app && app->mapped) {
			app_alone(s, app);
			ok = true;
		} else if (strcmp(command, "divider") == 0 && a && b) {
			divider_colors(s, strtoul(a, NULL, 16), strtoul(b, NULL, 16));
			ok = true;
		} else if (strcmp(command, "close") == 0 && app) {
			wlr_xdg_toplevel_send_close(app->toplevel);
			ok = true;
		} else if (strcmp(command, "kill") == 0 && app && app->pid > 0 && app->pid != getpid()) {
			ok = kill(app->pid, SIGKILL) == 0;
		} else if (strcmp(command, "action") == 0 && a && gesture_action_parse(a, &action)) {
			input_action(s, action);
			ok = true;
		} else if (strcmp(command, "rotate") == 0 && a && parse_transform(a, &transform)) {
			ok = set_transform(s, transform);
		} else if (strcmp(command, "blank") == 0 && parse_on(a, &on)) {
			set_blank(s, on);
			c->blanker = on;
			ok = true;
		} else if (strcmp(command, "awake") == 0 && parse_on(a, &on)) {
			c->awake = on;
			ok = true;
		} else if (strcmp(command, "words") == 0 && parse_on(a, &on)) {
			c->words = on;
			if (on) {
				typing_words_wanted(s);
			}
			ok = true;
		} else if (strcmp(command, "complete") == 0 && a && b) {
			ok = typing_complete(s, a, b);
		} else if (strcmp(command, "layout") == 0 && a && b) {
			const char *options = strtok_r(NULL, " ", &save);
			ok = input_set_layout(s, a, strcmp(b, "-") == 0 ? NULL : b, options);
		} else if (strcmp(command, "idle") == 0 && a) {
			int seconds = atoi(a);
			ok = seconds >= 0 && seconds <= 24 * 3600;
			if (ok) {
				set_idle_seconds(s, seconds);
			}
		} else if (strcmp(command, "gesture") == 0 && a && b) {
			ok = gesture_set_option(&s->gesture.config, a, b);
		} else if (strcmp(command, "stats") == 0) {
			char text[200];
			int n = snprintf(text, sizeof(text),
				"{\"event\":\"stats\",\"frames\":%u,\"ms\":%.3f,\"max_ms\":%.3f,\"started\":%.2f}\n",
				s->frames, s->frame_ms, s->frame_ms_max, s->started);
			s->frames = 0;
			s->frame_ms = s->frame_ms_max = 0;
			client_send(c, text, n);
			ok = true;
		}
	}
	if (!ok) {
		client_send(c, "{\"event\":\"error\"}\n", 18);
	}
}

static int on_client(int fd, uint32_t mask, void *data) {
	struct client *c = data;
	(void)fd;
	if (mask & WL_EVENT_WRITABLE && c->out_len) {
		ssize_t n = send(c->fd, c->out, c->out_len, MSG_NOSIGNAL | MSG_DONTWAIT);
		if (n > 0) {
			memmove(c->out, c->out + n, c->out_len - n);
			c->out_len -= n;
		}
		if (c->out_len == 0) {
			wl_event_source_fd_update(c->source, WL_EVENT_READABLE);
		}
	}
	if (mask & WL_EVENT_READABLE) {
		ssize_t n = recv(c->fd, c->in + c->in_len, sizeof(c->in) - c->in_len, MSG_DONTWAIT);
		if (n == 0 || (n < 0 && errno != EAGAIN && errno != EINTR)) {
			client_close(c);
			return 0;
		}
		c->in_len += n > 0 ? n : 0;
		char *end;
		while ((end = memchr(c->in, '\n', c->in_len))) { /* also of one that has hung up: its last words count */
			char line[sizeof(c->in)];
			size_t len = end - c->in;
			memcpy(line, c->in, len);
			line[len] = 0;
			c->in_len -= len + 1;
			memmove(c->in, end + 1, c->in_len);
			explicit_bzero(c->in + c->in_len, len + 1); /* it may have been a PIN */
			run_command(c, line);
		}
		if (c->in_len == sizeof(c->in)) {
			client_close(c); /* no command is that long */
			return 0;
		}
	}
	if (c->gone || mask & (WL_EVENT_HANGUP | WL_EVENT_ERROR)) {
		client_close(c);
	}
	return 0;
}

static int on_connect(int fd, uint32_t mask, void *data) {
	struct server *s = data;
	(void)mask;
	int cfd = accept4(fd, NULL, NULL, SOCK_CLOEXEC | SOCK_NONBLOCK);
	struct client *c = cfd >= 0 ? calloc(1, sizeof(*c)) : NULL;
	if (!c) {
		if (cfd >= 0) {
			close(cfd);
		}
		return 0;
	}
	c->server = s;
	c->fd = cfd;
	c->source = wl_event_loop_add_fd(wl_display_get_event_loop(s->display), cfd,
		WL_EVENT_READABLE, on_client, c);
	wl_list_insert(&s->ipc_clients, &c->link);
	size_t len;
	char *text = apps_json(s, &len);
	if (text) {
		client_send(c, text, len);
		free(text);
		if (s->letters) {
			static const char letters[] = "{\"event\":\"keyboard\",\"value\":\"on\"}\n";
			client_send(c, letters, sizeof(letters) - 1);
		}
		if (s->locked) {
			char locked[48];
			client_send(c, locked, snprintf(locked, sizeof(locked), "{\"event\":\"locked\",\"value\":\"%s\"}\n", lock_state(s)));
		}
	}
	return 0;
}

bool ipc_init(struct server *s, const char *display) {
	wl_list_init(&s->ipc_clients);
	struct sockaddr_un address = {.sun_family = AF_UNIX};
	int n = snprintf(address.sun_path, sizeof(address.sun_path), "%s/elios-%s.sock",
		getenv("XDG_RUNTIME_DIR"), display);
	if (n < 0 || n >= (int)sizeof(address.sun_path)) {
		return false;
	}
	s->ipc_fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
	/* We hold the Wayland socket of this name, so a leftover file is from a dead compositor. */
	unlink(address.sun_path);
	mode_t mask = umask(0177);
	bool ok = s->ipc_fd >= 0 &&
		bind(s->ipc_fd, (struct sockaddr *)&address, sizeof(address)) == 0 && listen(s->ipc_fd, 8) == 0;
	umask(mask);
	if (!ok) {
		return false;
	}
	memcpy(s->ipc_path, address.sun_path, sizeof(s->ipc_path));
	setenv("ELIOS_SOCKET", s->ipc_path, true);
	s->ipc_source = wl_event_loop_add_fd(wl_display_get_event_loop(s->display), s->ipc_fd,
		WL_EVENT_READABLE, on_connect, s);
	return true;
}

void ipc_finish(struct server *s) {
	if (s->ipc_path[0]) {
		unlink(s->ipc_path);
	}
}
