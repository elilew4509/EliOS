/* SPDX-License-Identifier: GPL-2.0-or-later
 * Apps: xdg-shell windows, shown one at a time at the full usable size, or two beside each other.
 *
 * An app that leaves the screen is told it is suspended and gets no more frame callbacks, so a
 * well-behaved toolkit stops drawing. A small picture is kept for the overview, and its
 * oom_score_adj goes up so that the kernel (or earlyoom) ends background apps first. */
#include "server.h"
#include <drm_fourcc.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <wlr/render/wlr_texture.h>
#include <wlr/types/wlr_buffer.h>
#include <wlr/types/wlr_compositor.h>
#include <wlr/types/wlr_fractional_scale_v1.h>
#include <wlr/types/wlr_xdg_decoration_v1.h>

#define THUMBNAIL_DIVISOR 4
#define OOM_FOREGROUND 200
#define OOM_BACKGROUND 800
#define GAP 14        /* between two apps; also what can be taken hold of, with a little more on both sides */
#define GAP_REACH 9

struct popup {
	struct wlr_xdg_popup *popup;
	struct server *server;
	struct wl_listener commit, destroy;
};

struct app *app_by_id(struct server *s, uint32_t id) {
	struct app *app;
	wl_list_for_each(app, &s->apps, link) {
		if (app->id == id) {
			return app;
		}
	}
	return NULL;
}

static void set_oom_score(struct app *app, int score) {
	if (app->pid <= 0) {
		return;
	}
	char path[64];
	snprintf(path, sizeof(path), "/proc/%d/oom_score_adj", (int)app->pid);
	FILE *f = fopen(path, "we");
	if (f) {
		fprintf(f, "%d", score);
		fclose(f);
	}
}

static void drop_thumbnail(struct app *app) {
	if (app->thumbnail) {
		unlink(app->thumbnail);
		free(app->thumbnail);
		app->thumbnail = NULL;
	}
}

/* Save the app's main surface at a quarter of its size as a PPM in the runtime directory. */
static void take_thumbnail(struct app *app) {
	struct wlr_surface *surface = app->toplevel->base->surface;
	struct wlr_texture *texture = wlr_surface_get_texture(surface);
	const char *dir = getenv("XDG_RUNTIME_DIR");
	if (!texture || !dir) {
		return;
	}
	const int d = THUMBNAIL_DIVISOR;
	int w = texture->width / d, h = texture->height / d;
	uint32_t stride = texture->width * 4;
	uint8_t *row = w > 0 && h > 0 ? malloc((size_t)stride * d) : NULL;
	uint8_t *out = row ? malloc((size_t)w * h * 3) : NULL;
	char path[256];
	/* A new name each time, so that no image cache shows the previous picture. */
	int n = snprintf(path, sizeof(path), "%s/elios-app-%u-%u.ppm", dir, app->id, now_ms());
	bool ok = out && n > 0 && n < (int)sizeof(path);
	for (int y = 0; ok && y < h; y++) {
		ok = wlr_texture_read_pixels(texture, &(struct wlr_texture_read_pixels_options){
			.data = row, .format = DRM_FORMAT_XRGB8888, .stride = stride,
			.src_box = {.x = 0, .y = y * d, .width = texture->width, .height = d},
		});
		for (int x = 0; ok && x < w; x++) {
			unsigned r = 0, g = 0, b = 0;
			for (int j = 0; j < d; j++) {
				const uint8_t *p = row + j * stride + x * d * 4;
				for (int i = 0; i < d; i++, p += 4) {
					b += p[0];
					g += p[1];
					r += p[2];
				}
			}
			uint8_t *q = out + ((size_t)y * w + x) * 3;
			q[0] = r / (d * d);
			q[1] = g / (d * d);
			q[2] = b / (d * d);
		}
	}
	FILE *f = ok ? fopen(path, "wxe") : NULL;
	if (f) {
		fprintf(f, "P6\n%d %d\n255\n", w, h);
		ok = fwrite(out, 3, (size_t)w * h, f) == (size_t)w * h;
		ok = fclose(f) == 0 && ok;
		if (ok) {
			drop_thumbnail(app);
			app->thumbnail = strdup(path);
		} else {
			unlink(path);
		}
	}
	free(row);
	free(out);
}

