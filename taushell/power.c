/* SPDX-License-Identifier: GPL-3.0-only */
#include "power.h"
#include "style.h"

static const char doas[] = "/usr/local/bin/doas";

struct session_dialog {
	GtkApplication *app;
	GtkWidget *window, *heading, *detail, *actions;
};

static void set_message(struct session_dialog *session, const char *heading, const char *detail) {
	gtk_label_set_text(GTK_LABEL(session->heading), heading);
	gtk_label_set_text(GTK_LABEL(session->detail), detail);
}

static void power_finished(GObject *source, GAsyncResult *result, gpointer data) {
	GtkWidget *window = data;
	struct session_dialog *session = g_object_get_data(G_OBJECT(window), "tau-session");
	g_autoptr(GError) error = NULL;
	g_autofree char *detail = NULL;
	gboolean communicated = g_subprocess_communicate_utf8_finish(G_SUBPROCESS(source),
		result, NULL, &detail, &error);
	if (session == NULL) {
		// The dialog closed while the command ran.
	} else if (communicated && g_subprocess_get_successful(G_SUBPROCESS(source))) {
		gtk_widget_destroy(window);
	} else {
		set_message(session, "Power action failed",
			error != NULL ? error->message :
				detail != NULL && *detail != '\0' ? g_strstrip(detail) : "The shutdown command exited with an error.");
		gtk_widget_set_sensitive(session->actions, TRUE);
	}
	g_object_unref(window);
}

static void run_power(struct session_dialog *session, gboolean restart) {
	g_autoptr(GError) error = NULL;
	g_autoptr(GSubprocess) process = g_subprocess_new(
		G_SUBPROCESS_FLAGS_STDOUT_SILENCE | G_SUBPROCESS_FLAGS_STDERR_PIPE,
		&error, doas, "-n", "/sbin/shutdown", restart ? "-r" : "-p", "now", NULL);
	if (process == NULL) {
		set_message(session, "Power action failed", error->message);
		return;
	}
	gtk_widget_set_sensitive(session->actions, FALSE);
	set_message(session, restart ? "Restarting…" : "Shutting down…", "");
	g_subprocess_communicate_utf8_async(process, NULL, NULL, power_finished,
		g_object_ref(session->window));
}

static void log_out(GtkButton *button, gpointer data) {
	(void)button;
	struct session_dialog *session = data;
	g_application_quit(G_APPLICATION(session->app));
}

static void restart(GtkButton *button, gpointer data) {
	(void)button;
	run_power(data, TRUE);
}

static void shut_down(GtkButton *button, gpointer data) {
	(void)button;
	run_power(data, FALSE);
}

static gboolean close_on_escape(GtkWidget *window, GdkEventKey *event, gpointer data) {
	(void)data;
	if (event->keyval == GDK_KEY_Escape) {
		gtk_widget_destroy(window);
		return TRUE;
	}
	return FALSE;
}

static GtkWidget *action_button(const char *icon, const char *mnemonic, GCallback callback,
		struct session_dialog *session) {
	GtkWidget *button = gtk_button_new();
	GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
	gtk_container_set_border_width(GTK_CONTAINER(box), 8);
	if (gtk_icon_theme_has_icon(gtk_icon_theme_get_default(), icon)) {
		GtkWidget *image = gtk_image_new_from_icon_name(icon, GTK_ICON_SIZE_DND);
		gtk_box_pack_start(GTK_BOX(box), image, FALSE, FALSE, 0);
	}
	GtkWidget *label = gtk_label_new_with_mnemonic(mnemonic);
	gtk_label_set_mnemonic_widget(GTK_LABEL(label), button);
	gtk_box_pack_start(GTK_BOX(box), label, FALSE, FALSE, 0);
	gtk_container_add(GTK_CONTAINER(button), box);
	gtk_widget_set_size_request(button, 112, -1);
	g_signal_connect(button, "clicked", callback, session);
	return button;
}

