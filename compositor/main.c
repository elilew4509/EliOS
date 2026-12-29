/* SPDX-License-Identifier: GPL-2.0-or-later
 * elios-compositor: the EliOS tablet compositor.
 *
 * One screen, one app at a time, touch first. Apps always fill the space the shell and the
 * on-screen keyboard leave them; the home screen is what shows when no app does. The shell is a
 * separate program (layer-shell surfaces plus the control socket in ipc.c), so it can crash or
 * be restarted without taking the apps down. See docs/architecture.md. */
#include "server.h"
#include <getopt.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <wlr/types/wlr_compositor.h>
#include <wlr/types/wlr_data_device.h>
#include <wlr/types/wlr_ext_data_control_v1.h>
#include <wlr/types/wlr_fractional_scale_v1.h>
#include <wlr/types/wlr_presentation_time.h>
#include <wlr/types/wlr_primary_selection.h>
#include <wlr/types/wlr_primary_selection_v1.h>
#include <wlr/types/wlr_screencopy_v1.h>
#include <wlr/types/wlr_single_pixel_buffer_v1.h>
#include <wlr/types/wlr_subcompositor.h>
#include <wlr/types/wlr_viewporter.h>
#include <wlr/types/wlr_xdg_output_v1.h>

uint32_t now_ms(void) {
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (uint32_t)(t.tv_sec * 1000 + t.tv_nsec / 1000000);
}

/* ---- output ---- */

static void output_frame(struct wl_listener *listener, void *data) {
	struct server *s = wl_container_of(listener, s, output_frame);
	(void)data;
	struct timespec a, b;
	slide_frame(&s->lock_slide);
	slide_frame(&s->app_slide);
	bool draws = wlr_scene_output_needs_frame(s->scene_output);
	clock_gettime(CLOCK_MONOTONIC, &a);
	bool ok = wlr_scene_output_commit(s->scene_output, NULL);
	clock_gettime(CLOCK_MONOTONIC, &b);
	if (draws && ok) {
		double ms = (b.tv_sec - a.tv_sec) * 1e3 + (b.tv_nsec - a.tv_nsec) / 1e6;
		s->frames++;
		s->frame_ms += ms;
		s->frame_ms_max = ms > s->frame_ms_max ? ms : s->frame_ms_max;
	}
	wlr_scene_output_send_frame_done(s->scene_output, &b);
}

static void output_changed(struct server *s) {
	int w, h;
	wlr_output_effective_resolution(s->output, &w, &h);
	gesture_cancel(&s->gesture);
	gesture_init(&s->gesture, w, h);
	wlr_scene_rect_set_size(s->backdrop, w, h);
	wlr_scene_rect_set_size(s->blank, w, h);
	wlr_scene_rect_set_size(s->lock_cover, w, h);
	lock_resized(s);
	app_lift(s, -1);
	arrange(s);
}

static void output_request_state(struct wl_listener *listener, void *data) {
	struct server *s = wl_container_of(listener, s, output_request_state);
	struct wlr_output_event_request_state *event = data;
	wlr_output_commit_state(s->output, event->state);
	output_changed(s);
}

static void output_destroy(struct wl_listener *listener, void *data) {
	struct server *s = wl_container_of(listener, s, output_destroy);
	(void)data;
	wl_list_remove(&s->output_frame.link);
	wl_list_remove(&s->output_request_state.link);
	wl_list_remove(&s->output_destroy.link);
	s->output = NULL;
	s->scene_output = NULL;
	wl_display_terminate(s->display);
}

bool set_transform(struct server *s, enum wl_output_transform transform) {
	if (!s->output) {
		return false;
	}
	struct wlr_output_state state;
	wlr_output_state_init(&state);
	wlr_output_state_set_transform(&state, transform);
	bool ok = wlr_output_commit_state(s->output, &state);
	wlr_output_state_finish(&state);
	if (ok) {
		output_changed(s);
	}
	return ok;
}