void app_picture(struct server *s) {
	struct app *shown[2] = {s->active, app_partner(s->active)};
	for (int i = 0; i < 2; i++) {
		if (shown[i] && shown[i]->mapped) {
			take_thumbnail(shown[i]);
		}
	}
	if (s->active) {
		ipc_apps(s);
	}
}

/* The mapped dialog on top of an app, or the app itself. */
struct app *app_dialog(struct app *app) {
	struct app *other;
	wl_list_for_each(other, &app->server->apps, link) {
		if (other->mapped && other != app && other->toplevel->parent == app->toplevel) {
			return app_dialog(other);
		}
	}
	return app;
}

static void set_visible(struct app *app, bool visible);

/* An app answers each of these by painting its whole window, 12 MB, even if nothing in it is new. */
static void tell_size(struct wlr_xdg_toplevel *top, int width, int height) {
	if (top->scheduled.width != width || top->scheduled.height != height) {
		wlr_xdg_toplevel_set_size(top, width, height);
	}
}

static void tell_state(struct wlr_xdg_toplevel *top, bool activated, bool suspended) {
	if (top->scheduled.activated != activated) {
		wlr_xdg_toplevel_set_activated(top, activated);
	}
	if (top->scheduled.suspended != suspended) {
		wlr_xdg_toplevel_set_suspended(top, suspended);
	}
}

static struct app *app_root(struct app *app) {
	while (app->toplevel->parent && app->toplevel->parent->base->data) {
		struct wlr_scene_tree *tree = app->toplevel->parent->base->data;
		if (!tree->node.data) {
			break;
		}
		app = tree->node.data;
	}
	return app;
}

void app_focus(struct server *s) {
	if (s->locked) {
		input_focus(s, s->lock_focus ? s->lock_focus->surface : NULL);
	} else if (s->layer_focus) {
		input_focus(s, s->layer_focus->surface);
	} else if (s->active) {
		input_focus(s, app_dialog(s->active)->toplevel->base->surface);
	} else {
		input_focus(s, NULL);
	}
}

/* ---- two apps at once ---- */

struct app *app_partner(struct app *app) {
	struct server *s = app ? app->server : NULL;
	if (!s || !s->pair[0] || (app != s->pair[0] && app != s->pair[1])) {
		return NULL;
	}
	return s->pair[app == s->pair[0]];
}

/* By the way the screen is held, not by what the keyboard leaves of it. */
static bool side_by_side(struct server *s) {
	int w = 0, h = 0;
	if (s->output) {
		wlr_output_effective_resolution(s->output, &w, &h);
	}
	return w >= h;
}

/* Where the divider begins, for this share. */
static int divide(struct server *s, double share) {
	return (int)round(((side_by_side(s) ? s->usable.width : s->usable.height) - GAP) * share);
}

/* What an app has of the screen. */
static struct wlr_box room(struct app *app) {
	struct server *s = app->server;
	struct wlr_box box = s->usable;
	if (!app_partner(app)) {
		return box;
	}
	bool second = app == s->pair[1], across = side_by_side(s);
	int *at = across ? &box.x : &box.y, *size = across ? &box.width : &box.height, first = divide(s, s->share);
	*at += second ? first + GAP : 0;
	*size = second ? *size - first - GAP : first;
	return box;
}

static bool on_screen(struct app *app) {
	struct server *s = app->server;
	return s->active && (app == s->active || app == app_partner(s->active));
}

