/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "gesture.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

static const char *const names[ACTION_COUNT] = {
	"none", "home", "overview", "back", "notifications", "control-center"
};

const char *gesture_action_name(enum gesture_action action) {
	return action < ACTION_COUNT ? names[action] : names[0];
}

bool gesture_action_parse(const char *name, enum gesture_action *action) {
	for (int i = 0; i < ACTION_COUNT; i++) {
		if (strcmp(name, names[i]) == 0) {
			*action = i;
			return true;
		}
	}
	return false;
}

void gesture_default_config(struct gesture_config *c) {
	*c = (struct gesture_config){
		.edge_size = 14, .start_distance = 12, .commit_distance = 56,
		.hold_distance = 90, .hold_slop = 10, .hold_ms = 260, .tap_ms = 160,
		.bottom = ACTION_HOME, .bottom_hold = ACTION_OVERVIEW,
		.left = ACTION_BACK, .right = ACTION_BACK,
		.top_left = ACTION_NOTIFICATIONS, .top_right = ACTION_CONTROL_CENTER,
	};
}

bool gesture_set_option(struct gesture_config *c, const char *name, const char *value) {
	struct { const char *name; enum gesture_action *action; } actions[] = {
		{"bottom", &c->bottom}, {"bottom-hold", &c->bottom_hold}, {"left", &c->left},
		{"right", &c->right}, {"top-left", &c->top_left}, {"top-right", &c->top_right},
	};
	for (size_t i = 0; i < sizeof(actions) / sizeof(*actions); i++) {
		if (strcmp(name, actions[i].name) == 0) {
			return gesture_action_parse(value, actions[i].action);
		}
	}
	char *end;
	double v = strtod(value, &end);
	if (end == value || *end || !isfinite(v)) {
		return false;
	}
	if (strcmp(name, "edge-size") == 0 && v >= 4 && v <= 60) {
		c->edge_size = v;
	} else if (strcmp(name, "commit-distance") == 0 && v >= 20 && v <= 300) {
		c->commit_distance = v;
	} else if (strcmp(name, "hold-ms") == 0 && v >= 100 && v <= 1500) {
		c->hold_ms = (uint32_t)v;
	} else {
		return false;
	}
	return true;
}

void gesture_init(struct gesture *g, double width, double height) {
	struct gesture_config config = g->config;
	memset(g, 0, sizeof(*g));
	g->config = config;
	g->width = width;
	g->height = height;
}

void gesture_cancel(struct gesture *g) {
	g->phase = PHASE_IDLE;
}

/* The bottom and top win in the corners: they are the ones used most. */
static enum gesture_edge edge_at(const struct gesture *g, double x, double y) {
	const struct gesture_config *c = &g->config;
	if (y >= g->height - fmax(c->edge_size, c->bottom_size)) {
		return c->bottom || c->bottom_hold ? EDGE_BOTTOM : EDGE_NONE;
	}
	if (y < c->edge_size) {
		return (x < g->width / 2 ? c->top_left : c->top_right) ? EDGE_TOP : EDGE_NONE;
	}
	if (x < c->edge_size) {
		return c->left ? EDGE_LEFT : EDGE_NONE;
	}
	if (x >= g->width - c->edge_size) {
		return c->right ? EDGE_RIGHT : EDGE_NONE;
	}
	return EDGE_NONE;
}

/* Distance moved inward from the edge, and along it. */
static void travel(const struct gesture *g, double *in, double *along) {
	double dx = g->x - g->x0, dy = g->y - g->y0;
	switch (g->edge) {
	case EDGE_BOTTOM: *in = -dy; *along = fabs(dx); break;
	case EDGE_TOP: *in = dy; *along = fabs(dx); break;
	case EDGE_LEFT: *in = dx; *along = fabs(dy); break;
	case EDGE_RIGHT: *in = -dx; *along = fabs(dy); break;
	default: *in = *along = 0;
	}
}

