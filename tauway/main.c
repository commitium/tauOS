/* SPDX-License-Identifier: GPL-3.0-only */

#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <wayland-server-core.h>
#include <wlr/backend.h>
#include <wlr/backend/headless.h>
#include <wlr/render/allocator.h>
#include <wlr/render/pixman.h>
#include <wlr/types/wlr_compositor.h>
#include <wlr/types/wlr_output_layout.h>
#include <wlr/types/wlr_scene.h>
#include <wlr/types/wlr_subcompositor.h>
#include <wlr/types/wlr_viewporter.h>
#include <wlr/types/wlr_xdg_shell.h>
#include <wlr/util/log.h>

#include "tauos-version.h"
#include "xdg-shell-protocol.h"
#include "server.h"

enum { OUTPUT_WIDTH = 1280, OUTPUT_HEIGHT = 720 };
enum backend_mode { HEADLESS, NESTED, DRM };

static bool fit_window(struct window *window, enum window_mode mode) {
	struct wlr_output_layout *layout = window->server->layout;
	const struct wlr_box *geometry = &window->surface->geometry;
	struct wlr_output *output = wlr_output_layout_output_at(layout,
		window->tree->node.x + geometry->width / 2.0,
		window->tree->node.y + geometry->height / 2.0);
	if (output == NULL) {
		output = wlr_output_layout_get_center_output(layout);
	}
	if (output == NULL) {
		return false;
	}
	struct wlr_box box = usable_output_area(window->server, output);
	if (mode == WINDOW_FULLSCREEN) {
		wlr_output_layout_get_box(layout, output, &box);
	}
	if (box.width <= 0 || box.height <= 0) {
		return false;
	}
	wlr_scene_node_set_position(&window->tree->node, box.x, box.y);
	wlr_xdg_toplevel_set_size(window->toplevel, box.width, box.height);
	return true;
}

void update_window_sizes(struct compositor *server) {
	struct window *window;
	wl_list_for_each(window, &server->windows, mapped) {
		if (window->mode != WINDOW_NORMAL) {
			fit_window(window, window->mode);
		}
	}
}

static void set_window_mode(struct window *window, enum window_mode mode) {
	if (!window->surface->initialized) {
		return;
	}
	enum window_mode previous = window->mode;
	if (previous == WINDOW_NORMAL && mode != WINDOW_NORMAL) {
		window->restore = window->surface->geometry;
		window->restore.x = window->tree->node.x;
		window->restore.y = window->tree->node.y;
	}
	if (mode != WINDOW_NORMAL && !fit_window(window, mode)) {
		wlr_xdg_surface_schedule_configure(window->surface);
		return;
	}
	cancel_window_grab(window);
	window->mode = mode;
	struct wlr_scene_tree *parent = mode == WINDOW_FULLSCREEN ?
		window->server->fullscreen_layer : window->server->application_layer;
	if (window->tree->node.parent != parent) {
		wlr_scene_node_reparent(&window->tree->node, parent);
	}
	wlr_xdg_toplevel_set_maximized(window->toplevel, mode == WINDOW_MAXIMIZED);
	wlr_xdg_toplevel_set_fullscreen(window->toplevel, mode == WINDOW_FULLSCREEN);
	publish_window_mode(window);
	if (mode == WINDOW_NORMAL && previous != WINDOW_NORMAL) {
		struct wlr_box box = window->restore;
		wlr_scene_node_set_position(&window->tree->node, box.x, box.y);
		wlr_xdg_toplevel_set_size(window->toplevel, box.width, box.height);
	}
}

void toggle_maximized(struct window *window) {
	set_window_mode(window, window->mode == WINDOW_MAXIMIZED ? WINDOW_NORMAL : WINDOW_MAXIMIZED);
}

static struct window *find_window(struct compositor *server, struct wlr_xdg_toplevel *toplevel) {
	struct window *window;
	wl_list_for_each(window, &server->windows, mapped) {
		if (window->toplevel == toplevel) {
			return window;
		}
	}
	return NULL;
}

