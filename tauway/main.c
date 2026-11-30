/* SPDX-License-Identifier: GPL-3.0-only */

#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <wayland-server-core.h>
#include <wlr/backend/headless.h>
#include <wlr/render/allocator.h>
#include <wlr/render/pixman.h>
#include <wlr/types/wlr_compositor.h>
#include <wlr/types/wlr_output_layout.h>
#include <wlr/types/wlr_scene.h>
#include <wlr/types/wlr_subcompositor.h>
#include <wlr/types/wlr_xdg_shell.h>
#include <wlr/util/log.h>

#include "tauos-version.h"
#include "xdg-shell-protocol.h"

enum { OUTPUT_WIDTH = 1280, OUTPUT_HEIGHT = 720 };

struct compositor {
	struct wl_display *display;
	struct wlr_backend *backend;
	struct wlr_renderer *renderer;
	struct wlr_allocator *allocator;
	struct wlr_output_layout *layout;
	struct wlr_scene *scene;
	struct wlr_scene_output *scene_output;
	struct wl_listener frame;
	struct wl_listener new_toplevel;
	struct wl_listener new_popup;
	unsigned next_window;
};

struct window {
	struct wlr_xdg_surface *surface;
	struct wlr_scene_tree *tree;
	struct wl_listener commit;
	struct wl_listener role_destroy;
	struct wl_listener tree_destroy;
	struct wl_listener maximize;
	struct wl_listener fullscreen;
};

static void handle_frame(struct wl_listener *listener, void *event) {
	(void)event;
	struct compositor *server = wl_container_of(listener, server, frame);
	if (!wlr_scene_output_commit(server->scene_output, NULL)) {
		fputs("tauway: Could not render the virtual output\n", stderr);
		return;
	}

	struct timespec now;
	if (clock_gettime(CLOCK_MONOTONIC, &now) == 0) {
		wlr_scene_output_send_frame_done(server->scene_output, &now);
	}
}

static bool setup_output(struct compositor *server) {
	/* Create the output before starting the backend or accepting clients. */
	struct wlr_output *output =
		wlr_headless_add_output(server->backend, OUTPUT_WIDTH, OUTPUT_HEIGHT);
	if (output == NULL ||
			!wlr_output_init_render(output, server->allocator, server->renderer)) {
		return false;
	}

	struct wlr_output_state state;
	wlr_output_state_init(&state);
	wlr_output_state_set_enabled(&state, true);
	bool enabled = wlr_output_commit_state(output, &state);
	wlr_output_state_finish(&state);
	if (!enabled || wlr_output_layout_add_auto(server->layout, output) == NULL) {
		return false;
	}

	/* The fixed virtual output and scene both use origin (0, 0). */
	server->scene_output = wlr_scene_output_create(server->scene, output);
	if (server->scene_output == NULL) {
		return false;
	}
	server->frame.notify = handle_frame;
	wl_signal_add(&output->events.frame, &server->frame);
	return true;
}

static void handle_window_commit(struct wl_listener *listener, void *event) {
	(void)event;
	struct window *window = wl_container_of(listener, window, commit);
	if (window->surface->initial_commit) {
		wlr_xdg_surface_schedule_configure(window->surface);
	}
}

static void handle_maximize(struct wl_listener *listener, void *event) {
	(void)event;
	struct window *window = wl_container_of(listener, window, maximize);
	/* A configure acknowledges the request with the current window state. */
	if (window->surface->initialized) {
		wlr_xdg_surface_schedule_configure(window->surface);
	}
}

static void handle_fullscreen(struct wl_listener *listener, void *event) {
	(void)event;
	struct window *window = wl_container_of(listener, window, fullscreen);
	if (window->surface->initialized) {
		wlr_xdg_surface_schedule_configure(window->surface);
	}
}

static void handle_window_tree_destroy(struct wl_listener *listener, void *event) {
	(void)event;
	struct window *window = wl_container_of(listener, window, tree_destroy);
	window->surface->data = NULL;
	wl_list_remove(&window->commit.link);
	wl_list_remove(&window->role_destroy.link);
	wl_list_remove(&window->tree_destroy.link);
	wl_list_remove(&window->maximize.link);
	wl_list_remove(&window->fullscreen.link);
	free(window);
}

static void handle_role_destroy(struct wl_listener *listener, void *event) {
	(void)event;
	struct window *window = wl_container_of(listener, window, role_destroy);
	wlr_scene_node_destroy(&window->tree->node);
}

static struct window *add_window(struct wlr_xdg_surface *surface,
		struct wlr_scene_tree *parent, struct wl_signal *role_destroy) {
	struct window *window = calloc(1, sizeof(*window));
	if (window == NULL) {
		wl_resource_post_no_memory(surface->resource);
		return NULL;
	}

	window->surface = surface;
	window->tree = wlr_scene_xdg_surface_create(parent, surface);
	if (window->tree == NULL) {
		wl_resource_post_no_memory(surface->resource);
		free(window);
		return NULL;
	}

	surface->data = window;
	window->commit.notify = handle_window_commit;
	wl_signal_add(&surface->surface->events.commit, &window->commit);
	window->tree_destroy.notify = handle_window_tree_destroy;
	wl_signal_add(&window->tree->node.events.destroy, &window->tree_destroy);
	window->role_destroy.notify = handle_role_destroy;
	wl_signal_add(role_destroy, &window->role_destroy);
	wl_list_init(&window->maximize.link);
	wl_list_init(&window->fullscreen.link);
	return window;
}

