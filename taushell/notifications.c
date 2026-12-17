/* SPDX-License-Identifier: GPL-3.0-only */
#include <gio/gio.h>
#include <string.h>

#include "notifications.h"
#include "style.h"
#include "tauos-version.h"

#define NOTIFICATIONS_NAME "org.freedesktop.Notifications"
#define NOTIFICATIONS_PATH "/org/freedesktop/Notifications"

enum { HISTORY_LIMIT = 100, DEFAULT_TIMEOUT_MS = 8000 };
enum close_reason { EXPIRED = 1, DISMISSED, CLOSED_BY_CALL, EVICTED };

struct notification_center {
	GtkApplication *app;
	GtkWidget *button, *badge, *window, *list;
	TauNotificationPresenter present;
	gpointer present_data;
	GDBusConnection *bus;
	GDBusNodeInfo *interface;
	guint owner_id, registration_id;
	guint32 last_id;
	GQueue history;
	gboolean available;
};

struct notification {
	struct notification_center *center;
	char *sender, *app, *summary, *body;
	GDateTime *time;
	guint32 id;
	guint expiry;
	gboolean active, unread, transient;
};

static void refresh_history(struct notification_center *center);

static const char notifications_xml[] =
	"<node><interface name='" NOTIFICATIONS_NAME "'>"
	"<method name='GetCapabilities'><arg type='as' direction='out'/></method>"
	"<method name='Notify'>"
	"<arg type='s' direction='in'/><arg type='u' direction='in'/>"
	"<arg type='s' direction='in'/><arg type='s' direction='in'/>"
	"<arg type='s' direction='in'/><arg type='as' direction='in'/>"
	"<arg type='a{sv}' direction='in'/><arg type='i' direction='in'/>"
	"<arg type='u' direction='out'/></method>"
	"<method name='CloseNotification'><arg type='u' direction='in'/></method>"
	"<method name='GetServerInformation'>"
	"<arg type='s' direction='out'/><arg type='s' direction='out'/>"
	"<arg type='s' direction='out'/><arg type='s' direction='out'/></method>"
	"<signal name='NotificationClosed'><arg type='u'/><arg type='u'/></signal>"
	"</interface></node>";

static void notification_free(struct notification *item) {
	if (item->expiry != 0) {
		g_source_remove(item->expiry);
	}
	g_free(item->sender);
	g_free(item->app);
	g_free(item->summary);
	g_free(item->body);
	g_clear_pointer(&item->time, g_date_time_unref);
	g_free(item);
}

static struct notification *find_active(struct notification_center *center,
		const char *sender, guint32 id) {
	if (id == 0) {
		return NULL;
	}
	for (GList *entry = center->history.head; entry != NULL; entry = entry->next) {
		struct notification *item = entry->data;
		if (item->active && item->id == id && g_strcmp0(item->sender, sender) == 0) {
			return item;
		}
	}
	return NULL;
}

static void close_notification(struct notification *item, enum close_reason reason) {
	struct notification_center *center = item->center;
	if (item->active && center->bus != NULL) {
		g_dbus_connection_emit_signal(center->bus, item->sender, NOTIFICATIONS_PATH,
			NOTIFICATIONS_NAME, "NotificationClosed", g_variant_new("(uu)", item->id, reason), NULL);
	}
	item->active = FALSE;
	if (item->expiry != 0) {
		g_source_remove(item->expiry);
		item->expiry = 0;
	}
	if (reason != EXPIRED || item->transient) {
		g_queue_remove(&center->history, item);
		notification_free(item);
	}
}

static gboolean expire_notification(gpointer data) {
	struct notification *item = data;
	struct notification_center *center = item->center;
	item->expiry = 0;
	close_notification(item, EXPIRED);
	refresh_history(center);
	return G_SOURCE_REMOVE;
}

static char *copy_text(const char *input, gsize limit) {
	if (strlen(input) <= limit) {
		return g_strdup(input);
	}
	const char *end = g_utf8_find_prev_char(input, input + limit + 1);
	return g_strndup(input, end - input);
}

