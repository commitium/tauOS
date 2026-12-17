/* SPDX-License-Identifier: GPL-3.0-only */
#include <errno.h>
#include <signal.h>
#include <sys/types.h>
#include <unistd.h>

#include <glib/gstdio.h>

#include "input.h"
#include "settings.h"
#include "style.h"

struct input_page {
	char *path;
	GtkComboBox *layout;
	GtkSpinButton *delay, *rate;
	GtkSwitch *natural, *tap;
	GtkRange *speed;
	GtkLabel *status;
};

static const char *const layouts[][2] = {
	{ "us", "English (US)" }, { "gb", "English (UK)" }, { "nl", "Dutch" },
	{ "de", "German" }, { "fr", "French" }, { "be", "Belgian" }, { "es", "Spanish" },
	{ "it", "Italian" }, { "pt", "Portuguese" }, { "br", "Portuguese (Brazil)" },
	{ "ch", "Swiss" }, { "se", "Swedish" }, { "no", "Norwegian" }, { "dk", "Danish" },
	{ "fi", "Finnish" }, { "pl", "Polish" }, { "cz", "Czech" }, { "hu", "Hungarian" },
	{ "tr", "Turkish" }, { "ru", "Russian" }, { "ua", "Ukrainian" }, { "gr", "Greek" },
	{ "jp", "Japanese" }, { "kr", "Korean" }, { "latam", "Spanish (Latin America)" },
};

// tau-session exports the compositor's process so Settings can ask it to reload.
static pid_t compositor_pid(void) {
	const char *text = g_getenv("TAUWAY_PID");
	if (text == NULL) {
		return 0;
	}
	char *end;
	gint64 pid = g_ascii_strtoll(text, &end, 10);
	if (*end != '\0' || pid <= 1 || pid == getpid() || pid > G_MAXINT) {
		return 0;
	}
	return (pid_t)pid;
}

static void save_input(GtkButton *button, gpointer data) {
	(void)button;
	struct input_page *page = data;
	const char *layout = gtk_combo_box_get_active_id(page->layout);
	g_autoptr(GKeyFile) file = g_key_file_new();
	g_key_file_load_from_file(file, page->path, G_KEY_FILE_KEEP_COMMENTS, NULL);
	g_key_file_set_string(file, "Keyboard", "layout", layout != NULL ? layout : "");
	g_key_file_set_integer(file, "Keyboard", "repeat-delay", gtk_spin_button_get_value_as_int(page->delay));
	g_key_file_set_integer(file, "Keyboard", "repeat-rate", gtk_spin_button_get_value_as_int(page->rate));
	g_key_file_set_boolean(file, "Pointer", "natural-scroll", gtk_switch_get_active(page->natural));
	g_key_file_set_boolean(file, "Pointer", "tap-to-click", gtk_switch_get_active(page->tap));
	char speed[G_ASCII_DTOSTR_BUF_SIZE];
	g_ascii_formatd(speed, sizeof(speed), "%.2f", gtk_range_get_value(page->speed));
	g_key_file_set_string(file, "Pointer", "speed", speed);

	g_autofree char *dir = g_path_get_dirname(page->path);
	g_autoptr(GError) error = NULL;
	if (g_mkdir_with_parents(dir, 0700) != 0) {
		gtk_label_set_text(page->status, g_strerror(errno));
		return;
	}
	if (!g_key_file_save_to_file(file, page->path, &error)) {
		gtk_label_set_text(page->status, error->message);
		return;
	}
	pid_t pid = compositor_pid();
	if (pid != 0 && kill(pid, SIGHUP) == 0) {
		gtk_label_set_text(page->status, "Keyboard and pointer settings applied.");
	} else {
		gtk_label_set_text(page->status, "Saved. The settings apply the next time you sign in.");
	}
}

static GtkWidget *switch_control(GtkSwitch **out, gboolean active) {
	GtkWidget *control = gtk_switch_new();
	gtk_switch_set_active(GTK_SWITCH(control), active);
	*out = GTK_SWITCH(control);
	return control;
}

static gboolean key_boolean(GKeyFile *file, const char *group, const char *key, gboolean fallback) {
	g_autoptr(GError) error = NULL;
	gboolean value = g_key_file_get_boolean(file, group, key, &error);
	return error != NULL ? fallback : value;
}

static int key_integer(GKeyFile *file, const char *group, const char *key, int fallback) {
	g_autoptr(GError) error = NULL;
	int value = g_key_file_get_integer(file, group, key, &error);
	return error != NULL ? fallback : value;
}

static void free_page(gpointer data) {
	struct input_page *page = data;
	g_free(page->path);
	g_free(page);
}

