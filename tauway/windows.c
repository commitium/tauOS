/* SPDX-License-Identifier: GPL-3.0-only */
#include <wlr/types/wlr_ext_workspace_v1.h>
#include <wlr/types/wlr_foreign_toplevel_management_v1.h>
#include <wlr/types/wlr_scene.h>
#include <wlr/types/wlr_seat.h>
#include <wlr/types/wlr_xdg_shell.h>

#include "server.h"

static void show_workspace(struct compositor *server, unsigned target, struct window *preferred) {
	if (server->workspace != target) {
		if (server->focused != NULL) {
			cancel_window_grab(server->focused);
		}
		wlr_ext_workspace_handle_v1_set_active(server->workspace_handles[server->workspace], false);
		server->workspace = target;
		wlr_ext_workspace_handle_v1_set_active(server->workspace_handles[target], true);
		struct window *window;
		wl_list_for_each(window, &server->windows, mapped) {
			wlr_scene_node_set_enabled(&window->tree->node, window->workspace == target);
		}
		wlr_seat_pointer_notify_clear_focus(compositor_seat(server));
	}
	if (preferred != NULL) {
		focus_window(server, preferred);
	} else {
		focus_workspace(server);
	}
}

void switch_workspace(struct compositor *server, unsigned target, bool move_focused) {
	struct window *window = move_focused ? server->focused : NULL;
	if (window != NULL) {
		window->workspace = target;
	}
	show_workspace(server, target, window);
}

static void workspace_commit(struct wl_listener *listener, void *event) {
	struct compositor *server = wl_container_of(listener, server, workspace_commit);
	const struct wlr_ext_workspace_v1_commit_event *commit = event;
	struct wlr_ext_workspace_v1_request *request;
	wl_list_for_each(request, commit->requests, link) {
		if (request->type != WLR_EXT_WORKSPACE_V1_REQUEST_ACTIVATE) {
			continue;
		}
		for (unsigned i = 0; i < WORKSPACE_COUNT; i++) {
			if (request->activate.workspace == server->workspace_handles[i]) {
				switch_workspace(server, i, false);
				break;
			}
		}
	}
}

bool setup_window_protocols(struct compositor *server) {
	server->foreign_toplevels = wlr_foreign_toplevel_manager_v1_create(server->display);
	struct wlr_ext_workspace_manager_v1 *manager =
		wlr_ext_workspace_manager_v1_create(server->display, 1);
	if (server->foreign_toplevels == NULL || manager == NULL) {
		return false;
	}
	server->workspace_group = wlr_ext_workspace_group_handle_v1_create(manager, 0);
	if (server->workspace_group == NULL) {
		return false;
	}
	const char *names[WORKSPACE_COUNT] = {"1", "2", "3"};
	for (unsigned i = 0; i < WORKSPACE_COUNT; i++) {
		struct wlr_ext_workspace_handle_v1 *workspace = wlr_ext_workspace_handle_v1_create(
			manager, names[i], EXT_WORKSPACE_HANDLE_V1_WORKSPACE_CAPABILITIES_ACTIVATE);
		if (workspace == NULL) {
			return false;
		}
		wlr_ext_workspace_handle_v1_set_group(workspace, server->workspace_group);
		wlr_ext_workspace_handle_v1_set_name(workspace, names[i]);
		wlr_ext_workspace_handle_v1_set_coordinates(workspace, &i, 1);
		wlr_ext_workspace_handle_v1_set_active(workspace, server->workspace == i);
		server->workspace_handles[i] = workspace;
	}
	server->workspace_commit.notify = workspace_commit;
	wl_signal_add(&manager->events.commit, &server->workspace_commit);
	return true;
}

void finish_window_protocols(struct compositor *server) {
	wl_list_remove(&server->workspace_commit.link);
}

void workspace_output_enter(struct compositor *server, struct wlr_output *output) {
	wlr_ext_workspace_group_handle_v1_output_enter(server->workspace_group, output);
}

static void set_title(struct wl_listener *listener, void *event) {
	(void)event;
	struct window *window = wl_container_of(listener, window, foreign_title);
	wlr_foreign_toplevel_handle_v1_set_title(window->foreign, window->toplevel->title);
}

static void set_app_id(struct wl_listener *listener, void *event) {
	(void)event;
	struct window *window = wl_container_of(listener, window, foreign_app_id);
	wlr_foreign_toplevel_handle_v1_set_app_id(window->foreign, window->toplevel->app_id);
}

static void activate(struct wl_listener *listener, void *event) {
	struct window *window = wl_container_of(listener, window, foreign_activate);
	const struct wlr_foreign_toplevel_handle_v1_activated_event *request = event;
	if (request->seat == compositor_seat(window->server)) {
		show_workspace(window->server, window->workspace, window);
	}
}

static void close_window(struct wl_listener *listener, void *event) {
	(void)event;
	struct window *window = wl_container_of(listener, window, foreign_close);
	wlr_xdg_toplevel_send_close(window->toplevel);
}

void publish_window(struct window *window) {
	window->foreign = wlr_foreign_toplevel_handle_v1_create(window->server->foreign_toplevels);
	if (window->foreign == NULL) {
		return;
	}
	if (window->toplevel->title != NULL) {
		wlr_foreign_toplevel_handle_v1_set_title(window->foreign, window->toplevel->title);
	}
	if (window->toplevel->app_id != NULL) {
		wlr_foreign_toplevel_handle_v1_set_app_id(window->foreign, window->toplevel->app_id);
	}
	publish_window_mode(window);
	window->foreign_title.notify = set_title;
	wl_signal_add(&window->toplevel->events.set_title, &window->foreign_title);
	window->foreign_app_id.notify = set_app_id;
	wl_signal_add(&window->toplevel->events.set_app_id, &window->foreign_app_id);
	window->foreign_activate.notify = activate;
	wl_signal_add(&window->foreign->events.request_activate, &window->foreign_activate);
	window->foreign_close.notify = close_window;
	wl_signal_add(&window->foreign->events.request_close, &window->foreign_close);
}

void unpublish_window(struct window *window) {
	if (window->foreign == NULL) {
		return;
	}
	wl_list_remove(&window->foreign_title.link);
	wl_list_remove(&window->foreign_app_id.link);
	wl_list_remove(&window->foreign_activate.link);
	wl_list_remove(&window->foreign_close.link);
	wlr_foreign_toplevel_handle_v1_destroy(window->foreign);
	window->foreign = NULL;
}

void publish_window_focus(struct window *window, bool focused) {
	if (window->foreign != NULL) {
		wlr_foreign_toplevel_handle_v1_set_activated(window->foreign, focused);
	}
}

void publish_window_mode(struct window *window) {
	if (window->foreign != NULL) {
		wlr_foreign_toplevel_handle_v1_set_maximized(window->foreign, window->mode == WINDOW_MAXIMIZED);
		wlr_foreign_toplevel_handle_v1_set_fullscreen(window->foreign, window->mode == WINDOW_FULLSCREEN);
	}
}
