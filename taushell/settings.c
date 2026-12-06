/* SPDX-License-Identifier: GPL-3.0-only */
#include <errno.h>
#include <stdbool.h>

#include <glib/gstdio.h>

#include "display.h"
#include "settings.h"

struct appearance {
	GtkApplication *app;
	GdkScreen *screen;
	GtkCssProvider *css;
	char *path;
	GtkWidget *window;
	GtkComboBox *theme;
	GtkComboBox *wallpaper;
	GtkFileChooser *image;
	GtkLabel *status;
};

static bool valid_image(const char *path) {
	return path != NULL && g_path_is_absolute(path) &&
		gdk_pixbuf_get_file_info(path, NULL, NULL) != NULL;
}

static void apply_appearance(struct appearance *appearance, const char *theme,
		const char *wallpaper, const char *image) {
	bool light = g_strcmp0(theme, "light") == 0;
	const char *panel_style = light ?
		"#tau-panel { background: #f2f6f8; color: #162831; }"
		"#tau-panel button { background: #dce7ee; color: #162831; }"
		"#tau-panel button:hover { background: #c3d8e3; }"
		"#tau-panel button.active { background: #1d6d6a; color: #f4f7f8; }"
		"#tau-panel-gap { background: #c5d5de; }"
		"#tau-clock { color: #1d4c52; }" : "";
	const char *chrome = light ?
		"#tau-settings { background-color: #f4f7f8; color: #162831; }"
		"#tau-settings headerbar { background-color: #e7eef2; color: #162831;"
		" border-bottom: 1px solid #c5d5de; box-shadow: none; }"
		"#tau-settings label { color: #162831; }"
		"#tau-output-name { font-weight: bold; }"
		"#tau-settings #tau-output-detail, #tau-settings #tau-output-summary { color: #4d6672; }"
		"#tau-output { background-color: #ffffff; border: 1px solid #d3e0e6; border-radius: 8px; }"
		"#tau-settings button { background-image: none; background-color: #dce7ee; color: #162831;"
		" border: 0; border-radius: 5px; box-shadow: none; text-shadow: none; }"
		"#tau-settings button:hover { background-color: #c3d8e3; }"
		"#tau-settings button.suggested-action, #tau-settings button.scale.on {"
		" background-image: none; background-color: #1d6d6a; color: #f4f7f8; }"
		"#tau-settings notebook, #tau-settings notebook stack, #tau-settings notebook header {"
		" background-color: transparent; border-color: transparent; }"
		"#tau-settings notebook tab { background-color: transparent; color: #4d6672; border: 0;"
		" border-bottom: 2px solid transparent; padding: 8px 14px; box-shadow: none; }"
		"#tau-settings notebook tab:checked { color: #162831; border-bottom: 2px solid #1d6d6a; }"
		"#tau-settings combobox button, #tau-settings spinbutton, #tau-settings entry,"
		"#tau-settings spinbutton entry { background-image: none; background-color: #ffffff;"
		" color: #162831; border: 1px solid #d3e0e6; }"
		"#tau-settings spinbutton button { background-color: #dce7ee; color: #162831; }" :
		"#tau-settings { background-color: #13283a; color: #f2f7fa; }"
		"#tau-settings headerbar { background-color: #0f2030; color: #f2f7fa;"
		" border-bottom: 1px solid #2a4558; box-shadow: none; }"
		"#tau-settings headerbar label, #tau-settings label { color: #e7f1f5; }"
		"#tau-output-name { font-weight: bold; }"
		"#tau-settings #tau-output-detail, #tau-settings #tau-output-summary { color: #8eabba; }"
		"#tau-output { background-color: #0e1c2b; border: 1px solid #2c4d60; border-radius: 8px; }"
		"#tau-settings button { background-image: none; background-color: #203c50; color: #f2f7fa;"
		" border: 0; border-radius: 5px; box-shadow: none; text-shadow: none; }"
		"#tau-settings button:hover { background-color: #31556a; }"
		"#tau-settings button.suggested-action, #tau-settings button.scale.on {"
		" background-image: none; background-color: #1d6d6a; color: #f2f7fa; }"
		"#tau-settings notebook, #tau-settings notebook stack, #tau-settings notebook header {"
		" background-color: transparent; border-color: transparent; }"
		"#tau-settings notebook tab { background-color: transparent; color: #9db4c2; border: 0;"
		" border-bottom: 2px solid transparent; padding: 8px 14px; box-shadow: none; }"
		"#tau-settings notebook tab:checked { color: #f2f7fa; border-bottom: 2px solid #3aa89a; }"
		"#tau-settings combobox button, #tau-settings spinbutton, #tau-settings entry,"
		"#tau-settings spinbutton entry { background-image: none; background-color: #0e1c2b;"
		" color: #f2f7fa; border: 1px solid #2c4d60; }"
		"#tau-settings spinbutton button { background-color: #203c50; color: #f2f7fa; border: 0; }"
		"#tau-settings headerbar button { background-color: transparent; }";
	const char *wall_style = "";
	g_autofree char *custom_style = NULL;
	if (g_strcmp0(wallpaper, "harbour") == 0) {
		wall_style = "#tau-wallpaper { background-image: linear-gradient(140deg, #26192c, #8a3c50 65%, #e08561); }";
	} else if (g_strcmp0(wallpaper, "dunes") == 0) {
		wall_style = "#tau-wallpaper { background-image: linear-gradient(140deg, #292c26, #707653 65%, #c0a46b); }";
	} else if (g_strcmp0(wallpaper, "image") == 0 && valid_image(image)) {
		g_autofree char *uri = g_filename_to_uri(image, NULL, NULL);
		g_autofree char *escaped_uri = g_strescape(uri, NULL);
		custom_style = g_strdup_printf("#tau-wallpaper { background-image: url(\"%s\");"
			" background-size: cover; background-position: center; background-repeat: no-repeat; }",
			escaped_uri);
		wall_style = custom_style;
	}

	g_autofree char *css = g_strconcat(panel_style, wall_style, chrome, NULL);
	gtk_css_provider_load_from_data(appearance->css, css, -1, NULL);
	GtkSettings *gtk_settings = gtk_settings_get_for_screen(appearance->screen);
	g_object_set(gtk_settings, "gtk-application-prefer-dark-theme", !light, NULL);
}

