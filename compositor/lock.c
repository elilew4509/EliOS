/* SPDX-License-Identifier: GPL-2.0-or-later
 * The screen lock.
 *
 * It belongs to the compositor so that nothing else can open it by crashing: while locked, everything but the
 * shell's lock screen is covered and gets no input, and only a right PIN, checked by a program that the session
 * starts us with (--pin-command, as root), ends it. With a PIN set, a new session begins locked.
 *
 * Without a PIN the screen can be covered: the same, but whoever asks may open it. It keeps pockets out, not people.
 * Whether there is a PIN is looked up here each time, so that this never becomes a way around one.
 *
 * It opens by sliding up. Only its place changes then: the shell draws nothing. Until it is gone all stays locked. */
#include "server.h"
#include <ctype.h>
#include <fcntl.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

bool lock_possible(struct server *s) {
	return s->pin_file && s->pin_command && access(s->pin_file, F_OK) == 0;
}

static void moved(struct server *s) {
	wlr_scene_node_set_position(&s->lock_tree->node, 0, -s->lock_slide.at);
}

static void set_locked(struct server *s, bool locked) {
	s->opening = false;
	slide_put(&s->lock_slide, 0);
	s->locked = locked;
	apps_locked(s);
	if (locked) {
		input_cancel(s); /* fingers that are down belong to the app behind the lock */
	}
	wlr_scene_node_set_enabled(&s->lock_tree->node, locked);
	app_focus(s);
	ipc_event(s, "locked", lock_state(s));
}

static void slid(struct server *s) {
	if (s->opening) {
		s->covered = false;
		set_locked(s, false);
	}
}

static void open_up(struct server *s) {
	s->opening = true;
	slide_to(&s->lock_slide, s->lock_cover->height);
}

bool lock_lift(struct server *s, int points) {
	if (!s->locked || !s->covered || s->opening) {
		return false;
	}
	if (lock_possible(s)) {
		lock(s, false); /* down with it */
		return false;
	}
	if (points > 0) {
		slide_put(&s->lock_slide, points < s->lock_cover->height ? points : s->lock_cover->height);
	} else if (s->lock_slide.at > 0) {
		slide_to(&s->lock_slide, 0);
	}
	return true;
}

/* The picture was turned: what was on its way has another way now. */
void lock_resized(struct server *s) {
	slide_put(&s->lock_slide, 0);
	slid(s);
}

const char *lock_state(struct server *s) {
	return !s->locked ? "off" : s->covered ? "swipe" : "on";
}

bool lock(struct server *s, bool without_pin) {
	slid(s); /* if it was on its way, it was open already */
	bool pin = lock_possible(s);
	if (!s->locked && (pin || without_pin)) {
		s->covered = !pin;
		set_locked(s, true);
	} else if (s->covered && pin) { /* one was set meanwhile */
		s->covered = false;
		slide_put(&s->lock_slide, 0);
		ipc_event(s, "locked", lock_state(s));
	}
	return s->locked;
}

bool lock_open(struct server *s) {
	if (!s->locked || !s->covered) {
		return false;
	}
	if (lock_possible(s)) {
		lock(s, false);
		return false;
	}
	if (!s->opening) {
		open_up(s);
	}
	return true;
}

/* Ask the PIN program. The answer comes when it ends: lock_child(). */
bool unlock(struct server *s, const char *pin) {
	int in[2], out[2];
	if (!s->locked || s->opening || s->pin_pid > 0 || strspn(pin, "0123456789") != strlen(pin)) {
		return false;
	}
	if (pipe2(in, O_CLOEXEC) != 0) {
		return false;
	}
	if (pipe2(out, O_CLOEXEC) != 0) {
		close(in[0]);
		close(in[1]);
		return false;
	}
	s->pin_pid = fork();
	if (s->pin_pid == 0) {
		sigset_t none;
		sigemptyset(&none);
		sigprocmask(SIG_SETMASK, &none, NULL);
		dup2(in[0], 0);
		dup2(out[1], 1);
		execl("/bin/sh", "sh", "-c", s->pin_command, (void *)NULL);
		_exit(127);
	}
	close(in[0]);
	close(out[1]);
	bool ok = s->pin_pid > 0;
	if (ok) { /* far less than a pipe holds, so this cannot block */
		ok = write(in[1], pin, strlen(pin)) >= 0 && write(in[1], "\n", 1) == 1;
		s->pin_answer = out[0];
	} else {
		s->pin_pid = 0;
		close(out[0]);
	}
	close(in[1]);
	return ok;
}

/* True if the ended child was the PIN program. Its exit status decides; its text is only for the user. */
bool lock_child(struct server *s, pid_t pid, bool success) {
	if (pid != s->pin_pid || pid <= 0) {
		return false;
	}
	s->pin_pid = 0;
	char text[32];
	fcntl(s->pin_answer, F_SETFL, O_NONBLOCK);
	ssize_t n = read(s->pin_answer, text, sizeof(text) - 1);
	close(s->pin_answer);
	text[n > 0 ? n : 0] = 0;
	for (char *p = text; *p; p++) {
		if (!isalnum((unsigned char)*p) && *p != ' ') {
			*p = 0;
			break;
		}
	}
	if (success) {
		open_up(s);
	} else {
		ipc_event(s, "unlock", *text ? text : "failed");
	}
	return true;
}

void lock_init(struct server *s) {
	s->lock_tree = wlr_scene_tree_create(&s->scene->tree);
	s->lock_cover = wlr_scene_rect_create(s->lock_tree, 0, 0, (float[]){0, 0, 0, 1});
	slide_init(&s->lock_slide, s, moved, slid);
	s->locked = lock_possible(s);
	wlr_scene_node_set_enabled(&s->lock_tree->node, s->locked);
}