static void handle_notify(struct notification_center *center, const char *sender,
		GVariant *parameters, GDBusMethodInvocation *invocation) {
	const char *app, *summary, *body;
	guint32 replaces;
	gint timeout;
	g_autoptr(GVariant) hints = NULL;
	g_variant_get(parameters, "(&su&s&s&s@as@a{sv}i)",
		&app, &replaces, NULL, &summary, &body, NULL, &hints, &timeout);

	struct notification *item = find_active(center, sender, replaces);
	if (item == NULL) {
		item = g_new0(struct notification, 1);
		item->center = center;
		item->sender = g_strdup(sender);
		if (++center->last_id == 0) {
			center->last_id++;
		}
		item->id = center->last_id;
		item->active = TRUE;
	} else {
		if (item->expiry != 0) {
			g_source_remove(item->expiry);
			item->expiry = 0;
		}
		g_free(item->app);
		g_free(item->summary);
		g_free(item->body);
		g_date_time_unref(item->time);
		g_queue_remove(&center->history, item);
	}

	item->app = copy_text(app, 160);
	item->summary = copy_text(summary, 512);
	item->body = copy_text(body, 4096);
	item->time = g_date_time_new_now_local();
	item->unread = center->window == NULL;
	item->transient = FALSE;
	g_variant_lookup(hints, "transient", "b", &item->transient);
	g_queue_push_head(&center->history, item);
	if (timeout != 0) {
		item->expiry = g_timeout_add(timeout > 0 ? (guint)timeout : DEFAULT_TIMEOUT_MS,
			expire_notification, item);
	}
	if (center->history.length > HISTORY_LIMIT) {
		close_notification(g_queue_peek_tail(&center->history), EVICTED);
	}
	g_dbus_method_invocation_return_value(invocation, g_variant_new("(u)", item->id));
	refresh_history(center);
	if (center->present != NULL && center->window == NULL) {
		center->present(item->app, item->summary, item->body, center->present_data);
	}
}

static void handle_method(GDBusConnection *bus, const char *sender, const char *path,
		const char *interface, const char *method, GVariant *parameters,
		GDBusMethodInvocation *invocation, gpointer data) {
	(void)bus;
	(void)path;
	(void)interface;
	struct notification_center *center = data;
	if (strcmp(method, "GetCapabilities") == 0) {
		const char *capabilities[] = { "body", NULL };
		g_dbus_method_invocation_return_value(invocation, g_variant_new("(^as)", capabilities));
	} else if (strcmp(method, "GetServerInformation") == 0) {
		g_dbus_method_invocation_return_value(invocation,
			g_variant_new("(ssss)", "tauShell", "tauOS", TAUOS_VERSION, "1.3"));
	} else if (strcmp(method, "Notify") == 0) {
		handle_notify(center, sender, parameters, invocation);
	} else if (strcmp(method, "CloseNotification") == 0) {
		guint32 id;
		g_variant_get(parameters, "(u)", &id);
		struct notification *item = find_active(center, sender, id);
		if (item == NULL) {
			g_dbus_method_invocation_return_error_literal(invocation, G_DBUS_ERROR,
				G_DBUS_ERROR_FAILED, "Notification unavailable");
			return;
		}
		close_notification(item, CLOSED_BY_CALL);
		refresh_history(center);
		g_dbus_method_invocation_return_value(invocation, NULL);
	}
}

static void register_service(GDBusConnection *bus, const char *name, gpointer data) {
	(void)name;
	struct notification_center *center = data;
	static const GDBusInterfaceVTable methods = { .method_call = handle_method };
	g_autoptr(GError) error = NULL;
	center->bus = g_object_ref(bus);
	center->registration_id = g_dbus_connection_register_object(bus, NOTIFICATIONS_PATH,
		center->interface->interfaces[0], &methods, center, NULL, &error);
	if (error != NULL) {
		g_warning("tauShell notifications: %s", error->message);
	}
}

static void acquire_service(GDBusConnection *bus, const char *name, gpointer data) {
	(void)bus;
	(void)name;
	struct notification_center *center = data;
	center->available = center->registration_id != 0;
	refresh_history(center);
}

static void lose_service(GDBusConnection *bus, const char *name, gpointer data) {
	(void)bus;
	(void)name;
	struct notification_center *center = data;
	center->available = FALSE;
	refresh_history(center);
}

static void dismiss_notification(GtkButton *button, gpointer data) {
	(void)button;
	struct notification *item = data;
	struct notification_center *center = item->center;
	close_notification(item, DISMISSED);
	refresh_history(center);
}

static void clear_history(GtkButton *button, gpointer data) {
	(void)button;
	struct notification_center *center = data;
	while (center->history.head != NULL) {
		close_notification(center->history.head->data, DISMISSED);
	}
	refresh_history(center);
}

