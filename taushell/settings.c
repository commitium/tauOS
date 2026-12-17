/* SPDX-License-Identifier: GPL-3.0-only */
#include <errno.h>
#include <stdbool.h>
#include <sys/utsname.h>

#include <glib/gstdio.h>

#include "display.h"
#include "input.h"
#include "settings.h"
#include "style.h"
#include "tauos-version.h"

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
	const char *wall_style =
		"#tau-wallpaper { background-image: linear-gradient(140deg, #101d34, #194653 62%, #28766b); }";
	g_autofree char *custom_style = NULL;
	if (g_strcmp0(wallpaper, "harbour") == 0) {
		wall_style = "#tau-wallpaper { background-image: linear-gradient(140deg, #26192c, #8a3c50 65%, #e08561); }";
	} else if (g_strcmp0(wallpaper, "dunes") == 0) {
		wall_style = "#tau-wallpaper { background-image: linear-gradient(140deg, #292c26, #707653 65%, #c0a46b); }";
	} else if (g_strcmp0(wallpaper, "polder") == 0) {
		wall_style = "#tau-wallpaper { background-image: linear-gradient(160deg, #c9e4ea, #7fb7c1 45%, #2f6e73); }";
	} else if (g_strcmp0(wallpaper, "image") == 0 && valid_image(image)) {
		g_autofree char *uri = g_filename_to_uri(image, NULL, NULL);
		g_autofree char *escaped_uri = g_strescape(uri, NULL);
		custom_style = g_strdup_printf("#tau-wallpaper { background-image: url(\"%s\");"
			" background-size: cover; background-position: center; background-repeat: no-repeat; }",
			escaped_uri);
		wall_style = custom_style;
	}

	g_autofree char *shell = tau_style_css(light);
	g_autofree char *css = g_strconcat(shell, wall_style, NULL);
	gtk_css_provider_load_from_data(appearance->css, css, -1, NULL);
	GtkSettings *gtk_settings = gtk_settings_get_for_screen(appearance->screen);
	g_object_set(gtk_settings, "gtk-application-prefer-dark-theme", !light, NULL);
}

static void set_status(GtkLabel *status, const char *text, gboolean error) {
	gtk_label_set_text(status, text);
	GtkStyleContext *style = gtk_widget_get_style_context(GTK_WIDGET(status));
	if (error) {
		gtk_style_context_add_class(style, "tau-error");
	} else {
		gtk_style_context_remove_class(style, "tau-error");
	}
}

static void save_appearance(GtkButton *button, gpointer data) {
	(void)button;
	struct appearance *appearance = data;
	const char *theme = gtk_combo_box_get_active_id(appearance->theme);
	const char *wallpaper = gtk_combo_box_get_active_id(appearance->wallpaper);
	g_autofree char *image = gtk_file_chooser_get_filename(appearance->image);
	if (g_strcmp0(wallpaper, "image") == 0 && !valid_image(image)) {
		set_status(appearance->status, "Choose a readable image file.", TRUE);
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
		set_status(appearance->status, g_strerror(errno), TRUE);
		return;
	}
	g_autoptr(GError) error = NULL;
	if (!g_key_file_save_to_file(file, appearance->path, &error)) {
		set_status(appearance->status, error->message, TRUE);
		return;
	}
	apply_appearance(appearance, theme, wallpaper, image);
	set_status(appearance->status, "Appearance saved.", FALSE);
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

GtkWidget *tau_settings_page(const char *title, const char *subtitle, GtkWidget *content) {
	GtkWidget *page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 16);
	gtk_container_set_border_width(GTK_CONTAINER(page), 24);
	GtkWidget *titles = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
	gtk_box_pack_start(GTK_BOX(page), titles, FALSE, FALSE, 0);
	GtkWidget *heading = gtk_label_new(title);
	gtk_label_set_xalign(GTK_LABEL(heading), 0);
	tau_style_add_class(heading, "tau-title");
	gtk_box_pack_start(GTK_BOX(titles), heading, FALSE, FALSE, 0);
	if (subtitle != NULL) {
		GtkWidget *detail = gtk_label_new(subtitle);
		gtk_label_set_xalign(GTK_LABEL(detail), 0);
		gtk_label_set_line_wrap(GTK_LABEL(detail), TRUE);
		tau_style_add_class(detail, "tau-dim");
		gtk_box_pack_start(GTK_BOX(titles), detail, FALSE, FALSE, 0);
	}
	gtk_box_pack_start(GTK_BOX(page), content, TRUE, TRUE, 0);
	GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
	gtk_container_add(GTK_CONTAINER(scroll), page);
	return scroll;
}

