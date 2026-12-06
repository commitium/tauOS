/* SPDX-License-Identifier: GPL-3.0-only */
#include <gtk/gtk.h>
#include <gtk-layer-shell.h>

#include "notifications.h"
#include "power.h"
#include "settings.h"
#include "windows.h"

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

static void log_out(GtkButton *button, gpointer data) {
	(void)button;
	g_application_quit(G_APPLICATION(data));
}

static gboolean update_clock(gpointer data) {
	g_autoptr(GDateTime) now = g_date_time_new_now_local();
	g_autofree char *time = g_date_time_format(now, "%H:%M");
	if (g_strcmp0(gtk_label_get_text(GTK_LABEL(data)), time) != 0) {
		g_autofree char *date = g_date_time_format(now, "%A, %e %B %Y");
		gtk_label_set_text(GTK_LABEL(data), time);
		gtk_widget_set_tooltip_text(GTK_WIDGET(data), date);
	}
	return G_SOURCE_CONTINUE;
}

static void stop_clock(GtkWidget *label, gpointer data) {
	(void)label;
	g_source_remove(GPOINTER_TO_UINT(data));
}

static GtkWidget *layer_window(GtkApplication *app, const char *name, GtkLayerShellLayer layer) {
	GtkWidget *widget = gtk_application_window_new(app);
	GtkWindow *window = GTK_WINDOW(widget);
	gtk_layer_init_for_window(window);
	gtk_layer_set_namespace(window, name);
	gtk_layer_set_layer(window, layer);
	gtk_layer_set_anchor(window, GTK_LAYER_SHELL_EDGE_LEFT, TRUE);
	gtk_layer_set_anchor(window, GTK_LAYER_SHELL_EDGE_RIGHT, TRUE);
	gtk_layer_set_anchor(window, GTK_LAYER_SHELL_EDGE_BOTTOM, TRUE);
	gtk_widget_set_name(widget, name);
	return widget;
}

static void add_command(GtkBox *box, const char *label, const char *command, GtkLabel *message) {
	GtkWidget *button = gtk_button_new_with_label(label);
	g_object_set_data(G_OBJECT(button), "command", (gpointer)command);
	g_signal_connect(button, "clicked", G_CALLBACK(launch_command), message);
	gtk_box_pack_start(box, button, FALSE, FALSE, 0);
}

static void open_desktop(GtkApplication *app, gpointer data) {
	int *status = data;
	if (!gtk_layer_is_supported()) {
		g_printerr("taupanel: A Wayland compositor with layer shell is required\n");
		*status = 1;
		g_application_quit(G_APPLICATION(app));
		return;
	}

	static const char style[] =
		"#tau-wallpaper { background-image: linear-gradient(140deg, #101d34, #194653 62%, #28766b); }"
		"#tau-panel { background: #13283a; color: #f2f7fa; border-top: 1px solid #2f6d66; }"
		"#tau-panel button { background: #203c50; color: #f2f7fa; border: 0;"
		" border-radius: 5px; padding: 4px 10px; text-shadow: none; box-shadow: none; }"
		"#tau-panel button:hover { background: #31556a; }"
		"#tau-panel button.active { background: #1d6d6a; }"
		"#tau-panel-gap { background: #2a4558; min-width: 1px; margin: 6px 8px; }"
		"#tau-clock { color: #d7ece8; font-weight: bold; padding: 0 12px; }";
	g_autoptr(GtkCssProvider) css = gtk_css_provider_new();
	gtk_css_provider_load_from_data(css, style, -1, NULL);
	gtk_style_context_add_provider_for_screen(gdk_screen_get_default(),
		GTK_STYLE_PROVIDER(css), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);

	GtkWidget *wallpaper = layer_window(app, "tau-wallpaper", GTK_LAYER_SHELL_LAYER_BACKGROUND);
	gtk_layer_set_anchor(GTK_WINDOW(wallpaper), GTK_LAYER_SHELL_EDGE_TOP, TRUE);
	gtk_layer_set_exclusive_zone(GTK_WINDOW(wallpaper), -1);
	cairo_region_t *empty = cairo_region_create();
	gtk_widget_input_shape_combine_region(wallpaper, empty);
	cairo_region_destroy(empty);
	gtk_widget_show(wallpaper);

	GtkWidget *panel = layer_window(app, "tau-panel", GTK_LAYER_SHELL_LAYER_TOP);
	gtk_layer_auto_exclusive_zone_enable(GTK_WINDOW(panel));
	GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
	gtk_container_set_border_width(GTK_CONTAINER(row), 6);
	gtk_container_add(GTK_CONTAINER(panel), row);

	GtkWidget *message = gtk_label_new(NULL);
	gtk_label_set_ellipsize(GTK_LABEL(message), PANGO_ELLIPSIZE_END);
	gtk_label_set_xalign(GTK_LABEL(message), 0);
	add_command(GTK_BOX(row), "Applications", "taushell", GTK_LABEL(message));
	add_command(GTK_BOX(row), "Terminal", "foot", GTK_LABEL(message));
	GtkWidget *browser = gtk_button_new_with_label("Web");
	g_signal_connect(browser, "clicked", G_CALLBACK(launch_browser), message);
	gtk_box_pack_start(GTK_BOX(row), browser, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(row), tau_windows_new(), TRUE, TRUE, 0);
	gtk_box_pack_start(GTK_BOX(row), message, FALSE, FALSE, 0);
	GtkWidget *gap = gtk_separator_new(GTK_ORIENTATION_VERTICAL);
	gtk_widget_set_name(gap, "tau-panel-gap");
	gtk_box_pack_start(GTK_BOX(row), gap, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(row), tau_settings_button(app), FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(row), tau_notifications_button_new(app), FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(row), tau_power_button(app), FALSE, FALSE, 0);

	GtkWidget *clock = gtk_label_new(NULL);
	gtk_widget_set_name(clock, "tau-clock");
	update_clock(clock);
	guint timer = g_timeout_add_seconds(1, update_clock, clock);
	g_signal_connect(clock, "destroy", G_CALLBACK(stop_clock), GUINT_TO_POINTER(timer));
	gtk_box_pack_start(GTK_BOX(row), clock, FALSE, FALSE, 0);
	GtkWidget *logout = gtk_button_new_with_label("Log Out");
	g_signal_connect(logout, "clicked", G_CALLBACK(log_out), app);
	gtk_box_pack_start(GTK_BOX(row), logout, FALSE, FALSE, 0);
	gtk_widget_show_all(panel);
}

int main(int argc, char **argv) {
	gdk_set_allowed_backends("wayland");
	GtkApplication *app = gtk_application_new("org.tauos.Panel", G_APPLICATION_NON_UNIQUE);
	int startup_status = 0;
	g_signal_connect(app, "activate", G_CALLBACK(open_desktop), &startup_status);
	int status = g_application_run(G_APPLICATION(app), argc, argv);
	GList *windows = g_list_copy(gtk_application_get_windows(app));
	for (GList *entry = windows; entry != NULL; entry = entry->next) {
		gtk_widget_destroy(entry->data);
	}
	g_list_free(windows);
	g_object_unref(app);
	return startup_status != 0 ? startup_status : status;
}