static void new_output(struct wl_listener *listener, void *data) {
	struct server *s = wl_container_of(listener, s, new_output);
	struct wlr_output *output = data;
	if (s->output) {
		wlr_log(WLR_INFO, "ignoring second output %s", output->name);
		return;
	}
	wlr_output_init_render(output, s->allocator, s->renderer);
	struct wlr_output_state state;
	wlr_output_state_init(&state);
	wlr_output_state_set_enabled(&state, true);
	wlr_output_state_set_scale(&state, s->scale);
	wlr_output_state_set_transform(&state, s->transform);
	struct wlr_output_mode *mode = wlr_output_preferred_mode(output);
	if (mode) {
		wlr_output_state_set_mode(&state, mode);
	} else if (s->width > 0) {
		wlr_output_state_set_custom_mode(&state, s->width, s->height, 0);
	}
	bool ok = wlr_output_commit_state(output, &state);
	wlr_output_state_finish(&state);
	if (!ok) {
		wlr_log(WLR_ERROR, "cannot switch on output %s", output->name);
		return;
	}
	s->output = output;
	s->output_frame.notify = output_frame;
	wl_signal_add(&output->events.frame, &s->output_frame);
	s->output_request_state.notify = output_request_state;
	wl_signal_add(&output->events.request_state, &s->output_request_state);
	s->output_destroy.notify = output_destroy;
	wl_signal_add(&output->events.destroy, &s->output_destroy);
	struct wlr_output_layout_output *lo = wlr_output_layout_add(s->layout, output, 0, 0);
	s->scene_output = wlr_scene_output_create(s->scene, output);
	wlr_scene_output_layout_add_output(s->scene_layout, lo, s->scene_output);
	input_map_devices(s);
	output_changed(s);
}

/* ---- idle and blank screen ---- */

/* Does this program show a video? Then it holds an idle inhibitor. */
bool shows_video(struct server *s, struct wl_client *client) {
	struct wlr_idle_inhibitor_v1 *inhibitor;
	wl_list_for_each(inhibitor, &s->inhibitors->inhibitors, link) {
		if (wl_resource_get_client(inhibitor->resource) == client) {
			return true;
		}
	}
	return false;
}

struct video {
	struct server *server;
	struct wl_listener destroy;
};

static void look_again(void *data) {
	apps_detail(data);
}

static void on_video_end(struct wl_listener *listener, void *data) {
	struct video *video = wl_container_of(listener, video, destroy);
	(void)data;
	/* It is still in the list. */
	wl_event_loop_add_idle(wl_display_get_event_loop(video->server->display), look_again, video->server);
	wl_list_remove(&video->destroy.link);
	free(video);
}

static void on_video(struct wl_listener *listener, void *data) {
	struct server *s = wl_container_of(listener, s, new_inhibitor);
	struct wlr_idle_inhibitor_v1 *inhibitor = data;
	struct video *video = calloc(1, sizeof(*video));
	if (video) {
		video->server = s;
		video->destroy.notify = on_video_end;
		wl_signal_add(&inhibitor->events.destroy, &video->destroy);
	}
	apps_detail(s);
}

/* A video on screen, or an EliOS app that asked over the control socket, keeps the screen on. */
static bool kept_awake(struct server *s) {
	if (ipc_awake(s)) {
		return true;
	}
	struct app *shown[2] = {s->active, app_partner(s->active)};
	for (int i = 0; i < 2 && !s->locked; i++) {
		if (shown[i] && shown[i]->mapped && shows_video(s, wl_resource_get_client(shown[i]->toplevel->resource))) {
			return true;
		}
	}
	return false;
}

static int on_idle(void *data) {
	struct server *s = data;
	if (!s->is_idle && !s->blanked && kept_awake(s)) {
		wl_event_source_timer_update(s->idle_timer, s->idle_ms); /* ask again later */
	} else if (!s->is_idle) {
		s->is_idle = true;
		ipc_event(s, "idle", NULL);
	}
	return 0;
}

void set_idle_seconds(struct server *s, int seconds) {
	s->idle_ms = seconds * 1000;
	wl_event_source_timer_update(s->idle_timer, s->idle_ms);
}

/* Any input. Returns true if the input only woke the screen and must not reach an app. */
bool activity(struct server *s) {
	if (s->idle_ms) {
		wl_event_source_timer_update(s->idle_timer, s->idle_ms);
	}
	s->is_idle = false;
	if (s->blanked) {
		set_blank(s, false);
		ipc_event(s, "wake", NULL);
		return true;
	}
	return false;
}

void set_blank(struct server *s, bool blank) {
	s->blanked = blank;
	wlr_scene_node_set_enabled(&s->blank->node, blank);
}

/* ---- the shell process ---- */

