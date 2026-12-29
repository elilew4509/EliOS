/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef ELIOS_SERVER_H
#define ELIOS_SERVER_H
#include "gesture.h"
#include <sys/types.h>
#include <wayland-server-core.h>
#include <wlr/backend.h>
#include <wlr/backend/session.h>
#include <wlr/render/allocator.h>
#include <wlr/render/wlr_renderer.h>
#include <wlr/types/wlr_cursor.h>
#include <wlr/types/wlr_idle_inhibit_v1.h>
#include <wlr/types/wlr_keyboard.h>
#include <wlr/types/wlr_layer_shell_v1.h>
#include <wlr/types/wlr_output.h>
#include <wlr/types/wlr_output_layout.h>
#include <wlr/types/wlr_scene.h>
#include <wlr/types/wlr_seat.h>
#include <wlr/types/wlr_text_input_v3.h>
#include <wlr/types/wlr_xcursor_manager.h>
#include <wlr/types/wlr_xdg_shell.h>
#include <wlr/util/log.h>

struct server;

/* slide.c */
struct slide {
	struct server *server;
	int at, from, to;  /* how far up, in points */
	uint32_t start;    /* 0: it doesn't move by itself */
	struct wl_event_source *timer;
	void (*moved)(struct server *s), (*done)(struct server *s);
};
void slide_init(struct slide *slide, struct server *s, void (*moved)(struct server *), void (*done)(struct server *));
void slide_put(struct slide *slide, int at);
void slide_to(struct slide *slide, int to);
void slide_frame(struct slide *slide);

struct server {
	struct wl_display *display;
	struct wlr_backend *backend;
	struct wlr_session *session;
	struct wlr_renderer *renderer;
	struct wlr_allocator *allocator;
	float scale;
	enum wl_output_transform transform;
	int width, height; /* of a nested or headless output */

	struct wlr_scene *scene;
	struct wlr_scene_output_layout *scene_layout;
	struct wlr_scene_tree *layers[4], *app_tree;
	struct wlr_scene_rect *backdrop, *blank;
	struct wlr_scene_tree *lock_tree; /* above all but the blank screen */
	struct wlr_scene_rect *lock_cover;

	struct wlr_output *output;
	struct wlr_output_layout *layout;
	struct wlr_scene_output *scene_output;
	struct wl_listener new_output, output_frame, output_request_state, output_destroy;
	uint32_t frames;
	double started; /* seconds from the kernel's start to the shell's first picture */
	double frame_ms, frame_ms_max;

	struct wlr_box usable; /* what bars and the keyboard leave for apps */
	struct wl_list apps;   /* struct app.link, most recently used first */
	struct app *active;    /* the app on screen, NULL on the home screen; of two, the one with the keyboard */
	struct app *pair[2];   /* two that share the screen: the left and the right one, or the upper and the lower. Both or none */
	double share;          /* the first one's part of it */
	struct wlr_scene_tree *divider; /* between them, with its ground and its handle */
	struct wlr_scene_rect *divider_parts[2];
	bool dividing;         /* a finger moves it */
	int32_t dividing_touch;
	double dividing_share;
	struct slide app_slide; /* on the way to the home screen */
	struct wlr_scene_rect *app_edge; /* the line below them on it */
	bool leaving;          /* they are not on screen any more, but still seen moving off it */
	uint32_t next_id;
	struct wl_listener new_toplevel, new_popup, new_decoration;
	struct wl_list layer_surfaces; /* struct layer.link */
	struct wl_listener new_layer_surface;
	struct wlr_layer_surface_v1 *layer_focus, *lock_focus;

	struct wlr_seat *seat;
	struct wlr_cursor *cursor;
	struct wlr_xcursor_manager *cursors;
	struct wl_list devices;     /* struct device.link */
	struct wl_list touches;     /* struct touch.link */
	struct wlr_keyboard keys;   /* sends the keys the compositor makes itself (Back) */
	struct gesture gesture;
	struct wl_event_source *gesture_timer;
	bool pointer_is_touch, emulated_down;
	int32_t swallowed_touch;    /* the touch that woke the screen */
	bool swallowing;
	struct wl_listener new_input, new_virtual_keyboard, new_text_input;
	struct wl_listener request_cursor, request_selection, request_primary, keyboard_focus;
	struct wl_listener touch_down, touch_up, touch_motion, touch_cancel, touch_frame;
	struct wl_listener motion, motion_absolute, button, axis, pointer_frame;
	struct wlr_text_input_manager_v3 *text_inputs;
	bool typing;                /* a text field is focused */
	struct {                    /* what the "words" event said last */
		bool open, inside, cut;
		uint32_t hint, purpose;
		char before[164];
	} words;
	struct xkb_keymap *keymap;  /* of real keyboards */
	bool letters;               /* one of them can be written with */
	bool volume_held;           /* with it, the power button makes a screenshot */
	int switched;               /* apps gone through while the command key is held */
	struct wl_listener set_selection;
	struct wl_event_source *typing_timer; /* after a tap in the app with that field */

	struct wl_event_source *idle_timer;
	int idle_ms;
	bool is_idle, blanked;
	struct wlr_idle_inhibit_manager_v1 *inhibitors;
	struct wl_listener new_inhibitor;

