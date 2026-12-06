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

static GtkGrid *open_settings(GtkApplication *app, GtkWidget *button) {
	gtk_button_clicked(GTK_BUTTON(button));
	GList *windows = gtk_application_get_windows(app);
	g_assert_nonnull(windows);
	GtkWidget *child = gtk_bin_get_child(GTK_BIN(windows->data));
	g_assert_true(GTK_IS_NOTEBOOK(child));
	return GTK_GRID(gtk_notebook_get_nth_page(GTK_NOTEBOOK(child), 0));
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
	GtkGrid *grid = open_settings(app, button);
	GtkComboBox *theme = GTK_COMBO_BOX(gtk_grid_get_child_at(grid, 1, 0));
	GtkComboBox *wallpaper = GTK_COMBO_BOX(gtk_grid_get_child_at(grid, 1, 1));
	GtkWidget *chooser = gtk_grid_get_child_at(grid, 1, 2);
	GtkButton *apply = GTK_BUTTON(gtk_grid_get_child_at(grid, 1, 4));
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
	gtk_widget_destroy(gtk_widget_get_toplevel(GTK_WIDGET(grid)));
	g_clear_object(&button);

	g_object_set(gtk_settings_get_default(), "gtk-application-prefer-dark-theme", TRUE, NULL);
	button = g_object_ref_sink(tau_settings_button(app));
	g_assert_false(dark_theme());
	grid = open_settings(app, button);
	wallpaper = GTK_COMBO_BOX(gtk_grid_get_child_at(grid, 1, 1));
	g_assert_cmpstr(gtk_combo_box_get_active_id(wallpaper), ==, "harbour");
	gtk_widget_destroy(gtk_widget_get_toplevel(GTK_WIDGET(grid)));
	return 0;
}
