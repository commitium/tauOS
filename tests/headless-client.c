/* SPDX-License-Identifier: GPL-3.0-only */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include <wayland-client.h>

#include "xdg-shell-client-protocol.h"

enum { SIZE = 64, STRIDE = SIZE * 4, BUFFER_SIZE = SIZE * STRIDE };

struct client {
	struct wl_compositor *compositor;
	struct wl_shm *shm;
	struct xdg_wm_base *shell;
};

struct surface_state {
	bool configured;
	bool presented;
	bool maximized;
	int32_t width, height;
};

static void bind_global(void *data, struct wl_registry *registry, uint32_t name,
		const char *interface, uint32_t version) {
	(void)version;
	struct client *client = data;
	if (strcmp(interface, wl_compositor_interface.name) == 0) {
		client->compositor = wl_registry_bind(registry, name, &wl_compositor_interface, 1);
	} else if (strcmp(interface, wl_shm_interface.name) == 0) {
		client->shm = wl_registry_bind(registry, name, &wl_shm_interface, 1);
	} else if (strcmp(interface, xdg_wm_base_interface.name) == 0) {
		client->shell = wl_registry_bind(registry, name, &xdg_wm_base_interface, 1);
	}
}

static void remove_global(void *data, struct wl_registry *registry, uint32_t name) {
	(void)data;
	(void)registry;
	(void)name;
}

static void configure(void *data, struct xdg_surface *surface, uint32_t serial) {
	struct surface_state *state = data;
	xdg_surface_ack_configure(surface, serial);
	state->configured = true;
}

static void frame_done(void *data, struct wl_callback *callback, uint32_t time) {
	(void)time;
	struct surface_state *state = data;
	wl_callback_destroy(callback);
	state->presented = true;
}

static void window_configure(void *data, struct xdg_toplevel *window, int32_t width,
		int32_t height, struct wl_array *states) {
	(void)window;
	struct surface_state *state = data;
	state->width = width;
	state->height = height;
	state->maximized = false;
	uint32_t *flag;
	wl_array_for_each(flag, states) {
		if (*flag == XDG_TOPLEVEL_STATE_MAXIMIZED) {
			state->maximized = true;
		}
	}
}

static bool check_maximize(struct wl_display *display, struct xdg_toplevel *window,
		struct surface_state *state, bool maximize, long expected_height) {
	if (maximize) {
		xdg_toplevel_set_maximized(window);
	} else {
		xdg_toplevel_unset_maximized(window);
	}
	while (state->maximized != maximize && wl_display_dispatch(display) >= 0) {
	}
	return state->maximized == maximize &&
		(maximize ? state->width > SIZE && state->height > SIZE :
			state->width == SIZE && state->height == SIZE) &&
		(!maximize || expected_height == 0 || state->height == expected_height);
}

static struct wl_buffer *create_buffer(struct wl_shm *shm) {
	FILE *backing = tmpfile();
	if (backing == NULL) {
		return NULL;
	}
	int fd = fileno(backing);
	struct wl_buffer *buffer = NULL;
	if (ftruncate(fd, BUFFER_SIZE) == 0) {
		uint32_t *pixels = mmap(NULL, BUFFER_SIZE, PROT_WRITE, MAP_SHARED, fd, 0);
		if (pixels != MAP_FAILED) {
			for (size_t i = 0; i < SIZE * SIZE; i++) {
				pixels[i] = 0xff307da0;
			}
			munmap(pixels, BUFFER_SIZE);
			struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, BUFFER_SIZE);
			buffer = wl_shm_pool_create_buffer(pool, 0, SIZE, SIZE, STRIDE, WL_SHM_FORMAT_XRGB8888);
			wl_shm_pool_destroy(pool);
		}
	}
	fclose(backing);
	return buffer;
}