// Center a new window over its parent, or else in the usable area of the output under the
// pointer. Shift it when another window on the workspace already sits at the same spot.
static void place_window(struct window *window) {
	struct compositor *server = window->server;
	const struct wlr_box *geometry = &window->surface->geometry;
	struct window *parent = window->toplevel->parent != NULL ?
		find_window(server, window->toplevel->parent) : NULL;
	struct wlr_box area;
	if (parent != NULL) {
		// The scene places each window's geometry origin at its node position.
		area = parent->surface->geometry;
		area.x = parent->tree->node.x;
		area.y = parent->tree->node.y;
	} else {
		struct wlr_output *output = pointer_output(server);
		if (output == NULL) {
			output = wlr_output_layout_get_center_output(server->layout);
		}
		if (output == NULL) {
			return;
		}
		area = usable_output_area(server, output);
	}
	if (area.width <= 0 || area.height <= 0 || geometry->width <= 0 || geometry->height <= 0) {
		return;
	}
	int x = area.x + (area.width - geometry->width) / 2;
	int y = area.y + (area.height - geometry->height) / 2;
	if (parent == NULL) {
		x = x < area.x ? area.x : x;
		y = y < area.y ? area.y : y;
	}
	for (int attempt = 0; attempt < 8; attempt++) {
		bool taken = false;
		struct window *other;
		wl_list_for_each(other, &server->windows, mapped) {
			if (other != window && other->workspace == server->workspace && other->mode == WINDOW_NORMAL &&
					other->tree->node.x == x && other->tree->node.y == y) {
				taken = true;
				break;
			}
		}
		if (!taken) {
			break;
		}
		x += 24;
		y += 24;
	}
	wlr_scene_node_set_position(&window->tree->node, x, y);
}

static void handle_map(struct wl_listener *listener, void *event) {
	(void)event;
	struct window *window = wl_container_of(listener, window, map);
	if (!window->placed && window->mode == WINDOW_NORMAL) {
		place_window(window);
	}
	window->placed = true;
	window->workspace = window->server->workspace;
	wlr_scene_node_set_enabled(&window->tree->node, true);
	wl_list_insert(&window->server->windows, &window->mapped);
	publish_window(window);
	focus_window(window->server, window);
}

static void handle_unmap(struct wl_listener *listener, void *event) {
	(void)event;
	struct window *window = wl_container_of(listener, window, unmap);
	struct compositor *server = window->server;
	cancel_window_grab(window);
	wl_list_remove(&window->mapped);
	wl_list_init(&window->mapped);
	unpublish_window(window);
	if (server->focused == window) {
		focus_workspace(server);
	}
}

static void handle_window_commit(struct wl_listener *listener, void *event) {
	(void)event;
	struct window *window = wl_container_of(listener, window, commit);
	if (window->surface->initial_commit) {
		wlr_xdg_surface_schedule_configure(window->surface);
		if (window->toplevel != NULL && window->toplevel->requested.fullscreen) {
			set_window_mode(window, WINDOW_FULLSCREEN);
		} else if (window->toplevel != NULL && window->toplevel->requested.maximized) {
			set_window_mode(window, WINDOW_MAXIMIZED);
		}
	}
}

static void handle_maximize(struct wl_listener *listener, void *event) {
	(void)event;
	struct window *window = wl_container_of(listener, window, maximize);
	set_window_mode(window, window->toplevel->requested.maximized ? WINDOW_MAXIMIZED : WINDOW_NORMAL);
}

static void handle_fullscreen(struct wl_listener *listener, void *event) {
	(void)event;
	struct window *window = wl_container_of(listener, window, fullscreen);
	enum window_mode mode = window->toplevel->requested.maximized ? WINDOW_MAXIMIZED : WINDOW_NORMAL;
	set_window_mode(window, window->toplevel->requested.fullscreen ? WINDOW_FULLSCREEN : mode);
}

static void handle_move(struct wl_listener *listener, void *event) {
	struct window *window = wl_container_of(listener, window, move);
	const struct wlr_xdg_toplevel_move_event *request = event;
	begin_window_grab(window, request->seat, request->serial, 0);
}

static void handle_resize(struct wl_listener *listener, void *event) {
	struct window *window = wl_container_of(listener, window, resize);
	const struct wlr_xdg_toplevel_resize_event *request = event;
	begin_window_grab(window, request->seat, request->serial, request->edges);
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
	wl_list_remove(&window->map.link);
	wl_list_remove(&window->unmap.link);
	wl_list_remove(&window->move.link);
	wl_list_remove(&window->resize.link);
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
	wl_list_init(&window->map.link);
	wl_list_init(&window->unmap.link);
	wl_list_init(&window->move.link);
	wl_list_init(&window->resize.link);
	wl_list_init(&window->mapped);
	return window;
}