GtkWidget *tau_settings_card(void) {
	GtkWidget *grid = gtk_grid_new();
	tau_style_add_class(grid, "card");
	gtk_grid_set_row_spacing(GTK_GRID(grid), 14);
	gtk_grid_set_column_spacing(GTK_GRID(grid), 24);
	return grid;
}

void tau_settings_row(GtkGrid *grid, int row, const char *label, const char *detail, GtkWidget *control) {
	GtkWidget *titles = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
	gtk_widget_set_valign(titles, GTK_ALIGN_CENTER);
	GtkWidget *name = gtk_label_new_with_mnemonic(label);
	gtk_label_set_xalign(GTK_LABEL(name), 0);
	gtk_label_set_mnemonic_widget(GTK_LABEL(name), control);
	gtk_box_pack_start(GTK_BOX(titles), name, FALSE, FALSE, 0);
	if (detail != NULL) {
		GtkWidget *hint = gtk_label_new(detail);
		gtk_label_set_xalign(GTK_LABEL(hint), 0);
		gtk_label_set_line_wrap(GTK_LABEL(hint), TRUE);
		gtk_label_set_max_width_chars(GTK_LABEL(hint), 48);
		tau_style_add_class(hint, "tau-dim");
		gtk_box_pack_start(GTK_BOX(titles), hint, FALSE, FALSE, 0);
	}
	gtk_widget_set_hexpand(titles, TRUE);
	gtk_widget_set_valign(control, GTK_ALIGN_CENTER);
	gtk_widget_set_halign(control, GTK_ALIGN_END);
	gtk_grid_attach(grid, titles, 0, row, 1, 1);
	gtk_grid_attach(grid, control, 1, row, 1, 1);
}

GtkWidget *tau_settings_footer(GtkWidget *status, GtkWidget *button) {
	GtkWidget *footer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
	gtk_label_set_xalign(GTK_LABEL(status), 0);
	gtk_label_set_line_wrap(GTK_LABEL(status), TRUE);
	gtk_box_pack_start(GTK_BOX(footer), status, TRUE, TRUE, 0);
	tau_style_add_class(button, "suggested-action");
	gtk_widget_set_valign(button, GTK_ALIGN_CENTER);
	gtk_box_pack_end(GTK_BOX(footer), button, FALSE, FALSE, 0);
	return footer;
}

