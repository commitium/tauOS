/* SPDX-License-Identifier: GPL-3.0-only */
#include "power.h"

enum { POWER_OFF = 1, POWER_RESTART = 2 };

static const char doas[] = "/usr/local/bin/doas";

static void power_finished(GObject *source, GAsyncResult *result, gpointer data) {
	GtkWidget *dialog = data;
	g_autoptr(GError) error = NULL;
	g_autofree char *detail = NULL;
	gboolean communicated = g_subprocess_communicate_utf8_finish(G_SUBPROCESS(source),
		result, NULL, &detail, &error);
	if (communicated && g_subprocess_get_successful(G_SUBPROCESS(source))) {
		gtk_widget_destroy(dialog);
	} else {
		gtk_message_dialog_set_markup(GTK_MESSAGE_DIALOG(dialog), "Power action failed");
		gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dialog), "%s",
			error != NULL ? error->message :
				detail != NULL && *detail != '\0' ? g_strstrip(detail) : "The shutdown command exited with an error.");
		gtk_dialog_set_response_sensitive(GTK_DIALOG(dialog), GTK_RESPONSE_CANCEL, TRUE);
	}
	g_object_unref(dialog);
}

static void power_response(GtkDialog *dialog, int response, gpointer data) {
	(void)data;
	if (response != POWER_OFF && response != POWER_RESTART) {
		gtk_widget_destroy(GTK_WIDGET(dialog));
		return;
	}
	g_autoptr(GError) error = NULL;
	g_autoptr(GSubprocess) process = g_subprocess_new(
		G_SUBPROCESS_FLAGS_STDOUT_SILENCE | G_SUBPROCESS_FLAGS_STDERR_PIPE,
		&error, doas, "-n", "/sbin/shutdown", response == POWER_RESTART ? "-r" : "-p",
		"now", NULL);
	gtk_dialog_set_response_sensitive(dialog, POWER_OFF, FALSE);
	gtk_dialog_set_response_sensitive(dialog, POWER_RESTART, FALSE);
	if (process == NULL) {
		gtk_message_dialog_set_markup(GTK_MESSAGE_DIALOG(dialog), "Power action failed");
		gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dialog), "%s", error->message);
		return;
	}
	gtk_dialog_set_response_sensitive(dialog, GTK_RESPONSE_CANCEL, FALSE);
	gtk_message_dialog_set_markup(GTK_MESSAGE_DIALOG(dialog),
		response == POWER_RESTART ? "Restart requested" : "Shut down requested");
	gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dialog), "%s", "");
	g_subprocess_communicate_utf8_async(process, NULL, NULL, power_finished, g_object_ref(dialog));
}

static void clear_power_dialog(GtkWidget *dialog, GtkButton *button) {
	(void)dialog;
	g_object_set_data(G_OBJECT(button), "power-dialog", NULL);
}

static void open_power(GtkButton *button, gpointer data) {
	GtkWidget *dialog = g_object_get_data(G_OBJECT(button), "power-dialog");
	if (dialog != NULL) {
		gtk_window_present(GTK_WINDOW(dialog));
		return;
	}
	GtkApplication *app = data;
	dialog = gtk_message_dialog_new(NULL, 0, GTK_MESSAGE_QUESTION, GTK_BUTTONS_NONE,
		"Shut down or restart?");
	gtk_window_set_application(GTK_WINDOW(dialog), app);
	gtk_window_set_title(GTK_WINDOW(dialog), "Power");
	gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dialog),
		"Save your work in any open applications before continuing.");
	gtk_dialog_add_buttons(GTK_DIALOG(dialog), "Cancel", GTK_RESPONSE_CANCEL,
		"Restart", POWER_RESTART, "Shut Down", POWER_OFF, NULL);
	gtk_dialog_set_default_response(GTK_DIALOG(dialog), GTK_RESPONSE_CANCEL);
	g_object_set_data(G_OBJECT(button), "power-dialog", dialog);
	g_signal_connect_object(dialog, "destroy", G_CALLBACK(clear_power_dialog), button, 0);
	g_signal_connect(dialog, "response", G_CALLBACK(power_response), NULL);
	gtk_widget_show(dialog);
}

GtkWidget *tau_power_button(GtkApplication *app) {
	GtkWidget *button = gtk_button_new_with_label("Power");
	gtk_widget_set_sensitive(button, g_file_test(doas, G_FILE_TEST_IS_EXECUTABLE));
	gtk_widget_set_tooltip_text(button, "Shut down or restart");
	g_signal_connect(button, "clicked", G_CALLBACK(open_power), app);
	return button;
}
