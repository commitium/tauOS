/* SPDX-License-Identifier: GPL-3.0-only */
#include <gdk/gdkwayland.h>
#include <gio/gdesktopappinfo.h>
#include "windows.h"
#include "ext-workspace-client-protocol.h"
#include "foreign-toplevel-client-protocol.h"

struct window_list {
	GtkWidget *tasks, *workspaces;
	struct wl_registry *registry;
	struct zwlr_foreign_toplevel_manager_v1 *toplevels;
	struct ext_workspace_manager_v1 *manager;
	struct wl_seat *seat;
};

static void active_style(GtkWidget *button, gboolean active) {
	GtkStyleContext *style = gtk_widget_get_style_context(button);
	if (active) {
		gtk_style_context_add_class(style, "active");
	} else {
		gtk_style_context_remove_class(style, "active");
	}
}

static void task_title(void *data, struct zwlr_foreign_toplevel_handle_v1 *handle, const char *title) {
	(void)handle;
	gtk_label_set_text(g_object_get_data(data, "label"), *title ? title : "Window");
	gtk_widget_set_tooltip_text(data, title);
}

// Find the desktop entry named by the app ID to show the application's icon.
static GIcon *app_icon(const char *app) {
	if (app == NULL || *app == '\0') {
		return NULL;
	}
	g_autofree char *id = g_strconcat(app, ".desktop", NULL);
	g_autoptr(GDesktopAppInfo) info = g_desktop_app_info_new(id);
	if (info == NULL) {
		g_autofree char *lower = g_ascii_strdown(id, -1);
		info = g_desktop_app_info_new(lower);
	}
	GIcon *icon = info != NULL ? g_app_info_get_icon(G_APP_INFO(info)) : NULL;
	return icon != NULL ? g_object_ref(icon) : NULL;
}

static void task_app(void *data, struct zwlr_foreign_toplevel_handle_v1 *handle, const char *app) {
	(void)handle;
	g_autoptr(GIcon) icon = app_icon(app);
	GtkImage *image = g_object_get_data(data, "icon");
	if (icon != NULL) {
		gtk_image_set_from_gicon(image, icon, GTK_ICON_SIZE_MENU);
		gtk_widget_show(GTK_WIDGET(image));
	}
}

static void task_output(void *data, struct zwlr_foreign_toplevel_handle_v1 *handle, struct wl_output *output) {
	(void)data; (void)handle; (void)output;
}

static void task_state(void *data, struct zwlr_foreign_toplevel_handle_v1 *handle, struct wl_array *states) {
	(void)handle;
	gboolean active = FALSE;
	uint32_t *state;
	wl_array_for_each(state, states) {
		active |= *state == ZWLR_FOREIGN_TOPLEVEL_HANDLE_V1_STATE_ACTIVATED;
	}
	active_style(data, active);
}

static void task_done(void *data, struct zwlr_foreign_toplevel_handle_v1 *handle) {
	(void)handle;
	gtk_widget_show(data);
}

static void task_closed(void *data, struct zwlr_foreign_toplevel_handle_v1 *handle) {
	(void)handle;
	gtk_widget_destroy(data);
}

static void activate_task(GtkButton *button, struct window_list *list) {
	if (list->seat != NULL) {
		zwlr_foreign_toplevel_handle_v1_activate(g_object_get_data(G_OBJECT(button), "toplevel"), list->seat);
	}
}

static void destroy_task(GtkWidget *button, gpointer handle) {
	(void)button;
	zwlr_foreign_toplevel_handle_v1_destroy(handle);
}

