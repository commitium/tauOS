/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef TAUSHELL_STYLE_H
#define TAUSHELL_STYLE_H

#include <gtk/gtk.h>

// The tauShell palette and stylesheet shared by the panel, launcher and dialogs.
char *tau_style_css(gboolean light);
// Reads the saved shell theme and returns TRUE for the light palette.
gboolean tau_style_saved_light(void);
// Loads the saved theme for a standalone tauShell program such as the launcher.
void tau_style_apply_saved(GdkScreen *screen);
// An icon button that falls back to its label when the icon theme lacks the icon.
GtkWidget *tau_icon_button(const char *icon, const char *label, const char *tooltip);
void tau_style_add_class(GtkWidget *widget, const char *name);

#endif
