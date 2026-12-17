/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef TAUSHELL_SETTINGS_H
#define TAUSHELL_SETTINGS_H

#include <gtk/gtk.h>

GtkWidget *tau_settings_button(GtkApplication *app);

// Building blocks shared by the Settings pages.
GtkWidget *tau_settings_page(const char *title, const char *subtitle, GtkWidget *content);
GtkWidget *tau_settings_card(void);
void tau_settings_row(GtkGrid *grid, int row, const char *label, const char *detail, GtkWidget *control);
GtkWidget *tau_settings_footer(GtkWidget *status, GtkWidget *button);

#endif
