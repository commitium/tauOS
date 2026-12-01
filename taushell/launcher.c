/* SPDX-License-Identifier: GPL-3.0-only */
#include <gio/gdesktopappinfo.h>
#include <gtk/gtk.h>

enum { APP_NAME, APP_INFO, COLUMN_COUNT };

static void launch(GtkTreeView *view, GtkTreePath *path, GtkTreeViewColumn *column,
		gpointer data) {
	(void)column;
	GtkWindow *window = GTK_WINDOW(data);
	GtkTreeModel *model = gtk_tree_view_get_model(view);
	GtkTreeIter item;
	if (!gtk_tree_model_get_iter(model, &item, path)) {
		return;
	}

	GAppInfo *app;
	gtk_tree_model_get(model, &item, APP_INFO, &app, -1);
	GdkAppLaunchContext *context = gdk_display_get_app_launch_context(
		gtk_widget_get_display(GTK_WIDGET(window)));
	gdk_app_launch_context_set_timestamp(context, gtk_get_current_event_time());
	GError *error = NULL;
	if (!g_app_info_launch(app, NULL, G_APP_LAUNCH_CONTEXT(context), &error)) {
		GtkWidget *dialog = gtk_message_dialog_new(window, GTK_DIALOG_DESTROY_WITH_PARENT,
			GTK_MESSAGE_ERROR, GTK_BUTTONS_CLOSE, "Could not open %s",
			g_app_info_get_display_name(app));
		gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dialog), "%s", error->message);
		g_signal_connect_swapped(dialog, "response", G_CALLBACK(gtk_widget_destroy), dialog);
		gtk_widget_show(dialog);
		g_error_free(error);
	}
	g_object_unref(context);
	g_object_unref(app);
}

static GtkListStore *application_list(void) {
	GtkListStore *list = gtk_list_store_new(COLUMN_COUNT, G_TYPE_STRING, G_TYPE_OBJECT);
	GList *apps = g_app_info_get_all();
	for (GList *entry = apps; entry != NULL; entry = entry->next) {
		GAppInfo *app = entry->data;
		if (!G_IS_DESKTOP_APP_INFO(app) || !g_app_info_should_show(app)) {
			continue;
		}
		GtkTreeIter item;
		gtk_list_store_insert_with_values(list, &item, -1,
			APP_NAME, g_app_info_get_display_name(app), APP_INFO, app, -1);
	}
	g_list_free_full(apps, g_object_unref);
	gtk_tree_sortable_set_sort_column_id(GTK_TREE_SORTABLE(list), APP_NAME, GTK_SORT_ASCENDING);
	return list;
}

static void open_launcher(GtkApplication *app, gpointer data) {
	(void)data;
	GtkWindow *existing = gtk_application_get_active_window(app);
	if (existing != NULL) {
		gtk_window_present(existing);
		return;
	}

	GtkWidget *window = gtk_application_window_new(app);
	gtk_window_set_title(GTK_WINDOW(window), "tauShell Applications");
	gtk_window_set_default_size(GTK_WINDOW(window), 380, 460);
	GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
	gtk_container_set_border_width(GTK_CONTAINER(box), 12);
	gtk_container_add(GTK_CONTAINER(window), box);

	GtkWidget *search = gtk_search_entry_new();
	gtk_entry_set_placeholder_text(GTK_ENTRY(search), "Find an application");
	gtk_box_pack_start(GTK_BOX(box), search, FALSE, FALSE, 0);
	GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
	gtk_box_pack_start(GTK_BOX(box), scroll, TRUE, TRUE, 0);

	GtkListStore *list = application_list();
	GtkWidget *view = gtk_tree_view_new_with_model(GTK_TREE_MODEL(list));
	g_object_unref(list);
	gtk_tree_view_set_headers_visible(GTK_TREE_VIEW(view), FALSE);
	gtk_tree_view_set_search_column(GTK_TREE_VIEW(view), APP_NAME);
	gtk_tree_view_set_search_entry(GTK_TREE_VIEW(view), GTK_ENTRY(search));
	gtk_tree_view_insert_column_with_attributes(GTK_TREE_VIEW(view), -1, "Application",
		gtk_cell_renderer_text_new(), "text", APP_NAME, NULL);
	gtk_container_add(GTK_CONTAINER(scroll), view);
	g_signal_connect(view, "row-activated", G_CALLBACK(launch), window);
	gtk_widget_show_all(window);
	GtkTreeIter first;
	GtkTreeModel *model = gtk_tree_view_get_model(GTK_TREE_VIEW(view));
	if (gtk_tree_model_get_iter_first(model, &first)) {
		GtkTreePath *path = gtk_tree_model_get_path(model, &first);
		gtk_tree_view_set_cursor(GTK_TREE_VIEW(view), path, NULL, FALSE);
		gtk_tree_path_free(path);
		gtk_widget_grab_focus(view);
	} else {
		gtk_widget_grab_focus(search);
	}
}

int main(int argc, char **argv) {
	gdk_set_allowed_backends("wayland");
	GtkApplication *app = gtk_application_new("org.tauos.Shell", G_APPLICATION_DEFAULT_FLAGS);
	g_signal_connect(app, "activate", G_CALLBACK(open_launcher), NULL);
	int status = g_application_run(G_APPLICATION(app), argc, argv);
	g_object_unref(app);
	return status;
}
