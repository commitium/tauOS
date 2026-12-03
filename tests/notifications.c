/* SPDX-License-Identifier: GPL-3.0-only */
#include <gio/gio.h>
#include <gtk/gtk.h>
#include <string.h>

#include "notifications.h"

#define NAME "org.freedesktop.Notifications"
#define PATH "/org/freedesktop/Notifications"

struct call_result {
	GMainLoop *loop;
	GVariant *reply;
	GError *error;
};

struct close_signal {
	guint32 id, reason;
};

static void call_done(GObject *object, GAsyncResult *result, gpointer data) {
	struct call_result *call = data;
	call->reply = g_dbus_connection_call_finish(G_DBUS_CONNECTION(object), result, &call->error);
	g_main_loop_quit(call->loop);
}

static GVariant *call_method(GDBusConnection *bus, const char *method,
		GVariant *arguments, GError **error) {
	struct call_result call = { .loop = g_main_loop_new(NULL, FALSE) };
	g_dbus_connection_call(bus, NAME, PATH, NAME, method, arguments, NULL,
		G_DBUS_CALL_FLAGS_NO_AUTO_START, 2000, NULL, call_done, &call);
	g_main_loop_run(call.loop);
	g_main_loop_unref(call.loop);
	if (call.error != NULL) {
		g_propagate_error(error, call.error);
	}
	return call.reply;
}

static guint32 notify(GDBusConnection *bus, guint32 replaced, const char *summary, gint timeout) {
	g_autoptr(GVariant) reply = call_method(bus, "Notify",
		g_variant_new("(susss@as@a{sv}i)", "tauShell test", replaced, "", summary,
			"A <b>plain</b> message", g_variant_new_strv(NULL, 0),
			g_variant_new_array(G_VARIANT_TYPE("{sv}"), NULL, 0), timeout), NULL);
	g_assert_nonnull(reply);
	guint32 id;
	g_variant_get(reply, "(u)", &id);
	g_assert_cmpuint(id, >, 0);
	return id;
}

static gboolean has_label(GtkWidget *widget, const char *expected) {
	if (GTK_IS_LABEL(widget) && strcmp(gtk_label_get_text(GTK_LABEL(widget)), expected) == 0) {
		return TRUE;
	}
	if (!GTK_IS_CONTAINER(widget)) {
		return FALSE;
	}
	gboolean found = FALSE;
	GList *children = gtk_container_get_children(GTK_CONTAINER(widget));
	for (GList *entry = children; entry != NULL && !found; entry = entry->next) {
		found = has_label(entry->data, expected);
	}
	g_list_free(children);
	return found;
}

static void notification_closed(GDBusConnection *bus, const char *sender, const char *path,
		const char *interface, const char *signal, GVariant *parameters, gpointer data) {
	(void)bus;
	(void)sender;
	(void)path;
	(void)interface;
	(void)signal;
	struct close_signal *received = data;
	g_variant_get(parameters, "(uu)", &received->id, &received->reason);
}

static void await_close(struct close_signal *received, guint32 id, guint32 reason) {
	for (unsigned attempt = 0; attempt < 1000 && received->id != id; attempt++) {
		g_main_context_iteration(NULL, FALSE);
		g_usleep(1000);
	}
	g_assert_cmpuint(received->id, ==, id);
	g_assert_cmpuint(received->reason, ==, reason);
}

int main(void) {
	g_autoptr(GtkApplication) app = gtk_application_new("org.tauos.NotificationTest",
		G_APPLICATION_NON_UNIQUE);
	g_assert_true(g_application_register(G_APPLICATION(app), NULL, NULL));
	GtkWidget *button = g_object_ref_sink(tau_notifications_button_new(app));
	const char *address = g_getenv("DBUS_SESSION_BUS_ADDRESS");
	g_autoptr(GDBusConnection) bus = g_dbus_connection_new_for_address_sync(address,
		G_DBUS_CONNECTION_FLAGS_AUTHENTICATION_CLIENT | G_DBUS_CONNECTION_FLAGS_MESSAGE_BUS_CONNECTION,
		NULL, NULL, NULL);
	g_assert_nonnull(bus);

	g_autoptr(GVariant) server = NULL;
	for (unsigned attempt = 0; attempt < 20 && server == NULL; attempt++) {
		server = call_method(bus, "GetServerInformation", NULL, NULL);
	}
	g_assert_nonnull(server);
	const char *server_name;
	g_variant_get_child(server, 0, "&s", &server_name);
	g_assert_cmpstr(server_name, ==, "tauShell");

	struct close_signal received = {0};
	guint subscription = g_dbus_connection_signal_subscribe(bus, NAME, NAME, "NotificationClosed",
		PATH, NULL, G_DBUS_SIGNAL_FLAGS_NONE, notification_closed, &received, NULL);
	guint32 id = notify(bus, 0, "First summary", 0);
	g_assert_cmpuint(notify(bus, id, "Updated summary", 0), ==, id);
	g_assert_cmpstr(gtk_button_get_label(GTK_BUTTON(button)), ==, "Notifications (1)");
	gtk_button_clicked(GTK_BUTTON(button));
	GtkWidget *window = gtk_application_get_windows(app)->data;
	g_assert_true(has_label(window, "Updated summary"));
	g_assert_true(has_label(window, "A <b>plain</b> message"));
	g_assert_false(has_label(window, "First summary"));
	g_assert_cmpstr(gtk_button_get_label(GTK_BUTTON(button)), ==, "Notifications");

	g_autoptr(GVariant) closed = call_method(bus, "CloseNotification", g_variant_new("(u)", id), NULL);
	g_assert_nonnull(closed);
	await_close(&received, id, 3);
	g_assert_true(has_label(window, "No notifications"));
	g_assert_false(has_label(window, "Updated summary"));

	id = notify(bus, 0, "Timed summary", 60);
	await_close(&received, id, 1);
	g_assert_true(has_label(window, "Timed summary"));
	g_assert_null(call_method(bus, "CloseNotification", g_variant_new("(u)", id), NULL));

	g_dbus_connection_signal_unsubscribe(bus, subscription);
	gtk_widget_destroy(button);
	g_object_unref(button);
	return 0;
}