static void divider_place(struct server *s) {
	struct app *partner = app_partner(s->active);
	wlr_scene_node_set_enabled(&s->divider->node, partner);
	if (!partner) {
		s->dividing = false;
		return;
	}
	bool across = side_by_side(s);
	int at = divide(s, s->dividing ? s->dividing_share : s->share), length = across ? s->usable.height : s->usable.width;
	int handle = length > 200 ? 64 : length / 3;
	wlr_scene_node_set_position(&s->divider->node, s->usable.x + (across ? at : 0), s->usable.y + (across ? 0 : at));
	wlr_scene_rect_set_size(s->divider_parts[0], across ? GAP : length, across ? length : GAP);
	wlr_scene_rect_set_size(s->divider_parts[1], across ? 4 : handle, across ? handle : 4);
	wlr_scene_node_set_position(&s->divider_parts[1]->node, across ? (GAP - 4) / 2 : (length - handle) / 2, across ? (length - handle) / 2 : (GAP - 4) / 2);
	wlr_scene_node_raise_to_top(&s->divider->node);
}

static void part(struct server *s) {
	s->pair[0] = s->pair[1] = NULL;
	s->dividing = false;
}

void divider_colors(struct server *s, uint32_t ground, uint32_t line) {
	uint32_t colors[2] = {ground, line};
	wlr_scene_rect_set_color(s->app_edge, (float[]){(line >> 16 & 255) / 255.f, (line >> 8 & 255) / 255.f, (line & 255) / 255.f, 1});
	for (int i = 0; i < 2; i++) {
		uint32_t c = colors[i];
		wlr_scene_rect_set_color(s->divider_parts[i], (float[]){(c >> 16 & 255) / 255.f, (c >> 8 & 255) / 255.f, (c & 255) / 255.f, 1});
	}
}

static double share_at(struct server *s, double x, double y) {
	bool across = side_by_side(s);
	int size = (across ? s->usable.width : s->usable.height) - GAP;
	double share = size > 0 ? ((across ? x - s->usable.x : y - s->usable.y) - GAP / 2.0) / size : 0.5;
	return share < 0 ? 0 : share > 1 ? 1 : share;
}

bool divider_down(struct server *s, int32_t id, double x, double y) {
	if (!s->divider->node.enabled || s->locked || s->layer_focus || s->dividing) {
		return false;
	}
	struct wlr_box box = {s->divider->node.x, s->divider->node.y, s->divider_parts[0]->width, s->divider_parts[0]->height};
	int dx = side_by_side(s) ? GAP_REACH : 0, dy = GAP_REACH - dx;
	if (x < box.x - dx || x >= box.x + box.width + dx || y < box.y - dy || y >= box.y + box.height + dy) {
		return false;
	}
	/* Unless something lies over it, such as a notification. */
	double sx, sy;
	struct wlr_scene_node *node = wlr_scene_node_at(&s->scene->tree.node, x, y, &sx, &sy);
	while (node && node != &s->app_tree->node) {
		node = node->parent ? &node->parent->node : NULL;
	}
	if (!node) {
		return false;
	}
	s->dividing = true;
	s->dividing_touch = id;
	s->dividing_share = s->share;
	return true;
}

/* Only the divider goes along with the finger: the apps would have to draw themselves anew for each step. */
bool divider_motion(struct server *s, int32_t id, double x, double y) {
	if (!s->dividing || id != s->dividing_touch) {
		return false;
	}
	s->dividing_share = share_at(s, x, y);
	divider_place(s);
	return true;
}

bool divider_up(struct server *s, int32_t id) {
	if (!s->dividing || id != s->dividing_touch) {
		return false;
	}
	s->dividing = false;
	double share = s->dividing_share;
	if (share < 0.2 || share > 0.8) { /* pushed off the screen: the other one has it all */
		struct app *stays = s->pair[share < 0.2], *goes = s->pair[share >= 0.2];
		part(s);
		set_visible(goes, false);
		s->active = stays;
		apps_arrange(s);
		app_focus(s);
		ipc_apps(s);
		return true;
	}
	s->share = share < 0.42 ? 0.38 : share > 0.58 ? 0.62 : 0.5;
	apps_arrange(s);
	return true;
}