static GtkWidget *text_label(const char *text) {
	GtkWidget *widget = gtk_label_new(text);
	gtk_label_set_xalign(GTK_LABEL(widget), 0);
	gtk_label_set_line_wrap(GTK_LABEL(widget), TRUE);
	gtk_label_set_line_wrap_mode(GTK_LABEL(widget), PANGO_WRAP_WORD_CHAR);
	gtk_label_set_max_width_chars(GTK_LABEL(widget), 40);
	return widget;
}

static GtkWidget *history_row(struct notification *item) {
	GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
	tau_style_add_class(row, "card");
	gtk_widget_set_margin_bottom(row, 8);
	gtk_container_set_border_width(GTK_CONTAINER(row), 12);
	GtkWidget *text = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
	gtk_box_pack_start(GTK_BOX(row), text, TRUE, TRUE, 0);
	g_autofree char *time = g_date_time_format(item->time, "%H:%M");
	g_autofree char *byline = item->app[0] != '\0'
		? g_strdup_printf("%s  ·  %s", item->app, time) : g_strdup(time);
	GtkWidget *meta = text_label(byline);
	gtk_style_context_add_class(gtk_widget_get_style_context(meta), GTK_STYLE_CLASS_DIM_LABEL);
	tau_style_add_class(meta, "tau-dim");
	gtk_box_pack_start(GTK_BOX(text), meta, FALSE, FALSE, 0);
	GtkWidget *summary = text_label(item->summary);
	PangoAttrList *attributes = pango_attr_list_new();
	pango_attr_list_insert(attributes, pango_attr_weight_new(PANGO_WEIGHT_BOLD));
	gtk_label_set_attributes(GTK_LABEL(summary), attributes);
	pango_attr_list_unref(attributes);
	gtk_box_pack_start(GTK_BOX(text), summary, FALSE, FALSE, 0);
	if (item->body[0] != '\0') {
		GtkWidget *body = text_label(item->body);
		gtk_label_set_selectable(GTK_LABEL(body), TRUE);
		gtk_box_pack_start(GTK_BOX(text), body, FALSE, FALSE, 0);
	}
	GtkWidget *dismiss = gtk_button_new_with_label("Dismiss");
	tau_style_add_class(dismiss, "flat");
	gtk_widget_set_valign(dismiss, GTK_ALIGN_START);
	g_signal_connect(dismiss, "clicked", G_CALLBACK(dismiss_notification), item);
	gtk_box_pack_end(GTK_BOX(row), dismiss, FALSE, FALSE, 0);
	return row;
}

static void refresh_history(struct notification_center *center) {
	unsigned unread = 0;
	for (GList *entry = center->history.head; entry != NULL; entry = entry->next) {
		struct notification *item = entry->data;
		unread += item->unread;
	}
	g_autofree char *label = unread == 0 ? g_strdup("Notifications") :
		g_strdup_printf("Notifications (%u)", unread);
	g_autofree char *count = g_strdup_printf("%u", unread);
	gtk_label_set_text(GTK_LABEL(center->badge), unread > 99 ? "99+" : count);
	gtk_widget_set_visible(center->badge, unread > 0);
	gtk_widget_set_tooltip_text(center->button, label);
	AtkObject *accessible = gtk_widget_get_accessible(center->button);
	if (accessible != NULL) {
		atk_object_set_name(accessible, label);
	}
	if (center->list == NULL) {
		return;
	}
	GList *children = gtk_container_get_children(GTK_CONTAINER(center->list));
	for (GList *entry = children; entry != NULL; entry = entry->next) {
		gtk_widget_destroy(entry->data);
	}
	g_list_free(children);
	for (GList *entry = center->history.head; entry != NULL; entry = entry->next) {
		gtk_list_box_insert(GTK_LIST_BOX(center->list), history_row(entry->data), -1);
	}
	if (g_queue_is_empty(&center->history)) {
		GtkWidget *empty = text_label(center->available ? "No notifications" :
			"Notification service unavailable in this session");
		gtk_label_set_xalign(GTK_LABEL(empty), 0.5);
		gtk_label_set_justify(GTK_LABEL(empty), GTK_JUSTIFY_CENTER);
		tau_style_add_class(empty, "tau-dim");
		gtk_widget_set_margin_top(empty, 48);
		gtk_list_box_insert(GTK_LIST_BOX(center->list), empty, -1);
	}
	gtk_widget_show_all(center->list);
}

static void close_history(GtkWidget *widget, gpointer data) {
	(void)widget;
	struct notification_center *center = data;
	center->window = NULL;
	center->list = NULL;
}

