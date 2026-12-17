/* SPDX-License-Identifier: GPL-3.0-only */
#include <gtk/gtk.h>
#include <gtk-layer-shell.h>

#include "notifications.h"
#include "power.h"
#include "settings.h"
#include "style.h"
#include "windows.h"

enum { BANNER_SECONDS = 6 };

struct desktop {
	GtkApplication *app;
	GtkWidget *panel, *notifications;
	GtkWidget *banner;
	GtkLabel *banner_meta, *banner_summary, *banner_body;
	guint banner_timer;
	GdkMonitor *panel_monitor;
	GHashTable *wallpapers; // GdkMonitor -> wallpaper window
};

static void show_error(GtkLabel *message, GError *error) {
	gtk_label_set_text(message, error->message);
	gtk_widget_set_tooltip_text(GTK_WIDGET(message), error->message);
	g_error_free(error);
}

static void launch_command(GtkButton *button, gpointer data) {
	GtkLabel *message = data;
	const char *command = g_object_get_data(G_OBJECT(button), "command");
	char *argv[] = { (char *)command, NULL };
	GError *error = NULL;
	if (!g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, &error)) {
		show_error(message, error);
	} else {
		gtk_label_set_text(message, "");
	}
}

static void launch_browser(GtkButton *button, gpointer data) {
	(void)button;
	GtkLabel *message = data;
	g_autoptr(GAppInfo) browser = g_app_info_get_default_for_uri_scheme("https");
	if (browser == NULL) {
		gtk_label_set_text(message, "Choose a default browser to open the web.");
		return;
	}
	GError *error = NULL;
	if (!g_app_info_launch(browser, NULL, NULL, &error)) {
		show_error(message, error);
	} else {
		gtk_label_set_text(message, "");
	}
}

static gboolean update_clock(gpointer data) {
	GtkWidget *clock = data;
	GtkLabel *time_label = g_object_get_data(G_OBJECT(clock), "time");
	GtkLabel *date_label = g_object_get_data(G_OBJECT(clock), "date");
	g_autoptr(GDateTime) now = g_date_time_new_now_local();
	g_autofree char *time = g_date_time_format(now, "%H:%M");
	if (g_strcmp0(gtk_label_get_text(time_label), time) != 0) {
		g_autofree char *date = g_date_time_format(now, "%a %e %b");
		g_autofree char *full = g_date_time_format(now, "%A, %e %B %Y");
		gtk_label_set_text(time_label, time);
		gtk_label_set_text(date_label, g_strstrip(date));
		gtk_widget_set_tooltip_text(clock, g_strstrip(full));
	}
	return G_SOURCE_CONTINUE;
}

static void stop_clock(GtkWidget *label, gpointer data) {
	(void)label;
	g_source_remove(GPOINTER_TO_UINT(data));
}

static GtkWidget *clock_new(void) {
	GtkWidget *clock = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	gtk_widget_set_name(clock, "tau-clock");
	GtkWidget *date = gtk_label_new(NULL);
	tau_style_add_class(date, "tau-dim");
	GtkWidget *time = gtk_label_new(NULL);
	gtk_box_pack_start(GTK_BOX(clock), date, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(clock), time, FALSE, FALSE, 0);
	g_object_set_data(G_OBJECT(clock), "time", time);
	g_object_set_data(G_OBJECT(clock), "date", date);
	update_clock(clock);
	guint timer = g_timeout_add_seconds(1, update_clock, clock);
	g_signal_connect(clock, "destroy", G_CALLBACK(stop_clock), GUINT_TO_POINTER(timer));
	return clock;
}

static GtkWidget *layer_window(GtkApplication *app, const char *name, GtkLayerShellLayer layer,
		GdkMonitor *monitor) {
	GtkWidget *widget = gtk_application_window_new(app);
	GtkWindow *window = GTK_WINDOW(widget);
	gtk_layer_init_for_window(window);
	gtk_layer_set_namespace(window, name);
	gtk_layer_set_layer(window, layer);
	gtk_layer_set_monitor(window, monitor);
	gtk_layer_set_anchor(window, GTK_LAYER_SHELL_EDGE_LEFT, TRUE);
	gtk_layer_set_anchor(window, GTK_LAYER_SHELL_EDGE_RIGHT, TRUE);
	gtk_layer_set_anchor(window, GTK_LAYER_SHELL_EDGE_BOTTOM, TRUE);
	gtk_widget_set_name(widget, name);
	return widget;
}

