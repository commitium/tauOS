/* SPDX-License-Identifier: GPL-3.0-only */
#include <gio/gdesktopappinfo.h>
#include <gtk/gtk.h>
#include <string.h>

#include "style.h"

struct launcher {
	GtkWidget *window, *search, *list, *empty;
};

static GAppInfo *row_app(GtkListBoxRow *row) {
	return g_object_get_data(G_OBJECT(row), "app");
}

static void launch(struct launcher *launcher, GtkListBoxRow *row) {
	if (row == NULL) {
		return;
	}
	GAppInfo *app = row_app(row);
	GdkAppLaunchContext *context = gdk_display_get_app_launch_context(
		gtk_widget_get_display(launcher->window));
	gdk_app_launch_context_set_timestamp(context, gtk_get_current_event_time());
	GError *error = NULL;
	if (g_app_info_launch(app, NULL, G_APP_LAUNCH_CONTEXT(context), &error)) {
		g_object_unref(context);
		gtk_widget_destroy(launcher->window);
		return;
	}
	GtkWidget *dialog = gtk_message_dialog_new(GTK_WINDOW(launcher->window), GTK_DIALOG_DESTROY_WITH_PARENT,
		GTK_MESSAGE_ERROR, GTK_BUTTONS_CLOSE, "Could not open %s", g_app_info_get_display_name(app));
	gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dialog), "%s", error->message);
	g_signal_connect_swapped(dialog, "response", G_CALLBACK(gtk_widget_destroy), dialog);
	gtk_widget_show(dialog);
	g_error_free(error);
	g_object_unref(context);
}

static void row_activated(GtkListBox *list, GtkListBoxRow *row, gpointer data) {
	(void)list;
	launch(data, row);
}

static gboolean contains(const char *text, const char *query) {
	if (text == NULL) {
		return FALSE;
	}
	g_autofree char *folded = g_utf8_casefold(text, -1);
	return strstr(folded, query) != NULL;
}

static gboolean matches(GtkListBoxRow *row, gpointer data) {
	struct launcher *launcher = data;
	const char *text = gtk_entry_get_text(GTK_ENTRY(launcher->search));
	if (*text == '\0') {
		return TRUE;
	}
	g_autofree char *query = g_utf8_casefold(text, -1);
	GAppInfo *app = row_app(row);
	if (contains(g_app_info_get_display_name(app), query) || contains(g_app_info_get_description(app), query) ||
			contains(g_app_info_get_executable(app), query)) {
		return TRUE;
	}
	const char *const *keywords = G_IS_DESKTOP_APP_INFO(app) ?
		g_desktop_app_info_get_keywords(G_DESKTOP_APP_INFO(app)) : NULL;
	for (; keywords != NULL && *keywords != NULL; keywords++) {
		if (contains(*keywords, query)) {
			return TRUE;
		}
	}
	return FALSE;
}

static GList *visible_rows(struct launcher *launcher) {
	GList *rows = gtk_container_get_children(GTK_CONTAINER(launcher->list));
	GList *visible = NULL;
	for (GList *entry = rows; entry != NULL; entry = entry->next) {
		if (gtk_widget_get_child_visible(entry->data) && matches(entry->data, launcher)) {
			visible = g_list_append(visible, entry->data);
		}
	}
	g_list_free(rows);
	return visible;
}

static void select_first(struct launcher *launcher) {
	GList *visible = visible_rows(launcher);
	gtk_list_box_select_row(GTK_LIST_BOX(launcher->list), visible != NULL ? visible->data : NULL);
	gtk_widget_set_visible(launcher->empty, visible == NULL);
	g_list_free(visible);
}

static void search_changed(GtkSearchEntry *entry, gpointer data) {
	(void)entry;
	struct launcher *launcher = data;
	gtk_list_box_invalidate_filter(GTK_LIST_BOX(launcher->list));
	select_first(launcher);
}

static void search_activated(GtkEntry *entry, gpointer data) {
	(void)entry;
	struct launcher *launcher = data;
	launch(launcher, gtk_list_box_get_selected_row(GTK_LIST_BOX(launcher->list)));
}