static void handle_toplevel(struct wl_listener *listener, void *event) {
	struct compositor *server = wl_container_of(listener, server, new_toplevel);
	struct wlr_xdg_toplevel *toplevel = event;
	struct window *window = add_window(toplevel->base, server->application_layer,
		&toplevel->events.destroy);
	if (window == NULL) {
		return;
	}

	int offset = 24 + 24 * (int)(server->next_window++ % 8);
	window->server = server;
	window->toplevel = toplevel;
	window->tree->node.data = window;
	wlr_scene_node_set_position(&window->tree->node, offset, offset);
	window->map.notify = handle_map;
	wl_signal_add(&toplevel->base->surface->events.map, &window->map);
	window->unmap.notify = handle_unmap;
	wl_signal_add(&toplevel->base->surface->events.unmap, &window->unmap);
	window->move.notify = handle_move;
	wl_signal_add(&toplevel->events.request_move, &window->move);
	window->resize.notify = handle_resize;
	wl_signal_add(&toplevel->events.request_resize, &window->resize);
	window->maximize.notify = handle_maximize;
	wl_signal_add(&toplevel->events.request_maximize, &window->maximize);
	window->fullscreen.notify = handle_fullscreen;
	wl_signal_add(&toplevel->events.request_fullscreen, &window->fullscreen);
}

static void handle_popup(struct wl_listener *listener, void *event) {
	(void)listener;
	struct wlr_xdg_popup *popup = event;
	if (popup->parent == NULL) {
		// Layer shell can assign a parent after the popup object is created.
		return;
	}
	struct wlr_xdg_surface *parent_surface = wlr_xdg_surface_try_from_wlr_surface(popup->parent);
	struct window *parent = parent_surface == NULL ? NULL : parent_surface->data;
	if (parent == NULL) {
		wl_resource_post_error(popup->base->client->resource,
			XDG_WM_BASE_ERROR_INVALID_POPUP_PARENT, "Popup requires a managed parent window");
		return;
	}
	add_popup(popup, parent->tree);
}

void add_popup(struct wlr_xdg_popup *popup, struct wlr_scene_tree *parent) {
	add_window(popup->base, parent, &popup->events.destroy);
}

static int stop_display(int signal_number, void *data) {
	(void)signal_number;
	wl_display_terminate(data);
	return 0;
}

static int reload_input(int signal_number, void *data) {
	(void)signal_number;
	apply_input_settings(data);
	return 0;
}

static struct wlr_backend *open_backend(struct wl_event_loop *loop, enum backend_mode mode) {
	if (mode == HEADLESS) {
		return wlr_headless_backend_create(loop);
	}
	const char *backend = "drm,libinput";
	if (mode == NESTED) {
		if (getenv("WAYLAND_DISPLAY") != NULL || getenv("WAYLAND_SOCKET") != NULL) {
			backend = "wayland";
		} else if (getenv("DISPLAY") != NULL) {
			backend = "x11";
		} else {
			fputs("tauway: Nested mode needs WAYLAND_DISPLAY or DISPLAY\n", stderr);
			return NULL;
		}
	}
	if (setenv("WLR_BACKENDS", backend, 1) != 0) {
		perror("tauway: WLR_BACKENDS");
		return NULL;
	}
	return wlr_backend_autocreate(loop, NULL);
}