static int start_shell(void *data) {
	struct server *s = data;
	if (!s->shell_command || s->shell_pid > 0) {
		return 0;
	}
	s->shell_started = now_ms();
	s->shell_pid = fork();
	if (s->shell_pid == 0) {
		setsid();
		sigset_t none;
		sigemptyset(&none);
		sigprocmask(SIG_SETMASK, &none, NULL);
		execl("/bin/sh", "sh", "-c", s->shell_command, (void *)NULL);
		_exit(127);
	}
	return 0;
}

static int on_child(int signal, void *data) {
	struct server *s = data;
	(void)signal;
	int status;
	/* The shell and the PIN program are our children to manage; others are reaped without a word. */
	for (pid_t pid; (pid = waitpid(-1, &status, WNOHANG)) > 0;) {
		if (lock_child(s, pid, WIFEXITED(status) && WEXITSTATUS(status) == 0) || pid != s->shell_pid) {
			continue;
		}
		s->shell_pid = 0;
		if (s->exit_with_shell) {
			wl_display_terminate(s->display);
			continue;
		}
		/* Restart it: at once after a crash, with growing pauses if it keeps failing. */
		bool ran = now_ms() - s->shell_started > 10000;
		s->shell_delay = ran || !s->shell_delay ? 100 : s->shell_delay * 2;
		s->shell_delay = s->shell_delay > 30000 ? 30000 : s->shell_delay;
		wlr_log(WLR_ERROR, "shell ended (status %d), restarting in %d ms", status, s->shell_delay);
		set_blank(s, false);
		wl_event_source_timer_update(s->shell_timer, s->shell_delay);
	}
	return 0;
}

static int on_terminate(int signal, void *data) {
	(void)signal;
	wl_display_terminate(data);
	return 0;
}

static void usage(FILE *f) {
	fputs("usage: elios-compositor [options]\n"
		"  -s, --shell COMMAND     run COMMAND as the shell and restart it when it ends\n"
		"  -x, --exit-with-shell   end when the shell ends\n"
		"      --pin-file FILE     lock the screen if FILE exists, also at the start\n"
		"      --pin-command CMD   succeeds if the PIN on its standard input is right\n"
		"      --scale N           output scale (default 2)\n"
		"      --transform T       normal, 90, 180 or 270\n"
		"      --size WxH          size of a nested or headless output\n"
		"  -d, --debug             more log messages\n", f);
}

bool parse_transform(const char *name, enum wl_output_transform *transform) {
	const char *const all[] = {"normal", "90", "180", "270"};
	for (int i = 0; i < 4; i++) {
		if (strcmp(name, all[i]) == 0) {
			*transform = i;
			return true;
		}
	}
	return false;
}

