/* SPDX-License-Identifier: GPL-2.0-or-later
 * Apps: xdg-shell windows, shown one at a time at the full usable size.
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
	if (s->active && s->active->mapped) {
		take_thumbnail(s->active);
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

static void place(struct app *app) {
	struct server *s = app->server;
	struct wlr_xdg_toplevel *top = app->toplevel;
	if (!top->base->initialized) {
		return;
	}
	struct wlr_box box = s->usable;
	if (top->parent) { /* a dialog: its own size, centred, never larger than the space */
		struct wlr_box *g = &top->base->geometry;
		int w = g->width > box.width ? box.width : g->width;
		int h = g->height > box.height ? box.height : g->height;
		if (w != g->width || h != g->height) {
			wlr_xdg_toplevel_set_size(top, w, h);
		}
		wlr_scene_node_set_position(&app->tree->node,
			box.x + (box.width - w) / 2, box.y + (box.height - h) / 2);
		return;
	}
	if (app->fullscreen && s->output) {
		box.x = box.y = 0;
		wlr_output_effective_resolution(s->output, &box.width, &box.height);
	}
	wlr_xdg_toplevel_set_size(top, box.width, box.height);
	wlr_scene_node_set_position(&app->tree->node, box.x, box.y);
}

void apps_arrange(struct server *s) {
	struct app *app;
	wl_list_for_each(app, &s->apps, link) {
		/* Hidden apps are resized when they are shown: resizing makes them redraw. */
		if (app->mapped && s->active && app_root(app) == s->active) {
			place(app);
		}
	}
	/* A full-screen app covers the bars, but not panels and the keyboard above them. */
	if (s->active && s->active->fullscreen) {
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

static void set_visible(struct app *app, bool visible) {
	struct app *other;
	wl_list_for_each(other, &app->server->apps, link) {
		if (other->mapped && app_root(other) == app) {
			wlr_scene_node_set_enabled(&other->tree->node, visible);
			wlr_xdg_toplevel_set_activated(other->toplevel, visible);
			wlr_xdg_toplevel_set_suspended(other->toplevel, !visible);
		}
	}
	set_oom_score(app, visible ? OOM_FOREGROUND : OOM_BACKGROUND);
}

void app_show(struct server *s, struct app *app) {
	app = app ? app_root(app) : NULL;
	if (app == s->active) {
		return;
	}
	if (s->active) {
		if (s->active->mapped) {
			take_thumbnail(s->active);
		}
		set_visible(s->active, false);
	}
	s->active = app;
	if (app) {
		wl_list_remove(&app->link);
		wl_list_insert(&s->apps, &app->link);
		set_visible(app, true);
	}
	apps_arrange(s);
	apps_detail(s);
	wl_event_loop_add_idle(wl_display_get_event_loop(s->display), detail_again, s);
	app_focus(s);
	ipc_apps(s);
}

static void on_map(struct wl_listener *listener, void *data) {
	struct app *app = wl_container_of(listener, app, map);
	struct server *s = app->server;
	(void)data;
	app->mapped = true;
	struct app *root = app_root(app);
	if (root == s->active) { /* a dialog of the app on screen */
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
	if (s->active == app) {
		s->active = NULL; /* back to the home screen */
		apps_arrange(s);
	}
	app_focus(s);
	ipc_apps(s);
}

static void on_commit(struct wl_listener *listener, void *data) {
	struct app *app = wl_container_of(listener, app, commit);
	struct wlr_xdg_toplevel *top = app->toplevel;
	(void)data;
	if (top->base->initial_commit) {
		wlr_xdg_toplevel_set_wm_capabilities(top, WLR_XDG_TOPLEVEL_WM_CAPABILITIES_FULLSCREEN);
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
	if (s->active == app) {
		s->active = NULL;
	}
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
	if (app->server->active == app) {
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
	struct wlr_box box = s->usable;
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
