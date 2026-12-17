/* SPDX-License-Identifier: GPL-3.0-only */
#include "../taushell/settings.h"

static GtkApplication *test_application(const char *id) {
	GtkApplication *app = gtk_application_new(id, G_APPLICATION_NON_UNIQUE);
	g_autoptr(GError) error = NULL;
	if (!g_application_register(G_APPLICATION(app), NULL, &error)) {
		g_error("Could not register test GTK application: %s", error->message);
	}
	return app;
}

static GtkWidget *find_named(GtkWidget *widget, const char *name) {
	if (g_strcmp0(gtk_widget_get_name(widget), name) == 0) {
		return widget;
	}
	GtkWidget *found = NULL;
	if (GTK_IS_CONTAINER(widget)) {
		GList *children = gtk_container_get_children(GTK_CONTAINER(widget));
		for (GList *entry = children; entry != NULL && found == NULL; entry = entry->next) {
			found = find_named(entry->data, name);
		}
		g_list_free(children);
	}
	return found;
}

static GtkWidget *open_settings(GtkApplication *app, GtkWidget *button) {
	gtk_button_clicked(GTK_BUTTON(button));
	GList *windows = gtk_application_get_windows(app);
	g_assert_nonnull(windows);
	return windows->data;
}

static GtkWidget *named(GtkWidget *window, const char *name) {
	GtkWidget *widget = find_named(window, name);
	g_assert_nonnull(widget);
	return widget;
}

static gboolean dark_theme(void) {
	gboolean dark;
	g_object_get(gtk_settings_get_default(), "gtk-application-prefer-dark-theme", &dark, NULL);
	return dark;
}

int main(void) {
	g_autoptr(GtkApplication) app = test_application("org.tauos.AppearanceTest");
	g_autoptr(GtkWidget) button = g_object_ref_sink(tau_settings_button(app));
	g_assert_true(dark_theme());
	GtkWidget *window = open_settings(app, button);
	GtkComboBox *theme = GTK_COMBO_BOX(named(window, "tau-theme"));
	GtkComboBox *wallpaper = GTK_COMBO_BOX(named(window, "tau-wallpaper-choice"));
	GtkWidget *chooser = named(window, "tau-wallpaper-image");
	GtkButton *apply = GTK_BUTTON(named(window, "tau-appearance-apply"));
	// The Keyboard & Pointer page saves its own file without a running compositor.
	g_assert_nonnull(named(window, "tau-keyboard-layout"));
	g_assert_cmpstr(gtk_combo_box_get_active_id(wallpaper), ==, "amsterdam");
	g_assert_false(gtk_widget_get_sensitive(chooser));

	gtk_combo_box_set_active_id(theme, "light");
	gtk_combo_box_set_active_id(wallpaper, "image");
	g_assert_true(gtk_widget_get_sensitive(chooser));
	gtk_button_clicked(apply);
	g_autofree char *config = g_build_filename(g_get_user_config_dir(), "tauos", "appearance.ini", NULL);
	g_assert_false(g_file_test(config, G_FILE_TEST_EXISTS));
	g_assert_true(dark_theme());

	gtk_combo_box_set_active_id(wallpaper, "harbour");
	gtk_button_clicked(apply);
	g_assert_false(dark_theme());
	g_autoptr(GKeyFile) file = g_key_file_new();
	g_assert_true(g_key_file_load_from_file(file, config, G_KEY_FILE_NONE, NULL));
	g_autofree char *preset = g_key_file_get_string(file, "Appearance", "wallpaper", NULL);
	g_assert_cmpstr(preset, ==, "harbour");
	gtk_widget_destroy(window);
	g_clear_object(&button);

	g_object_set(gtk_settings_get_default(), "gtk-application-prefer-dark-theme", TRUE, NULL);
	button = g_object_ref_sink(tau_settings_button(app));
	g_assert_false(dark_theme());
	window = open_settings(app, button);
	wallpaper = GTK_COMBO_BOX(named(window, "tau-wallpaper-choice"));
	g_assert_cmpstr(gtk_combo_box_get_active_id(wallpaper), ==, "harbour");

	GtkComboBox *layout = GTK_COMBO_BOX(named(window, "tau-keyboard-layout"));
	gtk_combo_box_set_active_id(layout, "nl");
	gtk_button_clicked(GTK_BUTTON(named(window, "tau-input-apply")));
	g_autofree char *input = g_build_filename(g_get_user_config_dir(), "tauos", "input.ini", NULL);
	g_autoptr(GKeyFile) keys = g_key_file_new();
	g_assert_true(g_key_file_load_from_file(keys, input, G_KEY_FILE_NONE, NULL));
	g_autofree char *saved_layout = g_key_file_get_string(keys, "Keyboard", "layout", NULL);
	g_assert_cmpstr(saved_layout, ==, "nl");
	g_assert_false(g_key_file_get_boolean(keys, "Pointer", "natural-scroll", NULL));
	gtk_widget_destroy(window);
	return 0;
}