GtkWidget *tau_input_page(void) {
	struct input_page *page = g_new0(struct input_page, 1);
	page->path = g_build_filename(g_get_user_config_dir(), "tauos", "input.ini", NULL);
	g_autoptr(GKeyFile) file = g_key_file_new();
	g_key_file_load_from_file(file, page->path, G_KEY_FILE_NONE, NULL);
	g_autofree char *layout = g_key_file_get_string(file, "Keyboard", "layout", NULL);
	g_autofree char *speed = g_key_file_get_string(file, "Pointer", "speed", NULL);

	GtkWidget *content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
	GtkWidget *keyboard_title = gtk_label_new("KEYBOARD");
	gtk_label_set_xalign(GTK_LABEL(keyboard_title), 0);
	tau_style_add_class(keyboard_title, "tau-section");
	gtk_box_pack_start(GTK_BOX(content), keyboard_title, FALSE, FALSE, 0);
	GtkWidget *keyboard = tau_settings_card();
	gtk_box_pack_start(GTK_BOX(content), keyboard, FALSE, FALSE, 0);

	GtkWidget *layout_combo = gtk_combo_box_text_new();
	gtk_widget_set_name(layout_combo, "tau-keyboard-layout");
	page->layout = GTK_COMBO_BOX(layout_combo);
	gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(layout_combo), "", "System default");
	for (unsigned i = 0; i < G_N_ELEMENTS(layouts); i++) {
		gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(layout_combo), layouts[i][0], layouts[i][1]);
	}
	if (layout != NULL && layout[0] != '\0' && !gtk_combo_box_set_active_id(page->layout, layout)) {
		// Keep a layout written by hand, such as "us,nl", selectable.
		gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(layout_combo), layout, layout);
		gtk_combo_box_set_active_id(page->layout, layout);
	} else if (layout == NULL || layout[0] == '\0') {
		gtk_combo_box_set_active_id(page->layout, "");
	}
	tau_settings_row(GTK_GRID(keyboard), 0, "_Layout", NULL, layout_combo);

	GtkWidget *delay = gtk_spin_button_new_with_range(100, 2000, 50);
	page->delay = GTK_SPIN_BUTTON(delay);
	gtk_spin_button_set_value(page->delay, key_integer(file, "Keyboard", "repeat-delay", 600));
	tau_settings_row(GTK_GRID(keyboard), 1, "Repeat _delay", "Milliseconds before a held key repeats", delay);
	GtkWidget *rate = gtk_spin_button_new_with_range(1, 100, 1);
	page->rate = GTK_SPIN_BUTTON(rate);
	gtk_spin_button_set_value(page->rate, key_integer(file, "Keyboard", "repeat-rate", 25));
	tau_settings_row(GTK_GRID(keyboard), 2, "Repeat _rate", "Characters per second", rate);

	GtkWidget *pointer_title = gtk_label_new("MOUSE & TOUCHPAD");
	gtk_label_set_xalign(GTK_LABEL(pointer_title), 0);
	tau_style_add_class(pointer_title, "tau-section");
	gtk_widget_set_margin_top(pointer_title, 8);
	gtk_box_pack_start(GTK_BOX(content), pointer_title, FALSE, FALSE, 0);
	GtkWidget *pointer = tau_settings_card();
	gtk_box_pack_start(GTK_BOX(content), pointer, FALSE, FALSE, 0);

	GtkWidget *speed_scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, -1, 1, 0.1);
	page->speed = GTK_RANGE(speed_scale);
	gtk_scale_set_draw_value(GTK_SCALE(speed_scale), FALSE);
	gtk_scale_add_mark(GTK_SCALE(speed_scale), 0, GTK_POS_BOTTOM, NULL);
	gtk_widget_set_size_request(speed_scale, 200, -1);
	gtk_range_set_value(page->speed, speed != NULL ? g_ascii_strtod(speed, NULL) : 0);
	tau_settings_row(GTK_GRID(pointer), 0, "Pointer _speed", NULL, speed_scale);
	tau_settings_row(GTK_GRID(pointer), 1, "_Natural scrolling",
		"Content follows your fingers, like a touch screen",
		switch_control(&page->natural, key_boolean(file, "Pointer", "natural-scroll", FALSE)));
	tau_settings_row(GTK_GRID(pointer), 2, "_Tap to click", "Touchpads only",
		switch_control(&page->tap, key_boolean(file, "Pointer", "tap-to-click", TRUE)));

	GtkWidget *status = gtk_label_new(NULL);
	page->status = GTK_LABEL(status);
	GtkWidget *apply = gtk_button_new_with_mnemonic("_Apply");
	gtk_widget_set_name(apply, "tau-input-apply");
	g_signal_connect(apply, "clicked", G_CALLBACK(save_input), page);
	gtk_box_pack_start(GTK_BOX(content), tau_settings_footer(status, apply), FALSE, FALSE, 0);
	GtkWidget *result = tau_settings_page("Keyboard & Pointer",
		"Layout, key repeat, scrolling and touchpad behavior.", content);
	g_object_set_data_full(G_OBJECT(result), "tau-input", page, free_page);
	return result;
}
