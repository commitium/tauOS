/* SPDX-License-Identifier: GPL-3.0-only */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include <wayland-client.h>

#include "wlr-output-management-unstable-v1-client-protocol.h"
#include "xdg-shell-client-protocol.h"

enum { OUTPUT_WIDTH = 1280, OUTPUT_HEIGHT = 720, SIZE = 64, STRIDE = SIZE * 4, BUFFER_SIZE = SIZE * STRIDE };

struct mode_info {
	struct zwlr_output_mode_v1 *mode;
	struct wl_list link;
	int32_t width, height;
};

struct client {
	struct wl_compositor *compositor;
	struct wl_shm *shm;
	struct xdg_wm_base *shell;
	struct zwlr_output_manager_v1 *manager;
	struct zwlr_output_head_v1 *head;
	struct wl_list modes;
	struct zwlr_output_mode_v1 *current;
	int32_t x, y, width, height;
	wl_fixed_t scale;
	bool enabled;
	uint32_t serial, generation;
	int result;
};

struct surface_state {
	bool configured;
	bool presented;
	bool maximized;
	int32_t width, height;
};

static void mode_size(void *data, struct zwlr_output_mode_v1 *mode, int32_t width, int32_t height) {
	(void)mode;
	struct mode_info *info = data;
	info->width = width;
	info->height = height;
}

static void mode_ignore(void *data, struct zwlr_output_mode_v1 *mode) {
	(void)data;
	(void)mode;
}

static void mode_refresh(void *data, struct zwlr_output_mode_v1 *mode, int32_t refresh) {
	(void)data;
	(void)mode;
	(void)refresh;
}

static const struct zwlr_output_mode_v1_listener mode_listener = {
	.size = mode_size, .refresh = mode_refresh, .preferred = mode_ignore, .finished = mode_ignore,
};

static void head_name(void *data, struct zwlr_output_head_v1 *head, const char *name) {
	(void)data;
	(void)head;
	(void)name;
}

static void head_description(void *data, struct zwlr_output_head_v1 *head, const char *description) {
	(void)data;
	(void)head;
	(void)description;
}

static void head_physical_size(void *data, struct zwlr_output_head_v1 *head, int32_t width, int32_t height) {
	(void)data;
	(void)head;
	(void)width;
	(void)height;
}

static void head_mode(void *data, struct zwlr_output_head_v1 *head, struct zwlr_output_mode_v1 *mode) {
	(void)head;
	struct client *client = data;
	struct mode_info *info = calloc(1, sizeof(*info));
	if (info == NULL) {
		return;
	}
	info->mode = mode;
	wl_list_insert(&client->modes, &info->link);
	zwlr_output_mode_v1_add_listener(mode, &mode_listener, info);
}

static void head_enabled(void *data, struct zwlr_output_head_v1 *head, int32_t enabled) {
	(void)head;
	struct client *client = data;
	client->enabled = enabled != 0;
}

static void head_current_mode(void *data, struct zwlr_output_head_v1 *head, struct zwlr_output_mode_v1 *mode) {
	(void)head;
	struct client *client = data;
	client->current = mode;
}

static void head_position(void *data, struct zwlr_output_head_v1 *head, int32_t x, int32_t y) {
	(void)head;
	struct client *client = data;
	client->x = x;
	client->y = y;
}

static void head_transform(void *data, struct zwlr_output_head_v1 *head, int32_t transform) {
	(void)data;
	(void)head;
	(void)transform;
}

static void head_scale(void *data, struct zwlr_output_head_v1 *head, wl_fixed_t scale) {
	(void)head;
	struct client *client = data;
	client->scale = scale;
}

static void head_finished(void *data, struct zwlr_output_head_v1 *head) {
	(void)head;
	struct client *client = data;
	client->head = NULL;
}

static void head_text(void *data, struct zwlr_output_head_v1 *head, const char *text) {
	(void)data;
	(void)head;
	(void)text;
}

static void head_adaptive_sync(void *data, struct zwlr_output_head_v1 *head, uint32_t state) {
	(void)data;
	(void)head;
	(void)state;
}

static const struct zwlr_output_head_v1_listener head_listener = {
	.name = head_name, .description = head_description, .physical_size = head_physical_size,
	.mode = head_mode, .enabled = head_enabled, .current_mode = head_current_mode,
	.position = head_position, .transform = head_transform, .scale = head_scale,
	.finished = head_finished, .make = head_text, .model = head_text,
	.serial_number = head_text, .adaptive_sync = head_adaptive_sync,
};

static void remember_mode(struct client *client) {
	client->width = 0;
	client->height = 0;
	struct mode_info *mode;
	wl_list_for_each(mode, &client->modes, link) {
		if (mode->mode == client->current) {
			client->width = mode->width;
			client->height = mode->height;
		}
	}
}

static void manager_head(void *data, struct zwlr_output_manager_v1 *manager, struct zwlr_output_head_v1 *head) {
	(void)manager;
	struct client *client = data;
	if (client->head != NULL) {
		fprintf(stderr, "Expected a single headless output\n");
		return;
	}
	client->head = head;
	zwlr_output_head_v1_add_listener(head, &head_listener, client);
}