bool app_beside(struct server *s, struct app *app) {
	app = app_root(app);
	struct app *first = s->active != app ? s->active : app_partner(app), *other;
	wl_list_for_each(other, &s->apps, link) {
		if (!first && other != app && other->mapped && !other->toplevel->parent) {
			first = other;
		}
	}
	if (!first || !first->mapped || !app->mapped) {
		return false;
	}
	app_show(s, NULL); /* with a new picture, and whoever was beside it */
	s->pair[0] = first;
	s->pair[1] = app;
	s->share = 0.5;
	app_show(s, app);
	return true;
}

/* Behind the lock screen nobody sees them. */
void apps_locked(struct server *s) {
	struct app *app;
	wl_list_for_each(app, &s->apps, link) {
		if (app->mapped && on_screen(app_root(app))) {
			tell_state(app->toplevel, app->toplevel->scheduled.activated, s->locked);
		}
	}
}

void app_alone(struct server *s, struct app *app) {
	app = app_root(app);
	if (app_partner(app)) {
		if (app == s->active) {
			app_show(s, NULL);
		}
		part(s);
	}
	app_show(s, app);
}

void app_touched(struct server *s, struct wlr_surface *surface) {
	if (s->locked || s->layer_focus || !app_partner(s->active)) {
		return;
	}
	struct wlr_xdg_surface *xdg = wlr_xdg_surface_try_from_wlr_surface(wlr_surface_get_root_surface(surface));
	struct wlr_scene_tree *tree = xdg ? xdg->data : NULL; /* a popup's is inside its app's */
	while (tree && tree->node.parent != s->app_tree) {
		tree = tree->node.parent;
	}
	if (tree && tree->node.data) {
		app_show(s, tree->node.data);
	}
}

/* ---- */

static void place(struct app *app) {
	struct server *s = app->server;
	struct wlr_xdg_toplevel *top = app->toplevel;
	if (!top->base->initialized) {
		return;
	}
	struct wlr_box box = room(app_root(app));
	if (top->parent) { /* a dialog: its own size, centred, never larger than the space */
		struct wlr_box *g = &top->base->geometry;
		int w = g->width > box.width ? box.width : g->width;
		int h = g->height > box.height ? box.height : g->height;
		if (w != g->width || h != g->height) {
			tell_size(top, w, h);
		}
		wlr_scene_node_set_position(&app->tree->node,
			box.x + (box.width - w) / 2, box.y + (box.height - h) / 2);
		return;
	}
	if (app->fullscreen && s->output && !app_partner(app)) { /* of two, each has only its own part */
		box.x = box.y = 0;
		wlr_output_effective_resolution(s->output, &box.width, &box.height);
	}
	tell_size(top, box.width, box.height);
	wlr_scene_node_set_position(&app->tree->node, box.x, box.y);
}

void apps_arrange(struct server *s) {
	struct app *app;
	wl_list_for_each(app, &s->apps, link) {
		/* Hidden apps are resized when they are shown: resizing makes them redraw. */
		if (app->mapped && on_screen(app_root(app))) {
			place(app);
		}
	}
	divider_place(s);
	/* A full-screen app covers the bars, but not panels and the keyboard above them. */
	if (s->active && s->active->fullscreen && !app_partner(s->active)) {
		wlr_scene_node_place_above(&s->app_tree->node, &s->layers[2]->node);
	} else {
		wlr_scene_node_place_below(&s->app_tree->node, &s->layers[2]->node);
	}
}

static void ask_detail(struct wlr_surface *surface, int x, int y, void *data) {
	float scale = *(float *)data;
	(void)x, (void)y;
	wlr_fractional_scale_v1_notify_scale(surface, scale);
	wlr_surface_set_preferred_buffer_scale(surface, (int)ceilf(scale));
}

