/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef TAUWAY_SERVER_H
#define TAUWAY_SERVER_H

#include <stdbool.h>
#include <stdint.h>
#include <wayland-server-core.h>
#include <wlr/util/box.h>

enum window_mode { WINDOW_NORMAL, WINDOW_MAXIMIZED, WINDOW_FULLSCREEN };
enum { DESKTOP_LAYER_COUNT = 4, WORKSPACE_COUNT = 3 };
struct wlr_seat_client;
struct wlr_seat;
struct wlr_output;
struct wlr_xdg_popup;
struct wlr_output_manager_v1;

struct compositor {
	struct wl_display *display;
	struct wlr_backend *backend;
	struct wlr_renderer *renderer;
	struct wlr_allocator *allocator;
	struct wlr_output_layout *layout;
	struct wlr_scene *scene;
	struct wlr_scene_output_layout *scene_layout;
	struct wlr_scene_tree *desktop_layers[DESKTOP_LAYER_COUNT];
	struct wlr_scene_tree *application_layer, *fullscreen_layer;
	struct wl_listener new_output, new_toplevel, new_popup;
	struct wl_listener new_layer_surface, layout_change;
	struct wl_listener workspace_commit, output_apply, output_test;
	struct wlr_output_manager_v1 *output_manager;
	struct wlr_foreign_toplevel_manager_v1 *foreign_toplevels;
	struct wlr_ext_workspace_group_handle_v1 *workspace_group;
	struct wlr_ext_workspace_handle_v1 *workspace_handles[WORKSPACE_COUNT];
	struct wl_event_source *layer_arrange_idle;
	struct wl_list windows, layer_surfaces, monitors;
	struct window *focused;
	struct input *input;
	unsigned next_window, outputs, workspace;
	bool exit_on_last_output, closing;
};

struct window {
	struct compositor *server;
	struct wlr_xdg_surface *surface;
	struct wlr_xdg_toplevel *toplevel;
	struct wlr_scene_tree *tree;
	struct wl_listener commit, role_destroy, tree_destroy;
	struct wl_listener map, unmap, maximize, fullscreen, move, resize;
	struct wl_listener foreign_title, foreign_app_id, foreign_activate, foreign_close;
	struct wlr_foreign_toplevel_handle_v1 *foreign;
	struct wl_list mapped;
	unsigned workspace;
	bool placed;
	enum window_mode mode;
	struct wlr_box restore;
};

bool setup_outputs(struct compositor *server);
void finish_outputs(struct compositor *server);
bool setup_layers(struct compositor *server);
void finish_layers(struct compositor *server);
void arrange_layers(struct compositor *server);
struct wlr_box usable_output_area(struct compositor *server, struct wlr_output *output);
void set_usable_output_area(struct wlr_output *output, const struct wlr_box *box);
void add_popup(struct wlr_xdg_popup *popup, struct wlr_scene_tree *parent);
bool setup_input(struct compositor *server);
void finish_input(struct compositor *server);
bool apply_input_settings(struct compositor *server);
void focus_window(struct compositor *server, struct window *window);
void focus_workspace(struct compositor *server);
void switch_workspace(struct compositor *server, unsigned workspace, bool move_focused);
struct wlr_seat *compositor_seat(struct compositor *server);
struct wlr_output *pointer_output(struct compositor *server);
bool setup_window_protocols(struct compositor *server);
void finish_window_protocols(struct compositor *server);
void workspace_output_enter(struct compositor *server, struct wlr_output *output);
void publish_window(struct window *window);
void unpublish_window(struct window *window);
void publish_window_focus(struct window *window, bool focused);
void publish_window_mode(struct window *window);
void begin_window_grab(struct window *window, struct wlr_seat_client *seat,
	uint32_t serial, uint32_t edges);
void cancel_window_grab(struct window *window);
void update_window_sizes(struct compositor *server);
void toggle_maximized(struct window *window);

#endif