static void move_selection(struct launcher *launcher, int step) {
	GList *visible = visible_rows(launcher);
	GtkListBoxRow *selected = gtk_list_box_get_selected_row(GTK_LIST_BOX(launcher->list));
	int index = g_list_index(visible, selected) + step;
	int count = (int)g_list_length(visible);
	if (count > 0) {
		index = CLAMP(index, 0, count - 1);
		GtkListBoxRow *row = g_list_nth_data(visible, index);
		gtk_list_box_select_row(GTK_LIST_BOX(launcher->list), row);
		GtkAdjustment *adjustment = gtk_list_box_get_adjustment(GTK_LIST_BOX(launcher->list));
		GtkAllocation area;
		gtk_widget_get_allocation(GTK_WIDGET(row), &area);
		if (adjustment != NULL) {
			gtk_adjustment_clamp_page(adjustment, area.y, area.y + area.height);
		}
	}
	g_list_free(visible);
}

static gboolean key_pressed(GtkWidget *widget, GdkEventKey *event, gpointer data) {
	(void)widget;
	struct launcher *launcher = data;
	switch (event->keyval) {
	case GDK_KEY_Escape:
		gtk_widget_destroy(launcher->window);
		return TRUE;
	case GDK_KEY_Down:
		move_selection(launcher, 1);
		return TRUE;
	case GDK_KEY_Up:
		move_selection(launcher, -1);
		return TRUE;
	case GDK_KEY_Page_Down:
		move_selection(launcher, 8);
		return TRUE;
	case GDK_KEY_Page_Up:
		move_selection(launcher, -8);
		return TRUE;
	case GDK_KEY_Return:
	case GDK_KEY_KP_Enter:
		launch(launcher, gtk_list_box_get_selected_row(GTK_LIST_BOX(launcher->list)));
		return TRUE;
	}
	if (!gtk_widget_has_focus(launcher->search)) {
		// Typing anywhere in the window goes to the search field.
		return gtk_search_entry_handle_event(GTK_SEARCH_ENTRY(launcher->search), (GdkEvent *)event);
	}
	return FALSE;
}

static GtkWidget *application_row(GAppInfo *app) {
	GtkWidget *row = gtk_list_box_row_new();
	g_object_set_data_full(G_OBJECT(row), "app", g_object_ref(app), g_object_unref);
	GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
	GIcon *gicon = g_app_info_get_icon(app);
	GtkWidget *icon = gicon != NULL ? gtk_image_new_from_gicon(gicon, GTK_ICON_SIZE_DND) :
		gtk_image_new_from_icon_name("application-x-executable", GTK_ICON_SIZE_DND);
	gtk_image_set_pixel_size(GTK_IMAGE(icon), 32);
	gtk_box_pack_start(GTK_BOX(box), icon, FALSE, FALSE, 0);
	GtkWidget *text = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
	gtk_widget_set_valign(text, GTK_ALIGN_CENTER);
	GtkWidget *name = gtk_label_new(g_app_info_get_display_name(app));
	gtk_label_set_xalign(GTK_LABEL(name), 0);
	gtk_label_set_ellipsize(GTK_LABEL(name), PANGO_ELLIPSIZE_END);
	tau_style_add_class(name, "tau-heading");
	gtk_box_pack_start(GTK_BOX(text), name, FALSE, FALSE, 0);
	const char *description = g_app_info_get_description(app);
	if (description != NULL && *description != '\0') {
		GtkWidget *detail = gtk_label_new(description);
		gtk_label_set_xalign(GTK_LABEL(detail), 0);
		gtk_label_set_ellipsize(GTK_LABEL(detail), PANGO_ELLIPSIZE_END);
		tau_style_add_class(detail, "tau-dim");
		gtk_box_pack_start(GTK_BOX(text), detail, FALSE, FALSE, 0);
	}
	gtk_box_pack_start(GTK_BOX(box), text, TRUE, TRUE, 0);
	gtk_container_add(GTK_CONTAINER(row), box);
	return row;
}

static gint compare_names(gconstpointer a, gconstpointer b) {
	g_autofree char *left = g_utf8_collate_key(g_app_info_get_display_name((GAppInfo *)a), -1);
	g_autofree char *right = g_utf8_collate_key(g_app_info_get_display_name((GAppInfo *)b), -1);
	return g_strcmp0(left, right);
}