static void add_command(GtkBox *box, const char *icon, const char *label, const char *command,
		GtkLabel *message) {
	GtkWidget *button = tau_icon_button(icon, label, label);
	g_object_set_data(G_OBJECT(button), "command", (gpointer)command);
	g_signal_connect(button, "clicked", G_CALLBACK(launch_command), message);
	gtk_box_pack_start(box, button, FALSE, FALSE, 0);
}

static GtkWidget *panel_gap(void) {
	GtkWidget *gap = gtk_separator_new(GTK_ORIENTATION_VERTICAL);
	gtk_widget_set_name(gap, "tau-panel-gap");
	return gap;
}

static GtkWidget *wallpaper_new(struct desktop *desktop, GdkMonitor *monitor) {
	GtkWidget *wallpaper = layer_window(desktop->app, "tau-wallpaper", GTK_LAYER_SHELL_LAYER_BACKGROUND,
		monitor);
	gtk_layer_set_anchor(GTK_WINDOW(wallpaper), GTK_LAYER_SHELL_EDGE_TOP, TRUE);
	gtk_layer_set_exclusive_zone(GTK_WINDOW(wallpaper), -1);
	cairo_region_t *empty = cairo_region_create();
	gtk_widget_input_shape_combine_region(wallpaper, empty);
	cairo_region_destroy(empty);
	gtk_widget_show(wallpaper);
	return wallpaper;
}

static void hide_banner(struct desktop *desktop) {
	if (desktop->banner_timer != 0) {
		g_source_remove(desktop->banner_timer);
		desktop->banner_timer = 0;
	}
	if (desktop->banner != NULL) {
		gtk_widget_hide(desktop->banner);
	}
}

static gboolean banner_expired(gpointer data) {
	struct desktop *desktop = data;
	desktop->banner_timer = 0;
	hide_banner(desktop);
	return G_SOURCE_REMOVE;
}

static void close_banner(GtkButton *button, gpointer data) {
	(void)button;
	hide_banner(data);
}

static gboolean open_from_banner(GtkWidget *widget, GdkEventButton *event, gpointer data) {
	(void)widget;
	(void)event;
	struct desktop *desktop = data;
	hide_banner(desktop);
	tau_notifications_open(desktop->notifications);
	return TRUE;
}

static GtkLabel *banner_label(GtkBox *box, const char *style, int lines) {
	GtkWidget *label = gtk_label_new(NULL);
	gtk_label_set_xalign(GTK_LABEL(label), 0);
	gtk_label_set_line_wrap(GTK_LABEL(label), TRUE);
	gtk_label_set_line_wrap_mode(GTK_LABEL(label), PANGO_WRAP_WORD_CHAR);
	gtk_label_set_lines(GTK_LABEL(label), lines);
	gtk_label_set_ellipsize(GTK_LABEL(label), PANGO_ELLIPSIZE_END);
	gtk_label_set_max_width_chars(GTK_LABEL(label), 38);
	if (style != NULL) {
		tau_style_add_class(label, style);
	}
	gtk_box_pack_start(box, label, FALSE, FALSE, 0);
	return GTK_LABEL(label);
}

static void banner_new(struct desktop *desktop) {
	GtkWidget *widget = gtk_application_window_new(desktop->app);
	GtkWindow *window = GTK_WINDOW(widget);
	gtk_layer_init_for_window(window);
	gtk_layer_set_namespace(window, "tau-banner");
	gtk_layer_set_layer(window, GTK_LAYER_SHELL_LAYER_OVERLAY);
	gtk_layer_set_monitor(window, desktop->panel_monitor);
	gtk_layer_set_anchor(window, GTK_LAYER_SHELL_EDGE_TOP, TRUE);
	gtk_layer_set_anchor(window, GTK_LAYER_SHELL_EDGE_RIGHT, TRUE);
	gtk_layer_set_margin(window, GTK_LAYER_SHELL_EDGE_TOP, 12);
	gtk_layer_set_margin(window, GTK_LAYER_SHELL_EDGE_RIGHT, 12);
	gtk_widget_set_name(widget, "tau-banner");
	GdkVisual *visual = gdk_screen_get_rgba_visual(gtk_widget_get_screen(widget));
	if (visual != NULL) {
		gtk_widget_set_visual(widget, visual);
		gtk_widget_set_app_paintable(widget, TRUE);
	}

	GtkWidget *events = gtk_event_box_new();
	gtk_event_box_set_visible_window(GTK_EVENT_BOX(events), FALSE);
	g_signal_connect(events, "button-press-event", G_CALLBACK(open_from_banner), desktop);
	gtk_container_add(GTK_CONTAINER(widget), events);
	GtkWidget *card = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
	tau_style_add_class(card, "tau-banner-card");
	gtk_widget_set_size_request(card, 340, -1);
	gtk_container_add(GTK_CONTAINER(events), card);
	GtkWidget *text = gtk_box_new(GTK_ORIENTATION_VERTICAL, 3);
	gtk_box_pack_start(GTK_BOX(card), text, TRUE, TRUE, 0);
	desktop->banner_meta = banner_label(GTK_BOX(text), "tau-dim", 1);
	desktop->banner_summary = banner_label(GTK_BOX(text), NULL, 2);
	PangoAttrList *bold = pango_attr_list_new();
	pango_attr_list_insert(bold, pango_attr_weight_new(PANGO_WEIGHT_BOLD));
	gtk_label_set_attributes(desktop->banner_summary, bold);
	pango_attr_list_unref(bold);
	desktop->banner_body = banner_label(GTK_BOX(text), NULL, 3);
	GtkWidget *close = tau_icon_button("window-close-symbolic", "Close", "Dismiss");
	gtk_widget_set_valign(close, GTK_ALIGN_START);
	g_signal_connect(close, "clicked", G_CALLBACK(close_banner), desktop);
	gtk_box_pack_end(GTK_BOX(card), close, FALSE, FALSE, 0);
	gtk_widget_show_all(events);
	desktop->banner = widget;
}