int main(int argc, char *argv[]) {
	static struct server server;
	struct server *s = &server;
	enum wlr_log_importance level = WLR_ERROR;
	s->scale = 2;
	enum { OPT_SCALE = 256, OPT_TRANSFORM, OPT_SIZE, OPT_PIN_FILE, OPT_PIN_COMMAND };
	const struct option options[] = {
		{"shell", required_argument, 0, 's'}, {"exit-with-shell", no_argument, 0, 'x'},
		{"scale", required_argument, 0, OPT_SCALE},
		{"transform", required_argument, 0, OPT_TRANSFORM},
		{"size", required_argument, 0, OPT_SIZE},
		{"pin-file", required_argument, 0, OPT_PIN_FILE},
		{"pin-command", required_argument, 0, OPT_PIN_COMMAND},
		{"debug", no_argument, 0, 'd'}, {"help", no_argument, 0, 'h'}, {0}
	};
	for (int c; (c = getopt_long(argc, argv, "s:xdh", options, NULL)) != -1;) {
		bool ok = true;
		switch (c) {
		case 's': s->shell_command = optarg; break;
		case 'x': s->exit_with_shell = true; break;
		case 'd': level = WLR_DEBUG; break;
		case 'h': usage(stdout); return 0;
		case OPT_PIN_FILE: s->pin_file = optarg; break;
		case OPT_PIN_COMMAND: s->pin_command = optarg; break;
		case OPT_SCALE: s->scale = strtof(optarg, NULL); ok = s->scale >= 1 && s->scale <= 4; break;
		case OPT_TRANSFORM: ok = parse_transform(optarg, &s->transform); break;
		case OPT_SIZE: ok = sscanf(optarg, "%dx%d", &s->width, &s->height) == 2
			&& s->width > 0 && s->height > 0; break;
		default: ok = false;
		}
		if (!ok) {
			usage(stderr);
			return 2;
		}
	}
	wlr_log_init(level, NULL);
	if (!getenv("XDG_RUNTIME_DIR")) {
		fputs("elios-compositor: XDG_RUNTIME_DIR is not set\n", stderr);
		return 1;
	}

	s->display = wl_display_create();
	struct wl_event_loop *loop = wl_display_get_event_loop(s->display);
	s->backend = wlr_backend_autocreate(loop, &s->session);
	if (!s->backend || !(s->renderer = wlr_renderer_autocreate(s->backend)) ||
			!(s->allocator = wlr_allocator_autocreate(s->backend, s->renderer))) {
		fputs("elios-compositor: no usable display backend or renderer\n", stderr);
		return 1;
	}
	wlr_renderer_init_wl_display(s->renderer, s->display);
	wlr_compositor_create(s->display, 6, s->renderer);
	wlr_subcompositor_create(s->display);
	wlr_data_device_manager_create(s->display);
	wlr_primary_selection_v1_device_manager_create(s->display);
	wlr_ext_data_control_manager_v1_create(s->display, 1);
	wlr_viewporter_create(s->display);
	wlr_fractional_scale_manager_v1_create(s->display, 1);
	wlr_single_pixel_buffer_manager_v1_create(s->display);
	s->inhibitors = wlr_idle_inhibit_v1_create(s->display);
	s->new_inhibitor.notify = on_video;
	wl_signal_add(&s->inhibitors->events.new_inhibitor, &s->new_inhibitor);
	wlr_presentation_create(s->display, s->backend, 2);
	wlr_screencopy_manager_v1_create(s->display);

	s->layout = wlr_output_layout_create(s->display);
	wlr_xdg_output_manager_v1_create(s->display, s->layout);
	s->scene = wlr_scene_create();
	s->scene_layout = wlr_scene_attach_output_layout(s->scene, s->layout);
	/* Bottom to top. The home screen is a surface in the shell's "bottom" layer. */
	s->backdrop = wlr_scene_rect_create(&s->scene->tree, 0, 0, (float[]){2 / 255.f, 8 / 255.f, 4 / 255.f, 1} /* the dark tube, until the shell draws */);
	s->layers[0] = wlr_scene_tree_create(&s->scene->tree);
	s->layers[1] = wlr_scene_tree_create(&s->scene->tree);
	s->app_tree = wlr_scene_tree_create(&s->scene->tree);
	s->layers[2] = wlr_scene_tree_create(&s->scene->tree);
	s->layers[3] = wlr_scene_tree_create(&s->scene->tree);
	lock_init(s);
	s->blank = wlr_scene_rect_create(&s->scene->tree, 0, 0, (float[]){0, 0, 0, 1});
	wlr_scene_node_set_enabled(&s->blank->node, false);

	gesture_default_config(&s->gesture.config);
	s->gesture_timer = wl_event_loop_add_timer(loop, input_gesture_timer, s);
	s->idle_timer = wl_event_loop_add_timer(loop, on_idle, s);
	s->shell_timer = wl_event_loop_add_timer(loop, start_shell, s);
	s->new_output.notify = new_output;
	wl_signal_add(&s->backend->events.new_output, &s->new_output);
	apps_init(s);
	layers_init(s);
	input_init(s);

	const char *socket = wl_display_add_socket_auto(s->display);
	if (!socket || !ipc_init(s, socket) || !guests_init(s, socket) || !wlr_backend_start(s->backend)) {
		fputs("elios-compositor: cannot start\n", stderr);
		ipc_finish(s);
		guests_finish(s);
		wl_display_destroy(s->display);
		return 1;
	}
	setenv("WAYLAND_DISPLAY", socket, true);
	unsetenv("DISPLAY");
	signal(SIGPIPE, SIG_IGN);
	wl_event_loop_add_signal(loop, SIGCHLD, on_child, s);
	wl_event_loop_add_signal(loop, SIGTERM, on_terminate, s->display);
	wl_event_loop_add_signal(loop, SIGINT, on_terminate, s->display);
	start_shell(s);
	wl_display_run(s->display);

	if (s->shell_pid > 0) {
		kill(-s->shell_pid, SIGTERM);
	}
	ipc_finish(s);
	guests_finish(s);
	/* The process ends here; the kernel gives the display, inputs and memory back. Only the
	 * backend is shut down in order, because it owns the display mode. */
	wl_display_destroy_clients(s->display);
	return 0;
}