static void manager_done(void *data, struct zwlr_output_manager_v1 *manager, uint32_t serial) {
	(void)manager;
	struct client *client = data;
	client->serial = serial;
	remember_mode(client);
	client->generation++;
}

static void manager_finished(void *data, struct zwlr_output_manager_v1 *manager) {
	(void)manager;
	struct client *client = data;
	client->manager = NULL;
}

static const struct zwlr_output_manager_v1_listener manager_listener = {
	.head = manager_head, .done = manager_done, .finished = manager_finished,
};

static void bind_global(void *data, struct wl_registry *registry, uint32_t name,
		const char *interface, uint32_t version) {
	struct client *client = data;
	if (strcmp(interface, wl_compositor_interface.name) == 0) {
		client->compositor = wl_registry_bind(registry, name, &wl_compositor_interface, 1);
	} else if (strcmp(interface, wl_shm_interface.name) == 0) {
		client->shm = wl_registry_bind(registry, name, &wl_shm_interface, 1);
	} else if (strcmp(interface, xdg_wm_base_interface.name) == 0) {
		client->shell = wl_registry_bind(registry, name, &xdg_wm_base_interface, 1);
	} else if (strcmp(interface, zwlr_output_manager_v1_interface.name) == 0 && client->manager == NULL) {
		uint32_t bound = version < 4 ? version : 4;
		client->manager = wl_registry_bind(registry, name, &zwlr_output_manager_v1_interface, bound);
		zwlr_output_manager_v1_add_listener(client->manager, &manager_listener, client);
	}
}

static void remove_global(void *data, struct wl_registry *registry, uint32_t name) {
	(void)data;
	(void)registry;
	(void)name;
}

static void config_succeeded(void *data, struct zwlr_output_configuration_v1 *config) {
	struct client *client = data;
	client->result = 1;
	zwlr_output_configuration_v1_destroy(config);
}

static void config_failed(void *data, struct zwlr_output_configuration_v1 *config) {
	struct client *client = data;
	client->result = -1;
	zwlr_output_configuration_v1_destroy(config);
}

static void config_cancelled(void *data, struct zwlr_output_configuration_v1 *config) {
	struct client *client = data;
	client->result = -2;
	zwlr_output_configuration_v1_destroy(config);
}

static const struct zwlr_output_configuration_v1_listener config_listener = {
	.succeeded = config_succeeded, .failed = config_failed, .cancelled = config_cancelled,
};

static bool near_scale(wl_fixed_t scale, double expected) {
	double delta = wl_fixed_to_double(scale) - expected;
	return (delta < 0 ? -delta : delta) < 0.01;
}

static bool dispatch_until(struct wl_display *display, const bool *ready) {
	while (!*ready) {
		if (wl_display_dispatch(display) < 0) {
			return false;
		}
	}
	return true;
}

static bool wait_result(struct wl_display *display, struct client *client, int expected) {
	client->result = 0;
	while (client->result == 0) {
		if (wl_display_dispatch(display) < 0) {
			return false;
		}
	}
	return client->result == expected;
}

static bool wait_generation(struct wl_display *display, struct client *client, uint32_t previous) {
	while (client->generation == previous) {
		if (wl_display_dispatch(display) < 0) {
			return false;
		}
	}
	return true;
}

static struct zwlr_output_configuration_v1 *create_configuration(struct client *client) {
	struct zwlr_output_configuration_v1 *config =
		zwlr_output_manager_v1_create_configuration(client->manager, client->serial);
	zwlr_output_configuration_v1_add_listener(config, &config_listener, client);
	return config;
}

static void shell_ping(void *data, struct xdg_wm_base *shell, uint32_t serial) {
	(void)data;
	xdg_wm_base_pong(shell, serial);
}