	bool locked, covered; /* covered: locked, but without a PIN */
	bool opening;         /* on its way up, and still locked until it is gone */
	struct slide lock_slide;
	const char *pin_file, *pin_command;
	pid_t pin_pid;
	int pin_answer;

	const char *shell_command;
	bool exit_with_shell;
	pid_t shell_pid;
	uint32_t shell_started;
	int shell_delay;
	struct wl_event_source *shell_timer;

	struct wl_list guests; /* clients of the second socket */
	char guests_path[108];

	int ipc_fd;
	char ipc_path[108];
	bool test_input;            /* ELIOS_TEST=1: accept "touch" commands */
	struct wl_event_source *ipc_source;
	struct wl_list ipc_clients;
};

struct app {
	struct wl_list link;
	struct server *server;
	uint32_t id;
	pid_t pid;
	struct wlr_xdg_toplevel *toplevel;
	struct wlr_scene_tree *tree;
	bool mapped, fullscreen;
	char *thumbnail; /* path of the last picture, or NULL */
	struct wl_listener map, unmap, commit, destroy;
	struct wl_listener request_maximize, request_fullscreen, request_minimize;
	struct wl_listener set_title, set_app_id;
};

/* main.c */
uint32_t now_ms(void);
bool activity(struct server *s);
void set_blank(struct server *s, bool blank);
void set_idle_seconds(struct server *s, int seconds);
bool set_transform(struct server *s, enum wl_output_transform transform);
bool parse_transform(const char *name, enum wl_output_transform *transform);
/* apps.c */
void apps_init(struct server *s);
void apps_arrange(struct server *s);
void apps_detail(struct server *s);
bool shows_video(struct server *s, struct wl_client *client);
void app_show(struct server *s, struct app *app); /* NULL: the home screen. One of a pair brings the other along */
void app_lift(struct server *s, int points); /* the apps on screen follow a finger up; 0: let go, they fall back */
void app_leave(struct server *s); /* to the home screen, sliding the rest of the way */
bool app_beside(struct server *s, struct app *app); /* on the right of the app on screen, or of the last one used */
void app_alone(struct server *s, struct app *app); /* without the one beside it */
void apps_locked(struct server *s); /* or no longer */
struct app *app_partner(struct app *app); /* the one it shares the screen with, or NULL */
void app_touched(struct server *s, struct wlr_surface *surface); /* the keyboard goes to the app that is touched */
bool divider_down(struct server *s, int32_t id, double x, double y); /* true if the finger is on it */
bool divider_motion(struct server *s, int32_t id, double x, double y);
bool divider_up(struct server *s, int32_t id);
void divider_colors(struct server *s, uint32_t ground, uint32_t line);
struct app *app_by_id(struct server *s, uint32_t id);
void app_focus(struct server *s);
void app_picture(struct server *s); /* renew the picture of the app on screen */
struct app *app_dialog(struct app *app);
/* layers.c */
void layers_init(struct server *s);
void arrange(struct server *s);
bool keyboard_shown(struct server *s); /* the on-screen one */
void layers_lift(struct server *s, int points); /* the on-screen keyboard goes along with its app */
/* input.c */
void input_init(struct server *s);
void input_map_devices(struct server *s);
int input_gesture_timer(void *data);
void input_focus(struct server *s, struct wlr_surface *surface);
void input_cancel(struct server *s); /* forget every finger that is down */
void input_action(struct server *s, enum gesture_action action);
void input_touch_down(struct server *s, int32_t id, uint32_t t, double x, double y);
void input_touch_motion(struct server *s, int32_t id, uint32_t t, double x, double y);
void input_touch_up(struct server *s, int32_t id, uint32_t t);
bool input_set_layout(struct server *s, const char *layout, const char *variant, const char *options);
bool input_test_keyboard(struct server *s, const char *what); /* "on", "off", or a key's code and 1 or 0 */
/* typing.c */
void typing_init(struct server *s);
void typing_words_wanted(struct server *s);
bool typing_complete(struct server *s, const char *start, const char *word);
/* clipboard.c */
void clipboard_init(struct server *s);
void clipboard_forget(void);
/* lock.c */
void lock_init(struct server *s);
bool lock_possible(struct server *s); /* a PIN is set */
bool lock(struct server *s, bool without_pin);
bool lock_open(struct server *s); /* only what was locked without a PIN, and only while there is none */
bool lock_lift(struct server *s, int points); /* follow a finger; 0: let go, it falls back. Only what lock_open() would open */
void lock_resized(struct server *s);
const char *lock_state(struct server *s); /* "off", "on" or "swipe" */
bool unlock(struct server *s, const char *pin);
bool lock_child(struct server *s, pid_t pid, bool success);
/* guests.c */
bool guests_init(struct server *s, const char *display);
void guests_finish(struct server *s);
/* ipc.c */
bool ipc_init(struct server *s, const char *display);
void ipc_finish(struct server *s);
/* Tell every connected client. value may be NULL. */
void ipc_event(struct server *s, const char *event, const char *value);
void ipc_text(struct server *s, const char *event, const char *text); /* the same, with any text */
void ipc_apps(struct server *s);
bool ipc_wants_words(struct server *s);
void ipc_words(struct server *s); /* s->words, to those who asked for it */
bool ipc_awake(struct server *s); /* a client asked for the screen to stay on */
#endif