static void present_banner(const char *app, const char *summary, const char *body, gpointer data) {
	struct desktop *desktop = data;
	if (desktop->banner == NULL) {
		banner_new(desktop);
	}
	gtk_label_set_text(desktop->banner_meta, app != NULL && *app != '\0' ? app : "Notification");
	gtk_label_set_text(desktop->banner_summary, summary);
	gtk_label_set_text(desktop->banner_body, body);
	gtk_widget_set_visible(GTK_WIDGET(desktop->banner_body), body != NULL && *body != '\0');
	if (desktop->banner_timer != 0) {
		g_source_remove(desktop->banner_timer);
	}
	desktop->banner_timer = g_timeout_add_seconds(BANNER_SECONDS, banner_expired, desktop);
	gtk_widget_show(desktop->banner);
}

static GtkWidget *panel_new(struct desktop *desktop, GdkMonitor *monitor) {
	GtkApplication *app = desktop->app;
	GtkWidget *panel = layer_window(app, "tau-panel", GTK_LAYER_SHELL_LAYER_TOP, monitor);
	gtk_layer_auto_exclusive_zone_enable(GTK_WINDOW(panel));
	GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
	gtk_container_set_border_width(GTK_CONTAINER(row), 6);
	gtk_container_add(GTK_CONTAINER(panel), row);

	GtkWidget *message = gtk_label_new(NULL);
	gtk_label_set_ellipsize(GTK_LABEL(message), PANGO_ELLIPSIZE_END);
	gtk_label_set_max_width_chars(GTK_LABEL(message), 40);
	gtk_label_set_xalign(GTK_LABEL(message), 0);
	tau_style_add_class(message, "tau-dim");

	GtkWidget *start = gtk_button_new_with_label("τ  Apps");
	gtk_widget_set_name(start, "tau-start");
	gtk_widget_set_tooltip_text(start, "Applications");
	g_object_set_data(G_OBJECT(start), "command", "taushell");
	g_signal_connect(start, "clicked", G_CALLBACK(launch_command), message);
	gtk_box_pack_start(GTK_BOX(row), start, FALSE, FALSE, 0);
	add_command(GTK_BOX(row), "utilities-terminal-symbolic", "Terminal", "foot", GTK_LABEL(message));
	GtkWidget *browser = tau_icon_button("web-browser-symbolic", "Web", "Web browser");
	g_signal_connect(browser, "clicked", G_CALLBACK(launch_browser), message);
	gtk_box_pack_start(GTK_BOX(row), browser, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(row), panel_gap(), FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(row), tau_windows_new(), TRUE, TRUE, 0);
	gtk_box_pack_start(GTK_BOX(row), message, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(row), panel_gap(), FALSE, FALSE, 0);
	desktop->notifications = tau_notifications_button_new(app);
	tau_notifications_set_presenter(desktop->notifications, present_banner, desktop);
	gtk_box_pack_start(GTK_BOX(row), desktop->notifications, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(row), tau_settings_button(app), FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(row), clock_new(), FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(row), tau_power_button(app), FALSE, FALSE, 0);
	gtk_widget_show_all(panel);
	return panel;
}