static void surface_configure(void *data, struct xdg_surface *surface, uint32_t serial) {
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

static bool maximized_size(struct wl_display *display, struct client *client, int32_t width, int32_t height) {
	struct surface_state state = {0};
	struct wl_surface *surface = wl_compositor_create_surface(client->compositor);
	struct xdg_surface *xdg_surface = xdg_wm_base_get_xdg_surface(client->shell, surface);
	struct xdg_toplevel *window = xdg_surface_get_toplevel(xdg_surface);
	static const struct xdg_surface_listener surface_events = { .configure = surface_configure };
	static const struct xdg_toplevel_listener window_events = { .configure = window_configure };
	static const struct wl_callback_listener frame_events = { .done = frame_done };
	xdg_surface_add_listener(xdg_surface, &surface_events, &state);
	xdg_toplevel_add_listener(window, &window_events, &state);
	wl_surface_commit(surface);
	if (!dispatch_until(display, &state.configured)) {
		return false;
	}
	struct wl_buffer *buffer = create_buffer(client->shm);
	if (buffer == NULL) {
		return false;
	}
	struct wl_callback *frame = wl_surface_frame(surface);
	wl_callback_add_listener(frame, &frame_events, &state);
	wl_surface_attach(surface, buffer, 0, 0);
	wl_surface_commit(surface);
	if (!dispatch_until(display, &state.presented)) {
		return false;
	}
	xdg_toplevel_set_maximized(window);
	while (!state.maximized) {
		if (wl_display_dispatch(display) < 0) {
			return false;
		}
	}
	bool matched = state.width == width && state.height == height;
	if (!matched) {
		fprintf(stderr, "Maximized logical size %dx%d, expected %dx%d\n",
			state.width, state.height, width, height);
	}
	xdg_toplevel_destroy(window);
	xdg_surface_destroy(xdg_surface);
	wl_surface_destroy(surface);
	wl_buffer_destroy(buffer);
	return matched;
}

int main(void) {
	struct client client = { .scale = wl_fixed_from_double(1) };
	wl_list_init(&client.modes);
	struct wl_display *display = wl_display_connect(NULL);
	if (display == NULL) {
		perror("wl_display_connect");
		return EXIT_FAILURE;
	}
	struct wl_registry *registry = wl_display_get_registry(display);
	static const struct wl_registry_listener registry_listener = { bind_global, remove_global };
	wl_registry_add_listener(registry, &registry_listener, &client);
	int status = EXIT_FAILURE;
	if (wl_display_roundtrip(display) < 0 || client.compositor == NULL || client.shm == NULL ||
			client.shell == NULL || client.manager == NULL) {
		fputs("Required Wayland globals are unavailable\n", stderr);
		goto done;
	}
	static const struct xdg_wm_base_listener shell_listener = { .ping = shell_ping };
	xdg_wm_base_add_listener(client.shell, &shell_listener, NULL);
	if (!wait_generation(display, &client, 0) || client.head == NULL) {
		fputs("The compositor did not publish an output head\n", stderr);
		goto done;
	}
	if (!client.enabled || client.x != 0 || client.y != 0 || !near_scale(client.scale, 1) ||
			client.width != OUTPUT_WIDTH || client.height != OUTPUT_HEIGHT) {
		fprintf(stderr, "Unexpected initial output %dx%d at %d,%d scale %g enabled %d\n",
			client.width, client.height, client.x, client.y, wl_fixed_to_double(client.scale), client.enabled);
		goto done;
	}

	uint32_t generation = client.generation;
	{
		struct zwlr_output_configuration_v1 *config = create_configuration(&client);
		struct zwlr_output_configuration_head_v1 *head =
			zwlr_output_configuration_v1_enable_head(config, client.head);
		zwlr_output_configuration_head_v1_set_position(head, 15, 25);
		zwlr_output_configuration_v1_test(config);
		if (!wait_result(display, &client, 1) || client.generation != generation ||
				client.x != 0 || client.y != 0) {
			fputs("A tested position change was applied or rejected\n", stderr);
			goto done;
		}
	}
	{
		struct zwlr_output_configuration_v1 *config = create_configuration(&client);
		zwlr_output_configuration_v1_disable_head(config, client.head);
		zwlr_output_configuration_v1_apply(config);
		if (!wait_result(display, &client, -1) || !client.enabled || client.generation != generation) {
			fputs("Disabling the only output was accepted\n", stderr);
			goto done;
		}
	}
	{
		struct zwlr_output_configuration_v1 *config = create_configuration(&client);
		struct zwlr_output_configuration_head_v1 *head =
			zwlr_output_configuration_v1_enable_head(config, client.head);
		zwlr_output_configuration_head_v1_set_scale(head, wl_fixed_from_double(2));
		zwlr_output_configuration_head_v1_set_position(head, 40, 10);
		zwlr_output_configuration_v1_apply(config);
		if (!wait_result(display, &client, 1) || !wait_generation(display, &client, generation) ||
				!near_scale(client.scale, 2) || client.x != 40 || client.y != 10 ||
				client.width != OUTPUT_WIDTH || client.height != OUTPUT_HEIGHT) {
			fprintf(stderr, "Scale and position were not applied: %dx%d at %d,%d scale %g\n",
				client.width, client.height, client.x, client.y, wl_fixed_to_double(client.scale));
			goto done;
		}
	}
	if (!maximized_size(display, &client, OUTPUT_WIDTH / 2, OUTPUT_HEIGHT / 2)) {
		goto done;
	}

	generation = client.generation;
	{
		struct zwlr_output_configuration_v1 *config = create_configuration(&client);
		struct zwlr_output_configuration_head_v1 *head =
			zwlr_output_configuration_v1_enable_head(config, client.head);
		zwlr_output_configuration_head_v1_set_scale(head, wl_fixed_from_double(1));
		zwlr_output_configuration_head_v1_set_position(head, 0, 0);
		zwlr_output_configuration_v1_apply(config);
		if (!wait_result(display, &client, 1) || !wait_generation(display, &client, generation) ||
				!near_scale(client.scale, 1) || client.x != 0 || client.y != 0) {
			fputs("Could not restore the original output configuration\n", stderr);
			goto done;
		}
	}
	puts("Configured headless output scale and position");
	status = EXIT_SUCCESS;

done:
	wl_display_disconnect(display);
	return status;
}