static void open_history(GtkButton *button, gpointer data) {
	(void)button;
	struct notification_center *center = data;
	if (center->window != NULL) {
		gtk_window_present(GTK_WINDOW(center->window));
		return;
	}
	for (GList *entry = center->history.head; entry != NULL; entry = entry->next) {
		struct notification *item = entry->data;
		item->unread = FALSE;
	}
	center->window = gtk_application_window_new(center->app);
	tau_style_add_class(center->window, "tau-window");
	gtk_window_set_title(GTK_WINDOW(center->window), "Notifications");
	gtk_window_set_default_size(GTK_WINDOW(center->window), 420, 480);
	g_signal_connect(center->window, "destroy", G_CALLBACK(close_history), center);
	GtkWidget *header = gtk_header_bar_new();
	gtk_header_bar_set_title(GTK_HEADER_BAR(header), "Notifications");
	gtk_header_bar_set_show_close_button(GTK_HEADER_BAR(header), TRUE);
	gtk_window_set_titlebar(GTK_WINDOW(center->window), header);
	GtkWidget *clear = gtk_button_new_with_label("Clear All");
	g_signal_connect(clear, "clicked", G_CALLBACK(clear_history), center);
	gtk_header_bar_pack_start(GTK_HEADER_BAR(header), clear);
	GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
	gtk_container_set_border_width(GTK_CONTAINER(box), 12);
	gtk_container_add(GTK_CONTAINER(center->window), box);
	GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
	gtk_box_pack_start(GTK_BOX(box), scroll, TRUE, TRUE, 0);
	center->list = gtk_list_box_new();
	gtk_list_box_set_selection_mode(GTK_LIST_BOX(center->list), GTK_SELECTION_NONE);
	gtk_container_add(GTK_CONTAINER(scroll), center->list);
	refresh_history(center);
	gtk_widget_show_all(center->window);
}

static void stop_notifications(GtkWidget *widget, gpointer data) {
	(void)widget;
	struct notification_center *center = data;
	if (center->window != NULL) {
		gtk_widget_destroy(center->window);
	}
	g_bus_unown_name(center->owner_id);
	if (center->registration_id != 0) {
		g_dbus_connection_unregister_object(center->bus, center->registration_id);
	}
	g_clear_object(&center->bus);
	g_clear_pointer(&center->interface, g_dbus_node_info_unref);
	while (center->history.head != NULL) {
		notification_free(g_queue_pop_head(&center->history));
	}
	g_free(center);
}

GtkWidget *tau_notifications_button_new(GtkApplication *app) {
	struct notification_center *center = g_new0(struct notification_center, 1);
	center->app = app;
	center->button = gtk_button_new();
	GtkWidget *content = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
	const char *bell = "preferences-system-notifications-symbolic";
	GtkWidget *icon = gtk_icon_theme_has_icon(gtk_icon_theme_get_default(), bell) ?
		gtk_image_new_from_icon_name(bell, GTK_ICON_SIZE_BUTTON) : gtk_label_new("Notifications");
	center->badge = gtk_label_new(NULL);
	tau_style_add_class(center->badge, "tau-badge");
	gtk_widget_set_valign(center->badge, GTK_ALIGN_CENTER);
	gtk_widget_set_no_show_all(center->badge, TRUE);
	gtk_box_pack_start(GTK_BOX(content), icon, FALSE, FALSE, 0);
	gtk_box_pack_start(GTK_BOX(content), center->badge, FALSE, FALSE, 0);
	gtk_container_add(GTK_CONTAINER(center->button), content);
	g_object_set_data(G_OBJECT(center->button), "tau-notifications", center);
	center->interface = g_dbus_node_info_new_for_xml(notifications_xml, NULL);
	g_assert(center->interface != NULL);
	center->owner_id = g_bus_own_name(G_BUS_TYPE_SESSION, NOTIFICATIONS_NAME,
		G_BUS_NAME_OWNER_FLAGS_DO_NOT_QUEUE, register_service, acquire_service, lose_service, center, NULL);
	g_signal_connect(center->button, "clicked", G_CALLBACK(open_history), center);
	g_signal_connect(center->button, "destroy", G_CALLBACK(stop_notifications), center);
	refresh_history(center);
	return center->button;
}

void tau_notifications_set_presenter(GtkWidget *button, TauNotificationPresenter present, gpointer data) {
	struct notification_center *center = g_object_get_data(G_OBJECT(button), "tau-notifications");
	g_return_if_fail(center != NULL);
	center->present = present;
	center->present_data = data;
}

void tau_notifications_open(GtkWidget *button) {
	gtk_button_clicked(GTK_BUTTON(button));
}