/* An app that shows a video is asked to draw at half the resolution: a quarter of the pixels, thirty times a second, for it
 * and for us (project_log.md, D80). compositor/turn.c doubles them. The scene asks for all of them again when an app
 * comes onto the screen, so this has to follow every app_show. */
void apps_detail(struct server *s) {
	struct app *app;
	wl_list_for_each(app, &s->apps, link) {
		if (app->mapped && s->scale == 2) {
			float scale = shows_video(s, wl_resource_get_client(app->toplevel->resource)) ? 1 : s->scale;
			wlr_xdg_surface_for_each_surface(app->toplevel->base, ask_detail, &scale);
		}
	}
}

/* The scene may ask once more when the surface's first picture comes in, after its window has appeared. */
static void detail_again(void *data) {
	apps_detail(data);
}

/* ---- off to the home screen ---- */

static void moved(struct server *s) {
	wlr_scene_node_set_position(&s->app_tree->node, 0, -s->app_slide.at);
	wlr_scene_node_set_enabled(&s->app_edge->node, s->app_slide.at > 0);
	layers_lift(s, s->app_slide.at);
}

/* Off the screen: now they can be hidden. */
static void slid(struct server *s) {
	if (!s->leaving) {
		return;
	}
	struct app *app;
	s->leaving = false;
	wl_list_for_each(app, &s->apps, link) {
		if (app->mapped && !on_screen(app_root(app))) {
			wlr_scene_node_set_enabled(&app->tree->node, false);
		}
	}
	slide_put(&s->app_slide, 0);
}

/* points: 0 falls back, less than 0 at once. */
void app_lift(struct server *s, int points) {
	if (points < 0) {
		slide_put(&s->app_slide, 0);
		slid(s);
	} else if (s->leaving) {
		return;
	} else if (points > 0 && s->active) {
		int w, h;
		wlr_output_effective_resolution(s->output, &w, &h);
		wlr_scene_rect_set_size(s->app_edge, w, 2);
		wlr_scene_node_set_position(&s->app_edge->node, 0, h);
		wlr_scene_node_raise_to_top(&s->app_edge->node);
		slide_put(&s->app_slide, points < h ? points : h);
	} else if (s->app_slide.at > 0) {
		slide_to(&s->app_slide, 0);
	}
}

/* The home screen is what counts from now on; what is still seen of the apps gets no touches worth mentioning. */
void app_leave(struct server *s) {
	if (!s->active || !s->output || s->blanked || s->locked) {
		app_show(s, NULL);
		return;
	}
	int w, h, at = s->app_slide.at;
	wlr_output_effective_resolution(s->output, &w, &h);
	app_lift(s, at > 0 ? at : 1);
	s->leaving = true;
	app_show(s, NULL);
	slide_to(&s->app_slide, h + 2);
}

static void set_visible(struct app *app, bool visible) {
	struct app *other;
	wl_list_for_each(other, &app->server->apps, link) {
		if (other->mapped && app_root(other) == app) {
			wlr_scene_node_set_enabled(&other->tree->node, visible || app->server->leaving);
			tell_state(other->toplevel, visible, !visible || app->server->locked);
		}
	}
	set_oom_score(app, visible ? OOM_FOREGROUND : OOM_BACKGROUND);
}

void app_show(struct server *s, struct app *app) {
	app = app ? app_root(app) : NULL;
	if (app == s->active) {
		return;
	}
	if (app) {
		app_lift(s, -1); /* another one while they are on their way: they are gone */
	}
	struct app *old[2] = {s->active, app_partner(s->active)}, *now[2] = {app, app_partner(app)};
	bool same = app && app == old[1]; /* only the keyboard goes to the one beside it */
	s->active = app;
	for (int i = 0; i < 2 && !same; i++) {
		if (old[i] && old[i]->mapped) {
			take_thumbnail(old[i]);
		}
		if (old[i] && old[i] != now[0] && old[i] != now[1]) {
			set_visible(old[i], false);
		}
	}
	for (int i = 1; i >= 0; i--) {
		if (now[i]) {
			wl_list_remove(&now[i]->link);
			wl_list_insert(&s->apps, &now[i]->link);
			set_visible(now[i], true);
		}
	}
	if (!same) {
		apps_arrange(s);
		apps_detail(s);
		wl_event_loop_add_idle(wl_display_get_event_loop(s->display), detail_again, s);
	}
	app_focus(s);
	ipc_apps(s);
}

