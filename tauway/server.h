/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef TAUWAY_SERVER_H
#define TAUWAY_SERVER_H

#include <stdbool.h>
#include <stdint.h>
#include <wayland-server-core.h>
#include <wlr/util/box.h>

enum window_mode { WINDOW_NORMAL, WINDOW_MAXIMIZED, WINDOW_FULLSCREEN };
struct wlr_seat_client;

struct compositor {
	struct wl_display *display;
	struct wlr_backend *backend;
	struct wlr_renderer *renderer;
	struct wlr_allocator *allocator;
	struct wlr_output_layout *layout;
	struct wlr_scene *scene;
	struct wlr_scene_output_layout *scene_layout;
	struct wl_listener new_output, new_toplevel, new_popup;
	struct wl_list windows;
	struct window *focused;
	struct input *input;
	unsigned next_window, outputs;
	bool exit_on_last_output;
};

struct window {
	struct compositor *server;
	struct wlr_xdg_surface *surface;
	struct wlr_xdg_toplevel *toplevel;
	struct wlr_scene_tree *tree;
	struct wl_listener commit, role_destroy, tree_destroy;
	struct wl_listener map, unmap, maximize, fullscreen, move, resize;
	struct wl_list mapped;
	enum window_mode mode;
	struct wlr_box restore;
};

void setup_outputs(struct compositor *server);
bool setup_input(struct compositor *server);
void finish_input(struct compositor *server);
void focus_window(struct compositor *server, struct window *window);
void begin_window_grab(struct window *window, struct wlr_seat_client *seat,
	uint32_t serial, uint32_t edges);
void cancel_window_grab(struct window *window);
void update_window_sizes(struct compositor *server);
void toggle_maximized(struct window *window);

#endif