static void new_task(void *data, struct zwlr_foreign_toplevel_manager_v1 *manager,
		struct zwlr_foreign_toplevel_handle_v1 *handle) {
	(void)manager;
	struct window_list *list = data;
	static const struct zwlr_foreign_toplevel_handle_v1_listener listener = {
		.title = task_title, .app_id = task_app, .output_enter = task_output, .output_leave = task_output,
		.state = task_state, .done = task_done, .closed = task_closed,
	};
	GtkWidget *button = gtk_button_new();
	gtk_style_context_add_class(gtk_widget_get_style_context(button), "task");
	GtkWidget *content = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
	GtkWidget *icon = gtk_image_new_from_icon_name("application-x-executable-symbolic", GTK_ICON_SIZE_MENU);
	gtk_widget_set_no_show_all(icon, !gtk_icon_theme_has_icon(gtk_icon_theme_get_default(),
		"application-x-executable-symbolic"));
	GtkWidget *label = gtk_label_new("Window");
	gtk_label_set_ellipsize(GTK_LABEL(label), PANGO_ELLIPSIZE_END);
	gtk_label_set_max_width_chars(GTK_LABEL(label), 18);
	gtk_box_pack_start(GTK_BOX(content), icon, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(content), label, FALSE, FALSE, 0);
	gtk_container_add(GTK_CONTAINER(button), content);
	gtk_widget_show_all(content);
	g_object_set_data(G_OBJECT(button), "icon", icon);
	g_object_set_data(G_OBJECT(button), "label", label);
	gtk_box_pack_start(GTK_BOX(list->tasks), button, FALSE, FALSE, 0);
	g_object_set_data(G_OBJECT(button), "toplevel", handle);
	g_signal_connect(button, "clicked", G_CALLBACK(activate_task), list);
	g_signal_connect(button, "destroy", G_CALLBACK(destroy_task), handle);
	zwlr_foreign_toplevel_handle_v1_add_listener(handle, &listener, button);
}

static void tasks_finished(void *data, struct zwlr_foreign_toplevel_manager_v1 *manager) {
	struct window_list *list = data;
	zwlr_foreign_toplevel_manager_v1_destroy(manager);
	list->toplevels = NULL;
}

static void workspace_name(void *data, struct ext_workspace_handle_v1 *handle, const char *name) {
	(void)handle;
	gtk_button_set_label(data, name);
}

static void workspace_id(void *data, struct ext_workspace_handle_v1 *handle, const char *id) {
	(void)data; (void)handle; (void)id;
}

static void workspace_coordinates(void *data, struct ext_workspace_handle_v1 *handle, struct wl_array *coordinates) {
	(void)data; (void)handle; (void)coordinates;
}

static void workspace_state(void *data, struct ext_workspace_handle_v1 *handle, uint32_t state) {
	(void)handle;
	active_style(data, (state & EXT_WORKSPACE_HANDLE_V1_STATE_ACTIVE) != 0);
}

static void workspace_capabilities(void *data, struct ext_workspace_handle_v1 *handle, uint32_t capabilities) {
	(void)handle;
	gtk_widget_set_sensitive(data, (capabilities & EXT_WORKSPACE_HANDLE_V1_WORKSPACE_CAPABILITIES_ACTIVATE) != 0);
}

static void workspace_removed(void *data, struct ext_workspace_handle_v1 *handle) {
	(void)handle;
	gtk_widget_destroy(data);
}

static void activate_workspace(GtkButton *button, struct window_list *list) {
	if (list->manager != NULL) {
		ext_workspace_handle_v1_activate(g_object_get_data(G_OBJECT(button), "workspace"));
		ext_workspace_manager_v1_commit(list->manager);
	}
}

static void destroy_workspace(GtkWidget *button, gpointer handle) {
	(void)button;
	ext_workspace_handle_v1_destroy(handle);
}

static void new_workspace(void *data, struct ext_workspace_manager_v1 *manager,
		struct ext_workspace_handle_v1 *handle) {
	(void)manager;
	struct window_list *list = data;
	static const struct ext_workspace_handle_v1_listener listener = {
		.id = workspace_id, .name = workspace_name, .coordinates = workspace_coordinates,
		.state = workspace_state, .capabilities = workspace_capabilities, .removed = workspace_removed,
	};
	GtkWidget *button = gtk_button_new_with_label("");
	gtk_style_context_add_class(gtk_widget_get_style_context(button), "workspace");
	gtk_widget_set_sensitive(button, FALSE);
	gtk_widget_set_tooltip_text(button, "Switch workspace");
	gtk_box_pack_start(GTK_BOX(list->workspaces), button, FALSE, FALSE, 0);
	gtk_widget_show(button);
	g_object_set_data(G_OBJECT(button), "workspace", handle);
	g_signal_connect(button, "clicked", G_CALLBACK(activate_workspace), list);
	g_signal_connect(button, "destroy", G_CALLBACK(destroy_workspace), handle);
	ext_workspace_handle_v1_add_listener(handle, &listener, button);
}