/* It is gone, or has no window any more. */
static void leave(struct app *app) {
	struct server *s = app->server;
	struct app *stays = app_partner(app);
	if (stays) {
		part(s);
	}
	if (s->active == app || (stays && s->active == stays)) {
		s->active = stays && stays->mapped ? stays : NULL; /* or back to the home screen */
		app_lift(s, -1);
		apps_arrange(s);
	}
}

static void on_map(struct wl_listener *listener, void *data) {
	struct app *app = wl_container_of(listener, app, map);
	struct server *s = app->server;
	(void)data;
	app->mapped = true;
	struct app *root = app_root(app);
	if (on_screen(root)) { /* a dialog of an app on screen */
		set_visible(root, true);
		apps_arrange(s);
		app_focus(s);
	} else {
		app_show(s, app);
	}
}

static void on_unmap(struct wl_listener *listener, void *data) {
	struct app *app = wl_container_of(listener, app, unmap);
	struct server *s = app->server;
	(void)data;
	app->mapped = false;
	leave(app);
	app_focus(s);
	ipc_apps(s);
}

static void on_commit(struct wl_listener *listener, void *data) {
	struct app *app = wl_container_of(listener, app, commit);
	struct wlr_xdg_toplevel *top = app->toplevel;
	(void)data;
	if (top->base->initial_commit) {
		wlr_xdg_toplevel_set_wm_capabilities(top, WLR_XDG_TOPLEVEL_WM_CAPABILITIES_FULLSCREEN);
		/* All that it would learn when it appears anyway: with each of these, an app paints its whole window once more. */
		wlr_fractional_scale_v1_notify_scale(top->base->surface, app->server->scale);
		wlr_surface_set_preferred_buffer_scale(top->base->surface, (int)ceilf(app->server->scale));
		wlr_xdg_toplevel_set_activated(top, true);
		if (!top->parent) {
			app->fullscreen = top->requested.fullscreen;
			wlr_xdg_toplevel_set_maximized(top, true); /* no rounded corners or shadows */
			wlr_xdg_toplevel_set_fullscreen(top, app->fullscreen);
		}
		place(app);
	} else if (top->parent && app->mapped) {
		place(app); /* keep dialogs centred when they change size */
	}
}

static void on_destroy(struct wl_listener *listener, void *data) {
	struct app *app = wl_container_of(listener, app, destroy);
	struct server *s = app->server;
	(void)data;
	app->mapped = false;
	leave(app);
	drop_thumbnail(app);
	app->tree->node.data = NULL;
	wl_list_remove(&app->link);
	wl_list_remove(&app->map.link);
	wl_list_remove(&app->unmap.link);
	wl_list_remove(&app->commit.link);
	wl_list_remove(&app->destroy.link);
	wl_list_remove(&app->request_maximize.link);
	wl_list_remove(&app->request_fullscreen.link);
	wl_list_remove(&app->request_minimize.link);
	wl_list_remove(&app->set_title.link);
	wl_list_remove(&app->set_app_id.link);
	free(app);
	ipc_apps(s);
}

static void on_request_maximize(struct wl_listener *listener, void *data) {
	struct app *app = wl_container_of(listener, app, request_maximize);
	(void)data;
	if (app->toplevel->base->initialized) {
		wlr_xdg_surface_schedule_configure(app->toplevel->base); /* always is */
	}
}