static GdkMonitor *choose_panel_monitor(GdkDisplay *display) {
	GdkMonitor *monitor = gdk_display_get_primary_monitor(display);
	return monitor != NULL ? monitor : gdk_display_get_monitor(display, 0);
}

static void move_panel(struct desktop *desktop, GdkMonitor *monitor) {
	desktop->panel_monitor = monitor;
	if (desktop->banner != NULL) {
		hide_banner(desktop);
		gtk_layer_set_monitor(GTK_WINDOW(desktop->banner), monitor);
	}
	// A layer surface keeps its output while mapped, so remap it on the new one.
	gtk_widget_hide(desktop->panel);
	gtk_layer_set_monitor(GTK_WINDOW(desktop->panel), monitor);
	gtk_widget_show(desktop->panel);
}

static void monitor_added(GdkDisplay *display, GdkMonitor *monitor, gpointer data) {
	(void)display;
	struct desktop *desktop = data;
	g_hash_table_insert(desktop->wallpapers, g_object_ref(monitor), wallpaper_new(desktop, monitor));
	if (desktop->panel_monitor == NULL) {
		move_panel(desktop, monitor);
	}
}

static void monitor_removed(GdkDisplay *display, GdkMonitor *monitor, gpointer data) {
	struct desktop *desktop = data;
	GtkWidget *wallpaper = g_hash_table_lookup(desktop->wallpapers, monitor);
	if (wallpaper != NULL) {
		gtk_widget_destroy(wallpaper);
		g_hash_table_remove(desktop->wallpapers, monitor);
	}
	if (monitor == desktop->panel_monitor) {
		desktop->panel_monitor = NULL;
		for (int i = 0; i < gdk_display_get_n_monitors(display); i++) {
			GdkMonitor *other = gdk_display_get_monitor(display, i);
			if (other != monitor) {
				move_panel(desktop, other);
				break;
			}
		}
	}
}

static void open_desktop(GtkApplication *app, gpointer data) {
	int *status = data;
	if (!gtk_layer_is_supported()) {
		g_printerr("taupanel: A Wayland compositor with layer shell is required\n");
		*status = 1;
		g_application_quit(G_APPLICATION(app));
		return;
	}
	if (g_object_get_data(G_OBJECT(app), "tau-desktop") != NULL) {
		return;
	}

	struct desktop *desktop = g_new0(struct desktop, 1);
	desktop->app = app;
	desktop->wallpapers = g_hash_table_new_full(NULL, NULL, g_object_unref, NULL);
	g_object_set_data_full(G_OBJECT(app), "tau-desktop", desktop, g_free);
	GdkDisplay *display = gdk_display_get_default();
	for (int i = 0; i < gdk_display_get_n_monitors(display); i++) {
		GdkMonitor *monitor = gdk_display_get_monitor(display, i);
		g_hash_table_insert(desktop->wallpapers, g_object_ref(monitor), wallpaper_new(desktop, monitor));
	}
	desktop->panel_monitor = choose_panel_monitor(display);
	desktop->panel = panel_new(desktop, desktop->panel_monitor);
	g_signal_connect(display, "monitor-added", G_CALLBACK(monitor_added), desktop);
	g_signal_connect(display, "monitor-removed", G_CALLBACK(monitor_removed), desktop);
}

int main(int argc, char **argv) {
	gdk_set_allowed_backends("wayland");
	GtkApplication *app = gtk_application_new("org.tauos.Panel", G_APPLICATION_NON_UNIQUE);
	int startup_status = 0;
	g_signal_connect(app, "activate", G_CALLBACK(open_desktop), &startup_status);
	int status = g_application_run(G_APPLICATION(app), argc, argv);
	GdkDisplay *display = gdk_display_get_default();
	if (display != NULL) {
		g_signal_handlers_disconnect_by_data(display, g_object_get_data(G_OBJECT(app), "tau-desktop"));
	}
	GList *windows = g_list_copy(gtk_application_get_windows(app));
	for (GList *entry = windows; entry != NULL; entry = entry->next) {
		gtk_widget_destroy(entry->data);
	}
	g_list_free(windows);
	struct desktop *desktop = g_object_get_data(G_OBJECT(app), "tau-desktop");
	if (desktop != NULL) {
		if (desktop->banner_timer != 0) {
			g_source_remove(desktop->banner_timer);
		}
		g_hash_table_destroy(desktop->wallpapers);
	}
	g_object_unref(app);
	return startup_status != 0 ? startup_status : status;
}