static bool submit_frame(struct wl_display *display, struct wl_surface *surface,
		struct xdg_surface *xdg_surface, struct wl_buffer *buffer, struct surface_state *state) {
	static const struct xdg_surface_listener surface_events = { .configure = configure };
	static const struct wl_callback_listener frame_events = { .done = frame_done };
	xdg_surface_add_listener(xdg_surface, &surface_events, state);
	/* The first commit establishes the role before attaching a buffer. */
	wl_surface_commit(surface);
	while (!state->configured && wl_display_dispatch(display) >= 0) {
	}
	if (!state->configured) {
		fputs("The compositor did not configure the surface\n", stderr);
		return false;
	}

	struct wl_callback *frame = wl_surface_frame(surface);
	wl_callback_add_listener(frame, &frame_events, state);
	wl_surface_attach(surface, buffer, 0, 0);
	wl_surface_damage(surface, 0, 0, SIZE, SIZE);
	wl_surface_commit(surface);
	while (!state->presented && wl_display_dispatch(display) >= 0) {
	}
	if (!state->presented) {
		fputs("The compositor did not deliver a frame callback\n", stderr);
	}
	return state->presented;
}

int main(int argc, char **argv) {
	long expected_height = argc > 1 ? strtol(argv[1], NULL, 10) : 0;
	struct client client = {0};
	struct surface_state window_state = {0};
	struct surface_state popup_state = {0};
	const struct wl_registry_listener registry_events = {
		.global = bind_global,
		.global_remove = remove_global,
	};
	struct wl_display *display = wl_display_connect(NULL);
	if (display == NULL) {
		perror("wl_display_connect");
		return EXIT_FAILURE;
	}

	int status = EXIT_FAILURE;
	struct wl_registry *registry = wl_display_get_registry(display);
	wl_registry_add_listener(registry, &registry_events, &client);
	if (wl_display_roundtrip(display) < 0 || client.compositor == NULL ||
			client.shm == NULL || client.shell == NULL) {
		fputs("Required Wayland globals are unavailable\n", stderr);
		goto disconnect;
	}

	struct wl_buffer *buffer = create_buffer(client.shm);
	if (buffer == NULL) {
		perror("create shared-memory buffer");
		goto disconnect;
	}
	struct wl_surface *surface = wl_compositor_create_surface(client.compositor);
	struct xdg_surface *xdg_surface = xdg_wm_base_get_xdg_surface(client.shell, surface);
	struct xdg_toplevel *window = xdg_surface_get_toplevel(xdg_surface);
	static const struct xdg_toplevel_listener window_events = { .configure = window_configure };
	xdg_toplevel_add_listener(window, &window_events, &window_state);
	if (!submit_frame(display, surface, xdg_surface, buffer, &window_state)) {
		goto disconnect;
	}
	if (!check_maximize(display, window, &window_state, true, expected_height) ||
			!check_maximize(display, window, &window_state, false, 0)) {
		fprintf(stderr, "Unexpected maximize or restore geometry: %dx%d (expected maximize height %ld)\n",
			window_state.width, window_state.height, expected_height);
		goto disconnect;
	}

	struct wl_surface *popup_surface = wl_compositor_create_surface(client.compositor);
	struct xdg_surface *popup_xdg = xdg_wm_base_get_xdg_surface(client.shell, popup_surface);
	struct xdg_positioner *positioner = xdg_wm_base_create_positioner(client.shell);
	xdg_positioner_set_size(positioner, SIZE, SIZE);
	xdg_positioner_set_anchor_rect(positioner, 0, 0, SIZE, SIZE);
	struct xdg_popup *popup = xdg_surface_get_popup(popup_xdg, xdg_surface, positioner);
	xdg_positioner_destroy(positioner);
	struct wl_buffer *popup_buffer = create_buffer(client.shm);
	if (popup_buffer == NULL) {
		perror("create popup shared-memory buffer");
		goto disconnect;
	}
	if (!submit_frame(display, popup_surface, popup_xdg, popup_buffer, &popup_state)) {
		goto disconnect;
	}

	xdg_popup_destroy(popup);
	xdg_surface_destroy(popup_xdg);
	wl_surface_destroy(popup_surface);
	wl_buffer_destroy(popup_buffer);
	xdg_toplevel_destroy(window);
	xdg_surface_destroy(xdg_surface);
	wl_surface_destroy(surface);
	wl_buffer_destroy(buffer);
	xdg_wm_base_destroy(client.shell);
	wl_shm_destroy(client.shm);
	wl_compositor_destroy(client.compositor);
	wl_registry_destroy(registry);
	if (wl_display_roundtrip(display) >= 0) {
		puts("Received frame callbacks for an xdg-toplevel and its popup");
		status = EXIT_SUCCESS;
	}

disconnect:
	wl_display_disconnect(display);
	return status;
}