static int run_compositor(enum backend_mode mode) {
	struct compositor server = { .exit_on_last_output = mode == NESTED };
	struct wl_event_source *interrupt = NULL;
	struct wl_event_source *terminate = NULL;
	struct wl_event_source *hangup = NULL;
	int status = EXIT_FAILURE;

	wl_list_init(&server.new_toplevel.link);
	wl_list_init(&server.new_popup.link);
	wl_list_init(&server.new_output.link);
	wl_list_init(&server.output_apply.link);
	wl_list_init(&server.output_test.link);
	wl_list_init(&server.monitors);
	wl_list_init(&server.new_layer_surface.link);
	wl_list_init(&server.layout_change.link);
	wl_list_init(&server.workspace_commit.link);
	wl_list_init(&server.windows);
	wl_list_init(&server.layer_surfaces);

	wlr_log_init(WLR_INFO, NULL);
	server.display = wl_display_create();
	if (server.display == NULL) {
		fputs("tauway: Could not create the Wayland display\n", stderr);
		return status;
	}

	struct wl_event_loop *loop = wl_display_get_event_loop(server.display);
	server.backend = open_backend(loop, mode);
	if (server.backend == NULL) {
		fputs("tauway: Could not open the selected backend\n", stderr);
		goto cleanup;
	}
	server.renderer = mode == HEADLESS ? wlr_pixman_renderer_create() :
		wlr_renderer_autocreate(server.backend);
	if (server.renderer == NULL) {
		fputs("tauway: Could not initialize the renderer\n", stderr);
		goto cleanup;
	}
	server.allocator = wlr_allocator_autocreate(server.backend, server.renderer);
	server.layout = wlr_output_layout_create(server.display);
	server.scene = wlr_scene_create();
	struct wlr_xdg_shell *shell = wlr_xdg_shell_create(server.display, 2);
	if (server.allocator == NULL || server.layout == NULL || server.scene == NULL ||
			shell == NULL || !wlr_renderer_init_wl_display(server.renderer, server.display) ||
			wlr_compositor_create(server.display, 5, server.renderer) == NULL ||
			wlr_viewporter_create(server.display) == NULL ||
			wlr_subcompositor_create(server.display) == NULL) {
		fputs("tauway: Could not initialize Wayland compositor services\n", stderr);
		goto cleanup;
	}
	server.scene_layout = wlr_scene_attach_output_layout(server.scene, server.layout);
	if (server.scene_layout == NULL || !setup_layers(&server) || !setup_input(&server) ||
			!setup_window_protocols(&server) || !setup_outputs(&server)) {
		fputs("tauway: Could not initialize output layout or input\n", stderr);
		goto cleanup;
	}

	server.new_toplevel.notify = handle_toplevel;
	wl_signal_add(&shell->events.new_toplevel, &server.new_toplevel);
	server.new_popup.notify = handle_popup;
	wl_signal_add(&shell->events.new_popup, &server.new_popup);
	interrupt = wl_event_loop_add_signal(loop, SIGINT, stop_display, server.display);
	terminate = wl_event_loop_add_signal(loop, SIGTERM, stop_display, server.display);
	// SIGHUP reloads $XDG_CONFIG_HOME/tauos/input.ini, which tauShell Settings writes.
	hangup = wl_event_loop_add_signal(loop, SIGHUP, reload_input, &server);
	if (interrupt == NULL || terminate == NULL || hangup == NULL) {
		fputs("tauway: Could not register shutdown handlers\n", stderr);
		goto cleanup;
	}

	if ((mode == HEADLESS && wlr_headless_add_output(server.backend, OUTPUT_WIDTH, OUTPUT_HEIGHT) == NULL) ||
			!wlr_backend_start(server.backend) || server.outputs == 0) {
		fputs("tauway: Could not start a usable output\n", stderr);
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
	server.closing = true;
	wl_display_destroy_clients(server.display);
	finish_window_protocols(&server);
	finish_layers(&server);
	finish_outputs(&server);
	wl_list_remove(&server.new_toplevel.link);
	wl_list_remove(&server.new_popup.link);
	if (interrupt != NULL) {
		wl_event_source_remove(interrupt);
	}
	if (terminate != NULL) {
		wl_event_source_remove(terminate);
	}
	if (hangup != NULL) {
		wl_event_source_remove(hangup);
	}
	finish_input(&server);
	if (server.backend != NULL) {
		wlr_backend_destroy(server.backend);
	}
	if (server.scene != NULL) {
		wlr_scene_node_destroy(&server.scene->tree.node);
	}
	if (server.layout != NULL) {
		wlr_output_layout_destroy(server.layout);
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
	const char *usage = "Usage: tauway --headless | --nested | --drm | --version | --help\n";
	if (argc == 2 && strcmp(argv[1], "--help") == 0) {
		fputs(usage, stdout);
		return EXIT_SUCCESS;
	}
	if (argc == 2 && strcmp(argv[1], "--version") == 0) {
		puts("tauWay " TAUOS_VERSION);
		return EXIT_SUCCESS;
	}
	if (argc == 2 && strcmp(argv[1], "--headless") == 0) {
		return run_compositor(HEADLESS);
	}
	if (argc == 2 && strcmp(argv[1], "--nested") == 0) {
		return run_compositor(NESTED);
	}
	if (argc == 2 && strcmp(argv[1], "--drm") == 0) {
		return run_compositor(DRM);
	}

	fputs(usage, stderr);
	return EXIT_FAILURE;
}
