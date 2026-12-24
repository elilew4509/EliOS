/* SPDX-License-Identifier: GPL-2.0-or-later
 * Guests: apps that are not part of EliOS. The shell starts them in a sandbox (shell/src/sandbox.cpp) in which only
 * this second Wayland socket exists. Through it they can show windows and be touched, but not take pictures of the
 * screen, type into other apps, watch the clipboard or draw panels. What is not listed here is hidden from them. */
#define _GNU_SOURCE
#include "server.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

struct guest {
	struct wl_list link;
	struct wl_client *client;
	struct wl_listener destroy;
};

static const char *const allowed[] = {
	"wl_compositor", "wl_subcompositor", "wl_shm", "wl_seat", "wl_output", "wl_data_device_manager",
	"xdg_wm_base", "zxdg_decoration_manager_v1", "zxdg_output_manager_v1", "zwp_text_input_manager_v3",
	"zwp_primary_selection_device_manager_v1", "wp_viewporter", "wp_fractional_scale_manager_v1",
	"wp_single_pixel_buffer_manager_v1", "wp_presentation", "zwp_idle_inhibit_manager_v1",
};

static bool may_see(const struct wl_client *client, const struct wl_global *global, void *data) {
	struct server *s = data;
	struct guest *guest;
	wl_list_for_each(guest, &s->guests, link) {
		if (guest->client != client) {
			continue;
		}
		const char *name = wl_global_get_interface(global)->name;
		for (size_t i = 0; i < sizeof(allowed) / sizeof(*allowed); i++) {
			if (strcmp(name, allowed[i]) == 0) {
				return true;
			}
		}
		return false;
	}
	return true;
}

static void on_guest_gone(struct wl_listener *listener, void *data) {
	struct guest *guest = wl_container_of(listener, guest, destroy);
	(void)data;
	wl_list_remove(&guest->link);
	wl_list_remove(&guest->destroy.link);
	free(guest);
}

static int on_guest(int fd, uint32_t mask, void *data) {
	struct server *s = data;
	(void)mask;
	int cfd = accept4(fd, NULL, NULL, SOCK_CLOEXEC);
	struct guest *guest = cfd >= 0 ? calloc(1, sizeof(*guest)) : NULL;
	/* Listed before it can ask for anything: requests are read later, from the event loop. */
	guest = guest && (guest->client = wl_client_create(s->display, cfd)) ? guest : (free(guest), NULL);
	if (!guest) {
		if (cfd >= 0) {
			close(cfd);
		}
		return 0;
	}
	guest->destroy.notify = on_guest_gone;
	wl_client_add_destroy_listener(guest->client, &guest->destroy);
	wl_list_insert(&s->guests, &guest->link);
	return 0;
}

bool guests_init(struct server *s, const char *display) {
	wl_list_init(&s->guests);
	wl_display_set_global_filter(s->display, may_see, s);
	struct sockaddr_un address = {.sun_family = AF_UNIX};
	int n = snprintf(address.sun_path, sizeof(address.sun_path), "%s/elios-%s.guests", getenv("XDG_RUNTIME_DIR"), display);
	if (n < 0 || n >= (int)sizeof(address.sun_path)) {
		return false;
	}
	int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
	unlink(address.sun_path); /* from a dead compositor: we hold the display of this name */
	mode_t before = umask(0177);
	bool ok = fd >= 0 && bind(fd, (struct sockaddr *)&address, sizeof(address)) == 0 && listen(fd, 16) == 0;
	umask(before);
	if (!ok) {
		return false;
	}
	memcpy(s->guests_path, address.sun_path, sizeof(s->guests_path));
	setenv("ELIOS_GUEST_DISPLAY", s->guests_path, true);
	return wl_event_loop_add_fd(wl_display_get_event_loop(s->display), fd, WL_EVENT_READABLE, on_guest, s) != NULL;
}

void guests_finish(struct server *s) {
	if (s->guests_path[0]) {
		unlink(s->guests_path);
	}
}