static void save_appearance(GtkButton *button, gpointer data) {
	(void)button;
	struct appearance *appearance = data;
	const char *theme = gtk_combo_box_get_active_id(appearance->theme);
	const char *wallpaper = gtk_combo_box_get_active_id(appearance->wallpaper);
	g_autofree char *image = gtk_file_chooser_get_filename(appearance->image);
	if (g_strcmp0(wallpaper, "image") == 0 && !valid_image(image)) {
		gtk_label_set_text(appearance->status, "Choose a readable image file.");
		return;
	}

	g_autoptr(GKeyFile) file = g_key_file_new();
	g_key_file_set_string(file, "Appearance", "theme", theme);
	g_key_file_set_string(file, "Appearance", "wallpaper", wallpaper);
	if (image != NULL) {
		g_key_file_set_string(file, "Appearance", "image", image);
	}
	g_autofree char *dir = g_path_get_dirname(appearance->path);
	if (g_mkdir_with_parents(dir, 0700) != 0) {
		gtk_label_set_text(appearance->status, g_strerror(errno));
		return;
	}
	g_autoptr(GError) error = NULL;
	if (!g_key_file_save_to_file(file, appearance->path, &error)) {
		gtk_label_set_text(appearance->status, error->message);
		return;
	}
	apply_appearance(appearance, theme, wallpaper, image);
	gtk_label_set_text(appearance->status, "Appearance saved.");
}

static void wallpaper_changed(GtkComboBox *combo, gpointer data) {
	gtk_widget_set_sensitive(GTK_WIDGET(data),
		g_strcmp0(gtk_combo_box_get_active_id(combo), "image") == 0);
}

static void close_settings(GtkWidget *window, gpointer data) {
	(void)window;
	struct appearance *appearance = data;
	appearance->window = NULL;
}

static void add_row(GtkGrid *grid, const char *label, GtkWidget *control, int row) {
	GtkWidget *name = gtk_label_new_with_mnemonic(label);
	gtk_widget_set_halign(name, GTK_ALIGN_START);
	gtk_widget_set_hexpand(control, TRUE);
	gtk_label_set_mnemonic_widget(GTK_LABEL(name), control);
	gtk_grid_attach(grid, name, 0, row, 1, 1);
	gtk_grid_attach(grid, control, 1, row, 1, 1);
}