static void on_request_fullscreen(struct wl_listener *listener, void *data) {
	struct app *app = wl_container_of(listener, app, request_fullscreen);
	(void)data;
	if (!app->toplevel->base->initialized || app->toplevel->parent) {
		return;
	}
	app->fullscreen = app->toplevel->requested.fullscreen;
	wlr_xdg_toplevel_set_fullscreen(app->toplevel, app->fullscreen);
	apps_arrange(app->server);
}

static void on_request_minimize(struct wl_listener *listener, void *data) {
	struct app *app = wl_container_of(listener, app, request_minimize);
	(void)data;
	if (on_screen(app)) {
		app_show(app->server, NULL);
	}
}

static void on_set_title(struct wl_listener *listener, void *data) {
	struct app *app = wl_container_of(listener, app, set_title);
	(void)data;
	if (app->mapped) {
		ipc_apps(app->server);
	}
}

static void on_set_app_id(struct wl_listener *listener, void *data) {
	struct app *app = wl_container_of(listener, app, set_app_id);
	(void)data;
	if (app->mapped) {
		ipc_apps(app->server);
	}
}

static void new_toplevel(struct wl_listener *listener, void *data) {
	struct server *s = wl_container_of(listener, s, new_toplevel);
	struct wlr_xdg_toplevel *top = data;
	struct app *app = calloc(1, sizeof(*app));
	if (!app) {
		wl_client_post_no_memory(wl_resource_get_client(top->resource));
		return;
	}
	app->server = s;
	app->toplevel = top;
	app->id = ++s->next_id;
	wl_client_get_credentials(wl_resource_get_client(top->resource), &app->pid, NULL, NULL);
	app->tree = wlr_scene_xdg_surface_create(s->app_tree, top->base);
	app->tree->node.data = app;
	top->base->data = app->tree;
	wl_list_insert(&s->apps, &app->link);
#define LISTEN(signal, field, handler) \
	app->field.notify = handler; \
	wl_signal_add(&(signal), &app->field)
	LISTEN(top->base->surface->events.map, map, on_map);
	LISTEN(top->base->surface->events.unmap, unmap, on_unmap);
	LISTEN(top->base->surface->events.commit, commit, on_commit);
	LISTEN(top->events.destroy, destroy, on_destroy);
	LISTEN(top->events.request_maximize, request_maximize, on_request_maximize);
	LISTEN(top->events.request_fullscreen, request_fullscreen, on_request_fullscreen);
	LISTEN(top->events.request_minimize, request_minimize, on_request_minimize);
	LISTEN(top->events.set_title, set_title, on_set_title);
	LISTEN(top->events.set_app_id, set_app_id, on_set_app_id);
#undef LISTEN
}

static void popup_commit(struct wl_listener *listener, void *data) {
	struct popup *popup = wl_container_of(listener, popup, commit);
	struct server *s = popup->server;
	(void)data;
	if (!popup->popup->base->initial_commit) {
		return;
	}
	/* Keep menus on the screen. The box is relative to the popup's toplevel. */
	struct wlr_box box = s->usable; /* over the divider, too */
	struct wlr_xdg_surface *parent = popup->popup->parent
		? wlr_xdg_surface_try_from_wlr_surface(popup->popup->parent) : NULL;
	struct wlr_scene_tree *tree = parent ? parent->data : NULL;
	int x = 0, y = 0;
	if (tree) {
		wlr_scene_node_coords(&tree->node, &x, &y);
	}
	box.x -= x;
	box.y -= y;
	wlr_xdg_popup_unconstrain_from_box(popup->popup, &box);
	wlr_xdg_surface_schedule_configure(popup->popup->base);
}

static void popup_destroy(struct wl_listener *listener, void *data) {
	struct popup *popup = wl_container_of(listener, popup, destroy);
	(void)data;
	wl_list_remove(&popup->commit.link);
	wl_list_remove(&popup->destroy.link);
	free(popup);
}