static void close_session(GtkWidget *window, gpointer data) {
	GtkWidget *button = data;
	g_object_set_data(G_OBJECT(window), "tau-session", NULL);
	g_object_set_data(G_OBJECT(button), "power-dialog", NULL);
}

static void open_session(GtkButton *button, gpointer data) {
	GtkWidget *existing = g_object_get_data(G_OBJECT(button), "power-dialog");
	if (existing != NULL) {
		gtk_window_present(GTK_WINDOW(existing));
		return;
	}
	struct session_dialog *session = g_new0(struct session_dialog, 1);
	session->app = data;
	GtkWidget *window = gtk_application_window_new(session->app);
	session->window = window;
	g_object_set_data_full(G_OBJECT(window), "tau-session", session, g_free);
	tau_style_add_class(window, "tau-window");
	gtk_window_set_resizable(GTK_WINDOW(window), FALSE);
	GtkWidget *header = gtk_header_bar_new();
	gtk_header_bar_set_show_close_button(GTK_HEADER_BAR(header), TRUE);
	gtk_window_set_titlebar(GTK_WINDOW(window), header);
	gtk_window_set_title(GTK_WINDOW(window), "Power");

	GtkWidget *content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
	gtk_container_set_border_width(GTK_CONTAINER(content), 24);
	gtk_container_add(GTK_CONTAINER(window), content);
	session->heading = gtk_label_new(NULL);
	tau_style_add_class(session->heading, "tau-title");
	session->detail = gtk_label_new(NULL);
	tau_style_add_class(session->detail, "tau-dim");
	gtk_label_set_line_wrap(GTK_LABEL(session->detail), TRUE);
	gtk_label_set_max_width_chars(GTK_LABEL(session->detail), 44);
	gtk_label_set_justify(GTK_LABEL(session->detail), GTK_JUSTIFY_CENTER);
	set_message(session, "End your session?", "Save your work in any open applications before continuing.");
	gtk_box_pack_start(GTK_BOX(content), session->heading, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(content), session->detail, FALSE, FALSE, 0);

	session->actions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
	gtk_widget_set_halign(session->actions, GTK_ALIGN_CENTER);
	gtk_widget_set_margin_top(session->actions, 18);
	GtkWidget *logout = action_button("system-log-out-symbolic", "_Log Out", G_CALLBACK(log_out), session);
	GtkWidget *reboot = action_button("system-reboot-symbolic", "_Restart", G_CALLBACK(restart), session);
	GtkWidget *power = action_button("system-shutdown-symbolic", "Shut _Down", G_CALLBACK(shut_down), session);
	gboolean authorized = g_file_test(doas, G_FILE_TEST_IS_EXECUTABLE);
	for (GtkWidget **item = (GtkWidget *[]){ reboot, power, NULL }; *item != NULL; item++) {
		gtk_widget_set_sensitive(*item, authorized);
		if (!authorized) {
			gtk_widget_set_tooltip_text(*item, "This session is not authorized to shut down the computer.");
		}
	}
	tau_style_add_class(power, "destructive-action");
	gtk_box_pack_start(GTK_BOX(session->actions), logout, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(session->actions), reboot, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(session->actions), power, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(content), session->actions, FALSE, FALSE, 0);

	g_object_set_data(G_OBJECT(button), "power-dialog", window);
	g_signal_connect_object(window, "destroy", G_CALLBACK(close_session), button, 0);
	g_signal_connect(window, "key-press-event", G_CALLBACK(close_on_escape), NULL);
	gtk_widget_show_all(window);
	gtk_widget_grab_focus(logout);
}

GtkWidget *tau_power_button(GtkApplication *app) {
	GtkWidget *button = tau_icon_button("system-shutdown-symbolic", "Power", "Log out, restart or shut down");
	gtk_widget_set_name(button, "tau-power");
	g_signal_connect(button, "clicked", G_CALLBACK(open_session), app);
	return button;
}