static void handle_toplevel(struct wl_listener *listener, void *event) {
	struct compositor *server = wl_container_of(listener, server, new_toplevel);
	struct wlr_xdg_toplevel *toplevel = event;
	struct window *window = add_window(toplevel->base, &server->scene->tree,
		&toplevel->events.destroy);
	if (window == NULL) {
		return;
	}

	int offset = 24 + 24 * (int)(server->next_window++ % 8);
	wlr_scene_node_set_position(&window->tree->node, offset, offset);
	window->maximize.notify = handle_maximize;
	wl_signal_add(&toplevel->events.request_maximize, &window->maximize);
	window->fullscreen.notify = handle_fullscreen;
	wl_signal_add(&toplevel->events.request_fullscreen, &window->fullscreen);
}

static void handle_popup(struct wl_listener *listener, void *event) {
	(void)listener;
	struct wlr_xdg_popup *popup = event;
	struct wlr_xdg_surface *parent_surface = popup->parent == NULL ? NULL :
		wlr_xdg_surface_try_from_wlr_surface(popup->parent);
	struct window *parent = parent_surface == NULL ? NULL : parent_surface->data;
	if (parent == NULL) {
		wl_resource_post_error(popup->base->client->resource,
			XDG_WM_BASE_ERROR_INVALID_POPUP_PARENT, "Popup requires a managed parent window");
		return;
	}
	add_window(popup->base, parent->tree, &popup->events.destroy);
}

static int stop_display(int signal_number, void *data) {
	(void)signal_number;
	wl_display_terminate(data);
	return 0;
}

static int run_headless(void) {
	struct compositor server = {0};
	struct wl_event_source *interrupt = NULL;
	struct wl_event_source *terminate = NULL;
	int status = EXIT_FAILURE;

	wl_list_init(&server.new_toplevel.link);
	wl_list_init(&server.new_popup.link);

	wlr_log_init(WLR_INFO, NULL);
	server.display = wl_display_create();
	if (server.display == NULL) {
		fputs("tauway: Could not create the Wayland display\n", stderr);
		return status;
	}

	struct wl_event_loop *loop = wl_display_get_event_loop(server.display);
	server.backend = wlr_headless_backend_create(loop);
	server.renderer = wlr_pixman_renderer_create();
	if (server.backend == NULL || server.renderer == NULL) {
		fputs("tauway: Could not initialize headless rendering\n", stderr);
		goto cleanup;
	}

	server.allocator = wlr_allocator_autocreate(server.backend, server.renderer);
	server.layout = wlr_output_layout_create(server.display);
	server.scene = wlr_scene_create();
	struct wlr_xdg_shell *shell = wlr_xdg_shell_create(server.display, 2);
	if (server.allocator == NULL || server.layout == NULL || server.scene == NULL ||
			shell == NULL || !wlr_renderer_init_wl_display(server.renderer, server.display) ||
			wlr_compositor_create(server.display, 5, server.renderer) == NULL ||
			wlr_subcompositor_create(server.display) == NULL) {
		fputs("tauway: Could not initialize Wayland compositor services\n", stderr);
		goto cleanup;
	}

	server.new_toplevel.notify = handle_toplevel;
	wl_signal_add(&shell->events.new_toplevel, &server.new_toplevel);
	server.new_popup.notify = handle_popup;
	wl_signal_add(&shell->events.new_popup, &server.new_popup);
	interrupt = wl_event_loop_add_signal(loop, SIGINT, stop_display, server.display);
	terminate = wl_event_loop_add_signal(loop, SIGTERM, stop_display, server.display);
	if (interrupt == NULL || terminate == NULL) {
		fputs("tauway: Could not register shutdown handlers\n", stderr);
		goto cleanup;
	}

	if (!setup_output(&server) || !wlr_backend_start(server.backend)) {
		fprintf(stderr, "tauway: Could not start the %dx%d virtual output\n",
			OUTPUT_WIDTH, OUTPUT_HEIGHT);
		goto cleanup;
	}

	const char *socket = wl_display_add_socket_auto(server.display);
	if (socket == NULL) {
		fputs("tauway: Could not open a socket in XDG_RUNTIME_DIR\n", stderr);
		goto cleanup;
	}
	if (printf("WAYLAND_DISPLAY=%s\n", socket) < 0 || fflush(stdout) == EOF) {
		fputs("tauway: Could not announce the Wayland socket\n", stderr);
		goto cleanup;
	}
	wl_display_run(server.display);
	status = EXIT_SUCCESS;

cleanup:
	wl_display_destroy_clients(server.display);
	wl_list_remove(&server.new_toplevel.link);
	wl_list_remove(&server.new_popup.link);
	if (interrupt != NULL) {
		wl_event_source_remove(interrupt);
	}
	if (terminate != NULL) {
		wl_event_source_remove(terminate);
	}
	if (server.scene_output != NULL) {
		wl_list_remove(&server.frame.link);
	}
	if (server.scene != NULL) {
		wlr_scene_node_destroy(&server.scene->tree.node);
	}
	if (server.layout != NULL) {
		wlr_output_layout_destroy(server.layout);
	}
	if (server.backend != NULL) {
		wlr_backend_destroy(server.backend);
	}
	if (server.allocator != NULL) {
		wlr_allocator_destroy(server.allocator);
	}
	if (server.renderer != NULL) {
		wlr_renderer_destroy(server.renderer);
	}
	wl_display_destroy(server.display);
	return status;
}

int main(int argc, char **argv) {
	const char *usage = "Usage: tauway --headless | --version | --help\n";
	if (argc == 2 && strcmp(argv[1], "--help") == 0) {
		fputs(usage, stdout);
		return EXIT_SUCCESS;
	}
	if (argc == 2 && strcmp(argv[1], "--version") == 0) {
		puts("tauWay " TAUOS_VERSION);
		return EXIT_SUCCESS;
	}
	if (argc == 2 && strcmp(argv[1], "--headless") == 0) {
		return run_headless();
	}

	fputs(usage, stderr);
	return EXIT_FAILURE;
}