static void new_popup(struct wl_listener *listener, void *data) {
	struct server *s = wl_container_of(listener, s, new_popup);
	struct wlr_xdg_popup *xdg = data;
	struct popup *popup = calloc(1, sizeof(*popup));
	if (!popup) {
		return;
	}
	popup->popup = xdg;
	popup->server = s;
	/* A layer surface's popup has no parent yet; layers.c adds it to the scene. */
	struct wlr_xdg_surface *parent =
		xdg->parent ? wlr_xdg_surface_try_from_wlr_surface(xdg->parent) : NULL;
	if (parent && parent->data) {
		xdg->base->data = wlr_scene_xdg_surface_create(parent->data, xdg->base);
	}
	popup->commit.notify = popup_commit;
	wl_signal_add(&xdg->base->surface->events.commit, &popup->commit);
	popup->destroy.notify = popup_destroy;
	wl_signal_add(&xdg->events.destroy, &popup->destroy);
}

/* Title bars waste space when every app fills the screen: ask apps not to draw them. */
struct decoration {
	struct wlr_xdg_toplevel_decoration_v1 *decoration;
	struct wl_listener request, commit, destroy;
};

static void decoration_apply(struct decoration *d) {
	if (d->decoration->toplevel->base->initialized) {
		wlr_xdg_toplevel_decoration_v1_set_mode(d->decoration,
			WLR_XDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE);
	}
}

static void decoration_request(struct wl_listener *listener, void *data) {
	struct decoration *d = wl_container_of(listener, d, request);
	(void)data;
	decoration_apply(d);
}

static void decoration_commit(struct wl_listener *listener, void *data) {
	struct decoration *d = wl_container_of(listener, d, commit);
	(void)data;
	if (d->decoration->toplevel->base->initial_commit) {
		decoration_apply(d);
	}
}

static void decoration_destroy(struct wl_listener *listener, void *data) {
	struct decoration *d = wl_container_of(listener, d, destroy);
	(void)data;
	wl_list_remove(&d->request.link);
	wl_list_remove(&d->commit.link);
	wl_list_remove(&d->destroy.link);
	free(d);
}

static void new_decoration(struct wl_listener *listener, void *data) {
	struct wlr_xdg_toplevel_decoration_v1 *decoration = data;
	(void)listener;
	struct decoration *d = calloc(1, sizeof(*d));
	if (!d) {
		return;
	}
	d->decoration = decoration;
	d->request.notify = decoration_request;
	wl_signal_add(&decoration->events.request_mode, &d->request);
	d->commit.notify = decoration_commit;
	wl_signal_add(&decoration->toplevel->base->surface->events.commit, &d->commit);
	d->destroy.notify = decoration_destroy;
	wl_signal_add(&decoration->events.destroy, &d->destroy);
	decoration_apply(d);
}

void apps_init(struct server *s) {
	wl_list_init(&s->apps);
	s->divider = wlr_scene_tree_create(s->app_tree);
	for (int i = 0; i < 2; i++) {
		s->divider_parts[i] = wlr_scene_rect_create(s->divider, 0, 0, (float[]){0, 0, 0, 1});
	}
	s->app_edge = wlr_scene_rect_create(s->app_tree, 0, 0, (float[]){0, 0, 0, 1});
	wlr_scene_node_set_enabled(&s->app_edge->node, false);
	slide_init(&s->app_slide, s, moved, slid);
	divider_colors(s, 0x020804, 0x1f6b3a); /* until the shell says */
	wlr_scene_node_set_enabled(&s->divider->node, false);
	struct wlr_xdg_shell *shell = wlr_xdg_shell_create(s->display, 6);
	s->new_toplevel.notify = new_toplevel;
	wl_signal_add(&shell->events.new_toplevel, &s->new_toplevel);
	s->new_popup.notify = new_popup;
	wl_signal_add(&shell->events.new_popup, &s->new_popup);
	struct wlr_xdg_decoration_manager_v1 *decorations =
		wlr_xdg_decoration_manager_v1_create(s->display);
	s->new_decoration.notify = new_decoration;
	wl_signal_add(&decorations->events.new_toplevel_decoration, &s->new_decoration);
}