enum gesture_result gesture_down(struct gesture *g, int32_t id, uint32_t t, double x, double y) {
	if (g->phase == PHASE_PENDING) {
		/* A second finger before the first moved: the app's multi-touch, not an edge swipe. */
		g->phase = PHASE_IDLE;
		return GESTURE_REPLAY;
	}
	if (g->phase != PHASE_IDLE) {
		return GESTURE_CONSUME; /* fingers added during a gesture do nothing */
	}
	enum gesture_edge edge = edge_at(g, x, y);
	if (edge == EDGE_NONE) {
		return GESTURE_PASS;
	}
	g->phase = PHASE_PENDING;
	g->edge = edge;
	g->id = id;
	g->x0 = g->x = g->rest_x = x;
	g->y0 = g->y = g->rest_y = y;
	g->t0 = g->rest_t = t;
	return GESTURE_HOLD;
}

enum gesture_result gesture_motion(struct gesture *g, int32_t id, uint32_t t, double x, double y) {
	if (g->phase == PHASE_IDLE) {
		return GESTURE_PASS;
	}
	if (id != g->id) {
		return g->phase == PHASE_PENDING ? GESTURE_PASS : GESTURE_CONSUME;
	}
	g->x = x;
	g->y = y;
	if (hypot(x - g->rest_x, y - g->rest_y) > g->config.hold_slop) {
		g->rest_x = x;
		g->rest_y = y;
		g->rest_t = t;
	}
	double in, along;
	travel(g, &in, &along);
	if (g->phase == PHASE_PENDING) {
		if (in >= g->config.start_distance && in >= along) {
			g->phase = PHASE_ACTIVE;
		} else if (along > g->config.start_distance || in < -g->config.start_distance) {
			g->phase = PHASE_IDLE; /* sliding along the edge: a slider or a scroll */
			return GESTURE_REPLAY;
		} else {
			return GESTURE_HOLD;
		}
	}
	return GESTURE_CONSUME;
}

enum gesture_result gesture_up(struct gesture *g, int32_t id, uint32_t t, enum gesture_action *action) {
	*action = ACTION_NONE;
	if (g->phase == PHASE_IDLE) {
		return GESTURE_PASS;
	}
	if (id != g->id) {
		return g->phase == PHASE_PENDING ? GESTURE_PASS : GESTURE_CONSUME;
	}
	enum gesture_phase phase = g->phase;
	g->phase = PHASE_IDLE;
	if (phase == PHASE_PENDING) {
		return GESTURE_REPLAY; /* a tap at the edge */
	}
	double in, along;
	travel(g, &in, &along);
	/* A flick up is short, but quick. */
	bool flick = g->edge == EDGE_BOTTOM && in >= 24 && in >= 0.4 * (t - g->t0);
	if (phase == PHASE_ACTIVE && (in >= g->config.commit_distance || flick)) {
		switch (g->edge) {
		case EDGE_BOTTOM: *action = g->config.bottom; break;
		case EDGE_LEFT: *action = g->config.left; break;
		case EDGE_RIGHT: *action = g->config.right; break;
		case EDGE_TOP:
			*action = g->x0 < g->width / 2 ? g->config.top_left : g->config.top_right;
			break;
		default: break;
		}
	}
	return GESTURE_CONSUME;
}

uint32_t gesture_tick(struct gesture *g, uint32_t t, enum gesture_result *result,
		enum gesture_action *action) {
	*result = GESTURE_CONSUME;
	*action = ACTION_NONE;
	if (g->phase == PHASE_PENDING) {
		uint32_t age = t - g->t0;
		if (age >= g->config.tap_ms) {
			g->phase = PHASE_IDLE; /* a long press at the edge belongs to the app */
			*result = GESTURE_REPLAY;
			return 0;
		}
		return g->config.tap_ms - age;
	}
	if (g->phase == PHASE_ACTIVE && g->edge == EDGE_BOTTOM && g->config.bottom_hold) {
		double in, along;
		travel(g, &in, &along);
		uint32_t rested = t - g->rest_t;
		if (in >= g->config.hold_distance && rested >= g->config.hold_ms) {
			g->phase = PHASE_DONE;
			*action = g->config.bottom_hold;
			return 0;
		}
		return rested < g->config.hold_ms ? g->config.hold_ms - rested : g->config.hold_ms;
	}
	return 0;
}
