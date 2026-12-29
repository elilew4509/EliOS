/* SPDX-License-Identifier: GPL-2.0-or-later
 * Layer-shell surfaces: the shell's home screen, bars and panels, and the on-screen keyboard. */
#include "server.h"
#include <time.h>
#include <stdlib.h>
#include <string.h>

struct layer {
	struct wl_list link;
	struct server *server;
	struct wlr_layer_surface_v1 *surface;
	struct wlr_scene_layer_surface_v1 *scene;
	bool is_lock;
	int lifted; /* the keyboard, with an app on its way to the home screen */
	struct wl_listener map, unmap, commit, destroy, new_popup;
};

static void arrange_layers(struct server *s, bool exclusive, struct wlr_box *full, struct wlr_box *usable) {
	for (int i = 3; i >= 0; i--) {
		struct layer *layer;
		wl_list_for_each_reverse(layer, &s->layer_surfaces, link) {
			struct wlr_layer_surface_v1 *surface = layer->surface;
			if (surface->initialized && (int)surface->current.layer == i &&
					(surface->current.exclusive_zone > 0) == exclusive) {
				wlr_scene_layer_surface_v1_configure(layer->scene, full, usable);
				struct wlr_scene_node *node = &layer->scene->tree->node;
				wlr_scene_node_set_position(node, node->x, node->y - layer->lifted);
			}
		}
	}
}

/* The shell's lock screen. Only the shell itself may draw it: a copy by another program would be asked for the PIN. */
static bool is_lock_screen(struct server *s, struct wlr_layer_surface_v1 *surface) {
	pid_t pid;
	wl_client_get_credentials(wl_resource_get_client(surface->resource), &pid, NULL, NULL);
	return surface->namespace && strcmp(surface->namespace, "elios-lock") == 0 &&
		(!s->shell_command || pid == s->shell_pid);
}

/* The topmost panel that asks for the keyboard gets it, else the app. */
static void update_focus(struct server *s) {
	struct wlr_layer_surface_v1 *best = NULL;
	struct layer *layer;
	s->lock_focus = NULL;
	wl_list_for_each(layer, &s->layer_surfaces, link) {
		struct wlr_layer_surface_v1 *surface = layer->surface;
		if (layer->is_lock) {
			s->lock_focus = surface->surface->mapped ? surface : s->lock_focus;
			continue;
		}
		if (surface->surface->mapped && surface->current.keyboard_interactive ==
				ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_EXCLUSIVE &&
				(!best || surface->current.layer > best->current.layer)) {
			best = surface;
		}
	}
	s->layer_focus = best;
	app_focus(s);
}

void arrange(struct server *s) {
	if (!s->output) {
		return;
	}
	struct wlr_box full = {0};
	wlr_output_effective_resolution(s->output, &full.width, &full.height);
	struct wlr_box usable = full;
	arrange_layers(s, true, &full, &usable);
	arrange_layers(s, false, &full, &usable);
	if (!wlr_box_equal(&usable, &s->usable)) {
		s->usable = usable;
	}
	apps_arrange(s);
}

static bool is_keyboard(struct layer *layer) {
	return layer->surface->namespace && strcmp(layer->surface->namespace, "elios-keyboard") == 0;
}

bool keyboard_shown(struct server *s) {
	struct layer *layer;
	wl_list_for_each(layer, &s->layer_surfaces, link) {
		if (is_keyboard(layer) && layer->surface->surface->mapped) {
			return true;
		}
	}
	return false;
}

void layers_lift(struct server *s, int points) {
	struct layer *layer;
	wl_list_for_each(layer, &s->layer_surfaces, link) {
		if (layer->lifted != points && is_keyboard(layer)) {
			struct wlr_scene_node *node = &layer->scene->tree->node;
			wlr_scene_node_set_position(node, node->x, node->y + layer->lifted - points);
			layer->lifted = points;
		}
	}
}