static void fill_list(struct launcher *launcher) {
	GList *apps = g_list_sort(g_app_info_get_all(), compare_names);
	for (GList *entry = apps; entry != NULL; entry = entry->next) {
		GAppInfo *app = entry->data;
		if (G_IS_DESKTOP_APP_INFO(app) && g_app_info_should_show(app)) {
			gtk_container_add(GTK_CONTAINER(launcher->list), application_row(app));
		}
	}
	g_list_free_full(apps, g_object_unref);
}

static void open_launcher(GtkApplication *app, gpointer data) {
	(void)data;
	GtkWindow *existing = gtk_application_get_active_window(app);
	if (existing != NULL) {
		gtk_window_present(existing);
		return;
	}
	tau_style_apply_saved(gdk_screen_get_default());

	struct launcher *launcher = g_new0(struct launcher, 1);
	launcher->window = gtk_application_window_new(app);
	g_object_set_data_full(G_OBJECT(launcher->window), "tau-launcher", launcher, g_free);
	tau_style_add_class(launcher->window, "tau-window");
	gtk_window_set_title(GTK_WINDOW(launcher->window), "Applications");
	gtk_window_set_default_size(GTK_WINDOW(launcher->window), 480, 560);
	GtkWidget *header = gtk_header_bar_new();
	gtk_header_bar_set_title(GTK_HEADER_BAR(header), "Applications");
	gtk_header_bar_set_show_close_button(GTK_HEADER_BAR(header), TRUE);
	gtk_window_set_titlebar(GTK_WINDOW(launcher->window), header);

	GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
	gtk_container_set_border_width(GTK_CONTAINER(box), 14);
	gtk_container_add(GTK_CONTAINER(launcher->window), box);
	launcher->search = gtk_search_entry_new();
	gtk_widget_set_name(launcher->search, "tau-launcher-search");
	gtk_entry_set_placeholder_text(GTK_ENTRY(launcher->search), "Search applications");
	gtk_box_pack_start(GTK_BOX(box), launcher->search, FALSE, FALSE, 0);

	GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
	gtk_box_pack_start(GTK_BOX(box), scroll, TRUE, TRUE, 0);
	GtkWidget *stack = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_container_add(GTK_CONTAINER(scroll), stack);
	launcher->list = gtk_list_box_new();
	gtk_widget_set_name(launcher->list, "tau-launcher-list");
	gtk_list_box_set_activate_on_single_click(GTK_LIST_BOX(launcher->list), TRUE);
	gtk_list_box_set_filter_func(GTK_LIST_BOX(launcher->list), matches, launcher, NULL);
	gtk_box_pack_start(GTK_BOX(stack), launcher->list, FALSE, FALSE, 0);
	launcher->empty = gtk_label_new("No matching applications");
	tau_style_add_class(launcher->empty, "tau-dim");
	gtk_widget_set_margin_top(launcher->empty, 48);
	gtk_widget_set_no_show_all(launcher->empty, TRUE);
	gtk_box_pack_start(GTK_BOX(stack), launcher->empty, FALSE, FALSE, 0);
	fill_list(launcher);

	g_signal_connect(launcher->list, "row-activated", G_CALLBACK(row_activated), launcher);
	g_signal_connect(launcher->search, "search-changed", G_CALLBACK(search_changed), launcher);
	g_signal_connect(launcher->search, "activate", G_CALLBACK(search_activated), launcher);
	g_signal_connect(launcher->window, "key-press-event", G_CALLBACK(key_pressed), launcher);
	gtk_widget_show_all(launcher->window);
	select_first(launcher);
	gtk_widget_grab_focus(launcher->search);
}

int main(int argc, char **argv) {
	gdk_set_allowed_backends("wayland");
	GtkApplication *app = gtk_application_new("org.tauos.Shell", G_APPLICATION_DEFAULT_FLAGS);
	g_signal_connect(app, "activate", G_CALLBACK(open_launcher), NULL);
	int status = g_application_run(G_APPLICATION(app), argc, argv);
	g_object_unref(app);
	return status;
}
