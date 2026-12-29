/* SPDX-License-Identifier: GPL-2.0-or-later
 * Edge gesture recognizer. Pure logic: no Wayland, no clock, no allocation, so it can be
 * tested on its own. Coordinates are logical pixels, times are milliseconds. */
#ifndef ELIOS_GESTURE_H
#define ELIOS_GESTURE_H
#include <stdbool.h>
#include <stdint.h>

enum gesture_edge { EDGE_NONE, EDGE_TOP, EDGE_BOTTOM, EDGE_LEFT, EDGE_RIGHT };

enum gesture_action {
	ACTION_NONE, ACTION_HOME, ACTION_OVERVIEW, ACTION_BACK,
	ACTION_NOTIFICATIONS, ACTION_CONTROL_CENTER, ACTION_COUNT
};

struct gesture_config {
	double edge_size;      /* a touch starting this close to an edge may be a gesture */
	double bottom_size;    /* the same for the lower edge, if larger */
	double start_distance; /* moving this far inward makes it one */
	double commit_distance;/* and it acts if released beyond this */
	double hold_distance;  /* bottom: resting beyond this opens the overview */
	double hold_slop;      /* movement that still counts as resting */
	uint32_t hold_ms;
	uint32_t tap_ms;       /* an unmoved touch is handed to the app after this */
	enum gesture_action bottom, bottom_hold, left, right, top_left, top_right;
};

enum gesture_phase { PHASE_IDLE, PHASE_PENDING, PHASE_ACTIVE, PHASE_DONE };

struct gesture {
	struct gesture_config config;
	double width, height;
	enum gesture_phase phase;
	enum gesture_edge edge;
	int32_t id;
	double x0, y0, x, y;      /* where it started, where it is */
	double rest_x, rest_y;    /* where it last came to rest */
	uint32_t t0, rest_t;
};

/* What the compositor does with the touch event it just passed in. */
enum gesture_result {
	GESTURE_PASS,     /* not ours: deliver to the app */
	GESTURE_HOLD,     /* maybe ours: keep it back */
	GESTURE_REPLAY,   /* not ours after all: deliver the kept-back touch-down at x0,y0, then this */
	GESTURE_CONSUME,  /* ours */
};

void gesture_default_config(struct gesture_config *config);
void gesture_init(struct gesture *g, double width, double height);
enum gesture_result gesture_down(struct gesture *g, int32_t id, uint32_t t, double x, double y);
enum gesture_result gesture_motion(struct gesture *g, int32_t id, uint32_t t, double x, double y);
/* On GESTURE_CONSUME, *action is what the finished gesture does (perhaps nothing). */
enum gesture_result gesture_up(struct gesture *g, int32_t id, uint32_t t, enum gesture_action *action);
/* Time passing without events. Returns ms until the next call is wanted, 0 for none. */
uint32_t gesture_tick(struct gesture *g, uint32_t t, enum gesture_result *result,
	enum gesture_action *action);
void gesture_cancel(struct gesture *g);
const char *gesture_action_name(enum gesture_action action);
bool gesture_action_parse(const char *name, enum gesture_action *action);
/* Set one option by name ("edge-size", "left", ...). False if unknown or out of range. */
bool gesture_set_option(struct gesture_config *config, const char *name, const char *value);
#endif