static void on_commit(struct wl_listener *listener, void *data) {
	struct layer *layer = wl_container_of(listener, layer, commit);
	struct server *s = layer->server;
	(void)data;
	uint32_t changed = layer->surface->current.committed;
	if (!layer->surface->initial_commit && !changed) {
		return;
	}
	if (changed & WLR_LAYER_SURFACE_V1_STATE_LAYER && !layer->is_lock) {
		wlr_scene_node_reparent(&layer->scene->tree->node, s->layers[layer->surface->current.layer]);
	}
	arrange(s);
	if (changed & WLR_LAYER_SURFACE_V1_STATE_KEYBOARD_INTERACTIVITY) {
		update_focus(s);
	}
}

static void on_map(struct wl_listener *listener, void *data) {
	struct layer *layer = wl_container_of(listener, layer, map);
	(void)data;
	if (!layer->server->started) {
		struct timespec t;
		clock_gettime(CLOCK_BOOTTIME, &t);
		layer->server->started = t.tv_sec + t.tv_nsec / 1e9;
	}
	arrange(layer->server);
	update_focus(layer->server);
}

static void on_unmap(struct wl_listener *listener, void *data) {
	struct layer *layer = wl_container_of(listener, layer, unmap);
	(void)data;
	arrange(layer->server);
	update_focus(layer->server);
}

static void on_destroy(struct wl_listener *listener, void *data) {
	struct layer *layer = wl_container_of(listener, layer, destroy);
	struct server *s = layer->server;
	(void)data;
	wl_list_remove(&layer->link);
	wl_list_remove(&layer->map.link);
	wl_list_remove(&layer->unmap.link);
	wl_list_remove(&layer->commit.link);
	wl_list_remove(&layer->destroy.link);
	wl_list_remove(&layer->new_popup.link);
	free(layer);
	update_focus(s);
	arrange(s);
}

static void on_new_popup(struct wl_listener *listener, void *data) {
	struct layer *layer = wl_container_of(listener, layer, new_popup);
	struct wlr_xdg_popup *popup = data;
	popup->base->data = wlr_scene_xdg_surface_create(layer->scene->tree, popup->base);
}

static void new_layer_surface(struct wl_listener *listener, void *data) {
	struct server *s = wl_container_of(listener, s, new_layer_surface);
	struct wlr_layer_surface_v1 *surface = data;
	if (!surface->output) {
		surface->output = s->output;
	}
	struct layer *layer = surface->output ? calloc(1, sizeof(*layer)) : NULL;
	if (!layer) {
		wlr_layer_surface_v1_destroy(surface);
		return;
	}
	layer->server = s;
	layer->surface = surface;
	layer->is_lock = is_lock_screen(s, surface);
	layer->scene = wlr_scene_layer_surface_v1_create(
		layer->is_lock ? s->lock_tree : s->layers[surface->pending.layer], surface);
	wl_list_insert(&s->layer_surfaces, &layer->link);
	layer->map.notify = on_map;
	wl_signal_add(&surface->surface->events.map, &layer->map);
	layer->unmap.notify = on_unmap;
	wl_signal_add(&surface->surface->events.unmap, &layer->unmap);
	layer->commit.notify = on_commit;
	wl_signal_add(&surface->surface->events.commit, &layer->commit);
	layer->destroy.notify = on_destroy;
	wl_signal_add(&surface->events.destroy, &layer->destroy);
	layer->new_popup.notify = on_new_popup;
	wl_signal_add(&surface->events.new_popup, &layer->new_popup);
}

void layers_init(struct server *s) {
	wl_list_init(&s->layer_surfaces);
	struct wlr_layer_shell_v1 *shell = wlr_layer_shell_v1_create(s->display, 4);
	s->new_layer_surface.notify = new_layer_surface;
	wl_signal_add(&shell->events.new_surface, &s->new_layer_surface);
}