static void open_settings(GtkButton *button, gpointer data) {
	(void)button;
	struct appearance *appearance = data;
	if (appearance->window != NULL) {
		gtk_window_present(GTK_WINDOW(appearance->window));
		return;
	}
	g_autoptr(GKeyFile) file = g_key_file_new();
	g_key_file_load_from_file(file, appearance->path, G_KEY_FILE_NONE, NULL);
	g_autofree char *theme = g_key_file_get_string(file, "Appearance", "theme", NULL);
	g_autofree char *wallpaper = g_key_file_get_string(file, "Appearance", "wallpaper", NULL);
	g_autofree char *image = g_key_file_get_string(file, "Appearance", "image", NULL);

	GtkWidget *window = gtk_application_window_new(appearance->app);
	appearance->window = window;
	gtk_widget_set_name(window, "tau-settings");
	gtk_window_set_title(GTK_WINDOW(window), "tauOS Settings");
	gtk_window_set_default_size(GTK_WINDOW(window), 480, -1);
	GtkWidget *header = gtk_header_bar_new();
	gtk_header_bar_set_title(GTK_HEADER_BAR(header), "Settings");
	gtk_header_bar_set_show_close_button(GTK_HEADER_BAR(header), TRUE);
	gtk_window_set_titlebar(GTK_WINDOW(window), header);
	g_signal_connect(window, "destroy", G_CALLBACK(close_settings), appearance);

	GtkWidget *layout = gtk_grid_new();
	gtk_container_set_border_width(GTK_CONTAINER(layout), 18);
	gtk_grid_set_row_spacing(GTK_GRID(layout), 12);
	gtk_grid_set_column_spacing(GTK_GRID(layout), 18);
	GtkWidget *notebook = gtk_notebook_new();
	gtk_notebook_set_show_border(GTK_NOTEBOOK(notebook), FALSE);
	gtk_notebook_append_page(GTK_NOTEBOOK(notebook), layout, gtk_label_new("Appearance"));
	gtk_notebook_append_page(GTK_NOTEBOOK(notebook), tau_display_page(), gtk_label_new("Display"));
	gtk_container_add(GTK_CONTAINER(window), notebook);

	GtkWidget *theme_combo = gtk_combo_box_text_new();
	appearance->theme = GTK_COMBO_BOX(theme_combo);
	gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(theme_combo), "dark", "Dark");
	gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(theme_combo), "light", "Light");
	gtk_combo_box_set_active_id(appearance->theme, g_strcmp0(theme, "light") == 0 ? "light" : "dark");
	add_row(GTK_GRID(layout), "_Shell theme", theme_combo, 0);

	GtkWidget *wall_combo = gtk_combo_box_text_new();
	appearance->wallpaper = GTK_COMBO_BOX(wall_combo);
	gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(wall_combo), "amsterdam", "Amsterdam");
	gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(wall_combo), "harbour", "Harbour at dusk");
	gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(wall_combo), "dunes", "Coastal dunes");
	gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(wall_combo), "image", "Custom image");
	if (wallpaper == NULL || !gtk_combo_box_set_active_id(appearance->wallpaper, wallpaper)) {
		gtk_combo_box_set_active_id(appearance->wallpaper, "amsterdam");
	}
	add_row(GTK_GRID(layout), "_Wallpaper", wall_combo, 1);

	GtkWidget *chooser = gtk_file_chooser_button_new("Choose Wallpaper", GTK_FILE_CHOOSER_ACTION_OPEN);
	appearance->image = GTK_FILE_CHOOSER(chooser);
	GtkFileFilter *filter = gtk_file_filter_new();
	gtk_file_filter_set_name(filter, "Images");
	gtk_file_filter_add_pixbuf_formats(filter);
	gtk_file_chooser_add_filter(appearance->image, filter);
	if (valid_image(image)) {
		gtk_file_chooser_set_filename(appearance->image, image);
	}
	add_row(GTK_GRID(layout), "_Image file", chooser, 2);
	g_signal_connect(wall_combo, "changed", G_CALLBACK(wallpaper_changed), chooser);
	wallpaper_changed(appearance->wallpaper, chooser);

	GtkWidget *status = gtk_label_new(NULL);
	appearance->status = GTK_LABEL(status);
	gtk_widget_set_halign(status, GTK_ALIGN_START);
	gtk_label_set_line_wrap(appearance->status, TRUE);
	gtk_grid_attach(GTK_GRID(layout), status, 0, 3, 2, 1);
	GtkWidget *apply = gtk_button_new_with_mnemonic("_Apply");
	gtk_widget_set_halign(apply, GTK_ALIGN_END);
	gtk_style_context_add_class(gtk_widget_get_style_context(apply), "suggested-action");
	g_signal_connect(apply, "clicked", G_CALLBACK(save_appearance), appearance);
	gtk_grid_attach(GTK_GRID(layout), apply, 1, 4, 1, 1);

	gtk_widget_show_all(window);
}

static void free_appearance(gpointer data) {
	struct appearance *appearance = data;
	gtk_style_context_remove_provider_for_screen(appearance->screen, GTK_STYLE_PROVIDER(appearance->css));
	g_object_unref(appearance->css);
	g_object_unref(appearance->screen);
	g_free(appearance->path);
	g_free(appearance);
}

GtkWidget *tau_settings_button(GtkApplication *app) {
	struct appearance *appearance = g_new0(struct appearance, 1);
	appearance->app = app;
	appearance->screen = g_object_ref(gdk_screen_get_default());
	appearance->css = gtk_css_provider_new();
	appearance->path = g_build_filename(g_get_user_config_dir(), "tauos", "appearance.ini", NULL);
	g_object_set_data_full(G_OBJECT(app), "tau-appearance", appearance, free_appearance);
	gtk_style_context_add_provider_for_screen(appearance->screen,
		GTK_STYLE_PROVIDER(appearance->css), GTK_STYLE_PROVIDER_PRIORITY_USER);

	g_autoptr(GKeyFile) file = g_key_file_new();
	g_key_file_load_from_file(file, appearance->path, G_KEY_FILE_NONE, NULL);
	g_autofree char *theme = g_key_file_get_string(file, "Appearance", "theme", NULL);
	g_autofree char *wallpaper = g_key_file_get_string(file, "Appearance", "wallpaper", NULL);
	g_autofree char *image = g_key_file_get_string(file, "Appearance", "image", NULL);
	apply_appearance(appearance, theme, wallpaper, image);

	GtkWidget *button = gtk_button_new_with_label("Settings");
	g_signal_connect(button, "clicked", G_CALLBACK(open_settings), appearance);
	return button;
}