static void new_group(void *data, struct ext_workspace_manager_v1 *manager,
		struct ext_workspace_group_handle_v1 *group) {
	(void)data; (void)manager;
	ext_workspace_group_handle_v1_destroy(group);
}

static void workspaces_done(void *data, struct ext_workspace_manager_v1 *manager) {
	(void)data; (void)manager;
}

static void workspaces_finished(void *data, struct ext_workspace_manager_v1 *manager) {
	struct window_list *list = data;
	ext_workspace_manager_v1_destroy(manager);
	list->manager = NULL;
}

static void global(void *data, struct wl_registry *registry, uint32_t name,
		const char *interface, uint32_t version) {
	(void)version;
	struct window_list *list = data;
	static const struct zwlr_foreign_toplevel_manager_v1_listener task_listener = {
		.toplevel = new_task, .finished = tasks_finished,
	};
	static const struct ext_workspace_manager_v1_listener workspace_listener = {
		.workspace_group = new_group, .workspace = new_workspace,
		.done = workspaces_done, .finished = workspaces_finished,
	};
	if (g_str_equal(interface, zwlr_foreign_toplevel_manager_v1_interface.name) && list->toplevels == NULL) {
		list->toplevels = wl_registry_bind(registry, name, &zwlr_foreign_toplevel_manager_v1_interface, 1);
		zwlr_foreign_toplevel_manager_v1_add_listener(list->toplevels, &task_listener, list);
	}
	if (g_str_equal(interface, ext_workspace_manager_v1_interface.name) && list->manager == NULL) {
		list->manager = wl_registry_bind(registry, name, &ext_workspace_manager_v1_interface, 1);
		ext_workspace_manager_v1_add_listener(list->manager, &workspace_listener, list);
	}
}

static void global_removed(void *data, struct wl_registry *registry, uint32_t name) {
	(void)data; (void)registry; (void)name;
}

static void destroy_list(gpointer data) {
	struct window_list *list = data;
	if (list->toplevels != NULL) {
		zwlr_foreign_toplevel_manager_v1_stop(list->toplevels);
		zwlr_foreign_toplevel_manager_v1_destroy(list->toplevels);
	}
	if (list->manager != NULL) {
		ext_workspace_manager_v1_stop(list->manager);
		ext_workspace_manager_v1_destroy(list->manager);
	}
	wl_registry_destroy(list->registry);
	g_free(list);
}

GtkWidget *tau_windows_new(void) {
	struct window_list *list = g_new0(struct window_list, 1);
	GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
	list->workspaces = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 2);
	list->tasks = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 3);
	GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_EXTERNAL, GTK_POLICY_NEVER);
	gtk_container_add(GTK_CONTAINER(scroll), list->tasks);
	gtk_box_pack_start(GTK_BOX(box), list->workspaces, FALSE, FALSE, 0);
	GtkWidget *gap = gtk_separator_new(GTK_ORIENTATION_VERTICAL);
	gtk_widget_set_name(gap, "tau-panel-gap");
	gtk_box_pack_start(GTK_BOX(box), gap, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(box), scroll, TRUE, TRUE, 0);
	GdkDisplay *display = gdk_display_get_default();
	GdkSeat *seat = gdk_display_get_default_seat(display);
	list->seat = seat != NULL ? gdk_wayland_seat_get_wl_seat(seat) : NULL;
	list->registry = wl_display_get_registry(gdk_wayland_display_get_wl_display(display));
	static const struct wl_registry_listener listener = {global, global_removed};
	wl_registry_add_listener(list->registry, &listener, list);
	g_object_set_data_full(G_OBJECT(box), "window-list", list, destroy_list);
	return box;
}
