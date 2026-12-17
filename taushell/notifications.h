/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef TAUSHELL_NOTIFICATIONS_H
#define TAUSHELL_NOTIFICATIONS_H

#include <gtk/gtk.h>

typedef void (*TauNotificationPresenter)(const char *app, const char *summary, const char *body,
	gpointer data);

GtkWidget *tau_notifications_button_new(GtkApplication *app);
// Shows each new notification as it arrives, unless the history window is open.
void tau_notifications_set_presenter(GtkWidget *button, TauNotificationPresenter present, gpointer data);
void tau_notifications_open(GtkWidget *button);

#endif