static GtkWidget *appearance_page(struct appearance *appearance) {
	g_autoptr(GKeyFile) file = g_key_file_new();
	g_key_file_load_from_file(file, appearance->path, G_KEY_FILE_NONE, NULL);
	g_autofree char *theme = g_key_file_get_string(file, "Appearance", "theme", NULL);
	g_autofree char *wallpaper = g_key_file_get_string(file, "Appearance", "wallpaper", NULL);
	g_autofree char *image = g_key_file_get_string(file, "Appearance", "image", NULL);

	GtkWidget *content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 16);
	GtkWidget *card = tau_settings_card();
	gtk_box_pack_start(GTK_BOX(content), card, FALSE, FALSE, 0);

	GtkWidget *theme_combo = gtk_combo_box_text_new();
	gtk_widget_set_name(theme_combo, "tau-theme");
	appearance->theme = GTK_COMBO_BOX(theme_combo);
	gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(theme_combo), "dark", "Dark");
	gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(theme_combo), "light", "Light");
	gtk_combo_box_set_active_id(appearance->theme, g_strcmp0(theme, "light") == 0 ? "light" : "dark");
	tau_settings_row(GTK_GRID(card), 0, "_Style", "Colors for the panel and tauShell windows", theme_combo);

	GtkWidget *wall_combo = gtk_combo_box_text_new();
	gtk_widget_set_name(wall_combo, "tau-wallpaper-choice");
	appearance->wallpaper = GTK_COMBO_BOX(wall_combo);
	gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(wall_combo), "amsterdam", "Amsterdam");
	gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(wall_combo), "harbour", "Harbour at dusk");
	gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(wall_combo), "dunes", "Coastal dunes");
	gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(wall_combo), "polder", "Polder morning");
	gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(wall_combo), "image", "Custom image");
	if (wallpaper == NULL || !gtk_combo_box_set_active_id(appearance->wallpaper, wallpaper)) {
		gtk_combo_box_set_active_id(appearance->wallpaper, "amsterdam");
	}
	tau_settings_row(GTK_GRID(card), 1, "_Wallpaper", NULL, wall_combo);

	GtkWidget *chooser = gtk_file_chooser_button_new("Choose Wallpaper", GTK_FILE_CHOOSER_ACTION_OPEN);
	gtk_widget_set_name(chooser, "tau-wallpaper-image");
	gtk_widget_set_size_request(chooser, 200, -1);
	appearance->image = GTK_FILE_CHOOSER(chooser);
	GtkFileFilter *filter = gtk_file_filter_new();
	gtk_file_filter_set_name(filter, "Images");
	gtk_file_filter_add_pixbuf_formats(filter);
	gtk_file_chooser_add_filter(appearance->image, filter);
	if (valid_image(image)) {
		gtk_file_chooser_set_filename(appearance->image, image);
	}
	tau_settings_row(GTK_GRID(card), 2, "_Image file", "Used with the custom image wallpaper", chooser);
	g_signal_connect(wall_combo, "changed", G_CALLBACK(wallpaper_changed), chooser);
	wallpaper_changed(appearance->wallpaper, chooser);

	GtkWidget *status = gtk_label_new(NULL);
	appearance->status = GTK_LABEL(status);
	GtkWidget *apply = gtk_button_new_with_mnemonic("_Apply");
	gtk_widget_set_name(apply, "tau-appearance-apply");
	g_signal_connect(apply, "clicked", G_CALLBACK(save_appearance), appearance);
	gtk_box_pack_start(GTK_BOX(content), tau_settings_footer(status, apply), FALSE, FALSE, 0);
	return tau_settings_page("Appearance", "Choose how the desktop looks.", content);
}

static char *system_details(void) {
	struct utsname system;
	g_autofree char *kernel = uname(&system) == 0 ?
		g_strdup_printf("%s %s (%s)", system.sysname, system.release, system.machine) : g_strdup("Unknown");
	const char *session = g_getenv("XDG_SESSION_TYPE");
	return g_strdup_printf("tauOS %s\ntauShell %s\nKernel: %s\nSession: %s\nGTK: %u.%u.%u",
		TAUOS_VERSION, TAUOS_VERSION, kernel, session != NULL ? session : "unknown",
		gtk_get_major_version(), gtk_get_minor_version(), gtk_get_micro_version());
}

static void copy_details(GtkButton *button, gpointer data) {
	GtkClipboard *clipboard = gtk_widget_get_clipboard(GTK_WIDGET(button), GDK_SELECTION_CLIPBOARD);
	gtk_clipboard_set_text(clipboard, data, -1);
	gtk_button_set_label(button, "Copied");
}

static GtkWidget *about_page(void) {
	GtkWidget *content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 16);
	GtkWidget *card = tau_settings_card();
	gtk_box_pack_start(GTK_BOX(content), card, FALSE, FALSE, 0);
	struct utsname system;
	g_autofree char *kernel = uname(&system) == 0 ?
		g_strdup_printf("%s %s", system.sysname, system.release) : g_strdup("Unknown");
	const char *rows[][2] = {
		{ "tauOS", TAUOS_VERSION },
		{ "Release", "Amsterdam" },
		{ "Kernel", kernel },
	};
	for (unsigned i = 0; i < G_N_ELEMENTS(rows); i++) {
		GtkWidget *value = gtk_label_new(rows[i][1]);
		gtk_label_set_selectable(GTK_LABEL(value), TRUE);
		tau_style_add_class(value, "tau-dim");
		tau_settings_row(GTK_GRID(card), i, rows[i][0], NULL, value);
	}
	GtkWidget *note = gtk_label_new("Testing a pre-release? Copy these details into your report "
		"so the team knows which build you used.");
	GtkWidget *copy = gtk_button_new_with_label("Copy System Details");
	char *details = system_details();
	g_signal_connect_data(copy, "clicked", G_CALLBACK(copy_details), details,
		(GClosureNotify)(void (*)(void))g_free, 0);
	GtkWidget *footer = tau_settings_footer(note, copy);
	tau_style_add_class(note, "tau-dim");
	gtk_box_pack_start(GTK_BOX(content), footer, FALSE, FALSE, 0);
	return tau_settings_page("About", "This computer and the tauOS build it runs.", content);
}

static void open_settings(GtkButton *button, gpointer data) {
	(void)button;
	struct appearance *appearance = data;
	if (appearance->window != NULL) {
		gtk_window_present(GTK_WINDOW(appearance->window));
		return;
	}

	GtkWidget *window = gtk_application_window_new(appearance->app);
	appearance->window = window;
	gtk_widget_set_name(window, "tau-settings");
	tau_style_add_class(window, "tau-window");
	gtk_window_set_title(GTK_WINDOW(window), "tauOS Settings");
	gtk_window_set_default_size(GTK_WINDOW(window), 760, 540);
	GtkWidget *header = gtk_header_bar_new();
	gtk_header_bar_set_title(GTK_HEADER_BAR(header), "Settings");
	gtk_header_bar_set_show_close_button(GTK_HEADER_BAR(header), TRUE);
	gtk_window_set_titlebar(GTK_WINDOW(window), header);
	g_signal_connect(window, "destroy", G_CALLBACK(close_settings), appearance);

	GtkWidget *stack = gtk_stack_new();
	gtk_widget_set_name(stack, "tau-settings-pages");
	gtk_stack_set_transition_type(GTK_STACK(stack), GTK_STACK_TRANSITION_TYPE_CROSSFADE);
	gtk_stack_add_titled(GTK_STACK(stack), appearance_page(appearance), "appearance", "Appearance");
	gtk_stack_add_titled(GTK_STACK(stack), tau_settings_page("Displays",
		"Resolution, scale and arrangement of each connected display.", tau_display_page()),
		"display", "Displays");
	gtk_stack_add_titled(GTK_STACK(stack), tau_input_page(), "input", "Keyboard & Pointer");
	gtk_stack_add_titled(GTK_STACK(stack), about_page(), "about", "About");
	GtkWidget *sidebar = gtk_stack_sidebar_new();
	gtk_stack_sidebar_set_stack(GTK_STACK_SIDEBAR(sidebar), GTK_STACK(stack));
	gtk_widget_set_size_request(sidebar, 200, -1);
	GtkWidget *body = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
	gtk_box_pack_start(GTK_BOX(body), sidebar, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(body), stack, TRUE, TRUE, 0);
	gtk_container_add(GTK_CONTAINER(window), body);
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

	GtkWidget *button = tau_icon_button("emblem-system-symbolic", "Settings", "Settings");
	g_signal_connect(button, "clicked", G_CALLBACK(open_settings), appearance);
	return button;
}
