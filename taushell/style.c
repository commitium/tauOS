/* SPDX-License-Identifier: GPL-3.0-only */
#include "style.h"

static const char dark_palette[] =
	"@define-color tau_bg #101e2c;"
	"@define-color tau_surface #162b3d;"
	"@define-color tau_raised #1f394e;"
	"@define-color tau_hover #2a4a62;"
	"@define-color tau_border #284659;"
	"@define-color tau_fg #eef5f8;"
	"@define-color tau_dim #93afbe;"
	"@define-color tau_accent #3aa89a;"
	"@define-color tau_accent_bg #1d6d6a;"
	"@define-color tau_accent_fg #f4fbfa;"
	"@define-color tau_panel #0c1824;"
	"@define-color tau_danger #c4524f;";

static const char light_palette[] =
	"@define-color tau_bg #f4f7f8;"
	"@define-color tau_surface #ffffff;"
	"@define-color tau_raised #e1ebf0;"
	"@define-color tau_hover #cfdfe7;"
	"@define-color tau_border #cfdce3;"
	"@define-color tau_fg #142630;"
	"@define-color tau_dim #4f6d7b;"
	"@define-color tau_accent #1d7c78;"
	"@define-color tau_accent_bg #1d6d6a;"
	"@define-color tau_accent_fg #f4fbfa;"
	"@define-color tau_panel #eef3f5;"
	"@define-color tau_danger #b23b38;";

static const char *const stylesheet[] = {
	/* Panel */
	"#tau-panel { background-color: @tau_panel; color: @tau_fg; border-top: 1px solid @tau_border; }",
	"#tau-panel label { color: @tau_fg; }",
	"#tau-panel button { background-image: none; background-color: transparent; color: @tau_fg;",
	" border: 0; border-radius: 8px; padding: 4px 9px; min-height: 28px; min-width: 20px;",
	" box-shadow: none; text-shadow: none; -gtk-icon-shadow: none;",
	" transition: background-color 120ms ease-out; }",
	"#tau-panel button:hover { background-color: @tau_hover; }",
	"#tau-panel button:active, #tau-panel button:checked { background-color: @tau_raised; }",
	"#tau-panel button.active { background-color: @tau_raised; box-shadow: inset 0 -2px @tau_accent; }",
	"#tau-panel button:disabled { opacity: 0.45; }",
	"#tau-panel #tau-start { background-color: @tau_accent_bg; color: @tau_accent_fg;",
	" font-weight: bold; padding: 4px 14px; }",
	"#tau-panel #tau-start label { color: @tau_accent_fg; }",
	"#tau-panel #tau-start:hover { background-color: @tau_accent; }",
	"#tau-panel button.workspace { min-width: 28px; padding: 4px 0; font-weight: bold; }",
	"#tau-panel button.workspace label { color: @tau_dim; }",
	"#tau-panel button.workspace.active { background-color: @tau_accent_bg; box-shadow: none; }",
	"#tau-panel button.workspace.active label { color: @tau_accent_fg; }",
	"#tau-panel button.task { padding: 4px 10px; }",
	"#tau-panel-gap { background-color: @tau_border; min-width: 1px; margin: 8px 4px; }",
	"#tau-clock { padding: 4px 10px; }",
	"#tau-clock label { font-weight: bold; }",
	"#tau-clock .tau-dim { color: @tau_dim; font-weight: normal; }",
	".tau-badge { background-color: @tau_accent; color: @tau_accent_fg; border-radius: 9px;",
	" min-width: 10px; padding: 0 5px; font-size: 0.8em; font-weight: bold; }",
	"#tau-panel .tau-badge { color: @tau_accent_fg; }",
	/* Shell windows: settings, launcher, notifications and session dialogs */
	".tau-window, .tau-window .background, .tau-window decoration { background-color: @tau_bg; color: @tau_fg; }",
	".tau-window decoration { border-radius: 10px 10px 0 0; box-shadow: 0 6px 24px rgba(0, 0, 0, 0.35),",
	" 0 0 0 1px @tau_border; }",
	".tau-window headerbar { background-image: none; background-color: @tau_bg; color: @tau_fg;",
	" border: 0; border-bottom: 1px solid @tau_border; box-shadow: none; min-height: 44px; padding: 0 8px; }",
	".tau-window headerbar .title { color: @tau_fg; font-weight: bold; }",
	".tau-window label { color: @tau_fg; }",
	".tau-window .dim-label, .tau-window .tau-dim, .tau-window label.dim-label { color: @tau_dim; }",
	".tau-window .tau-title { font-size: 1.35em; font-weight: bold; }",
	".tau-window .tau-heading { font-weight: bold; }",
	".tau-window .tau-section { color: @tau_dim; font-weight: bold; font-size: 0.85em; }",
	".tau-window .tau-error { color: @tau_danger; }",
	".tau-window button { background-image: none; background-color: @tau_raised; color: @tau_fg;",
	" border: 0; border-radius: 8px; padding: 6px 14px; box-shadow: none; text-shadow: none;",
	" -gtk-icon-shadow: none; transition: background-color 120ms ease-out; }",
	".tau-window button label { color: inherit; }",
	".tau-window button:hover { background-color: @tau_hover; }",
	".tau-window button:disabled { opacity: 0.5; }",
	".tau-window button.flat { background-color: transparent; }",
	".tau-window button.flat:hover { background-color: @tau_hover; }",
	".tau-window button.suggested-action, .tau-window button.scale.on {",
	" background-color: @tau_accent_bg; color: @tau_accent_fg; }",
	".tau-window button.suggested-action label, .tau-window button.scale.on label { color: @tau_accent_fg; }",
	".tau-window button.suggested-action:hover { background-color: @tau_accent; }",
	".tau-window button.destructive-action { background-color: @tau_danger; color: #ffffff; }",
	".tau-window button.destructive-action label { color: #ffffff; }",
	".tau-window headerbar button.titlebutton { background-color: transparent; padding: 4px;",
	" border-radius: 99px; min-width: 24px; min-height: 24px; }",
	".tau-window headerbar button.titlebutton:hover { background-color: @tau_hover; }",
	".tau-window entry, .tau-window spinbutton, .tau-window combobox button.combo {",
	" background-image: none; background-color: @tau_surface; color: @tau_fg;",
	" border: 1px solid @tau_border; border-radius: 8px; box-shadow: none; min-height: 32px; }",
	".tau-window combobox button.combo { padding: 4px 10px; }",
	".tau-window entry:focus, .tau-window spinbutton:focus { border-color: @tau_accent; }",
	".tau-window entry selection { background-color: @tau_accent_bg; color: @tau_accent_fg; }",
	".tau-window spinbutton entry { border: 0; background-color: transparent; min-height: 0; }",
	".tau-window spinbutton button { background-color: transparent; border-radius: 0; padding: 4px 8px; }",
	".tau-window spinbutton button:hover { background-color: @tau_hover; }",
	".tau-window .card, .tau-window #tau-output { background-color: @tau_surface;",
	" border: 1px solid @tau_border; border-radius: 12px; padding: 14px 16px; }",
	".tau-window *:focus { outline-color: alpha(@tau_accent, 0.7); }",
	".tau-window scrolledwindow, .tau-window viewport, .tau-window list, .tau-window stack {",
	" background-color: transparent; border: 0; }",
	".tau-window list row { background-color: transparent; border-radius: 8px; }",
	".tau-window list row:hover { background-color: @tau_raised; }",
	".tau-window list row:selected, .tau-window list row:selected:focus {",
	" background-color: @tau_accent_bg; color: @tau_accent_fg; }",
	".tau-window list row:selected label { color: @tau_accent_fg; }",
	".tau-window stacksidebar { background-color: @tau_surface; border-right: 1px solid @tau_border; }",
	".tau-window stacksidebar list { padding: 8px; }",
	".tau-window stacksidebar row { padding: 9px 14px; margin-bottom: 2px; border: 0; box-shadow: none; }",
	".tau-window stacksidebar separator { background-color: transparent; min-height: 0; margin: 0; }",
	".tau-window stacksidebar row label { color: @tau_fg; }",
	".tau-window stacksidebar row:selected label { color: @tau_accent_fg; }",
	".tau-window switch { background-image: none; background-color: @tau_raised; border: 0;",
	" border-radius: 99px; color: transparent; }",
	".tau-window switch:checked { background-color: @tau_accent_bg; }",
	".tau-window switch slider { background-image: none; background-color: #ffffff; border: 0;",
	" border-radius: 99px; box-shadow: 0 1px 2px rgba(0, 0, 0, 0.3); min-width: 20px; min-height: 20px; margin: 3px; }",
	".tau-window scale trough { background-image: none; background-color: @tau_raised; border: 0;",
	" border-radius: 99px; min-height: 6px; }",
	".tau-window scale highlight { background-image: none; background-color: @tau_accent;",
	" border: 0; border-radius: 99px; }",
	".tau-window scale slider { background-image: none; background-color: #ffffff;",
	" border: 2px solid @tau_accent; border-radius: 99px; min-width: 16px; min-height: 16px; box-shadow: none; }",
	".tau-window scale value { color: @tau_dim; }",
	".tau-window separator { background-color: @tau_border; }",
	".tau-window #tau-launcher-search { font-size: 1.1em; min-height: 40px; padding: 0 12px; }",
	".tau-window #tau-launcher-list row { padding: 6px 10px; }",
	/* Menus and pop-ups open outside the shell windows */
	"menu, .menu, window.popup { background-color: @tau_surface; color: @tau_fg; }",
	"menu, .menu { border: 1px solid @tau_border; padding: 4px; }",
	"menuitem { padding: 6px 12px; border-radius: 6px; }",
	"menuitem label { color: @tau_fg; }",
	"menuitem:hover { background-color: @tau_accent_bg; }",
	"menuitem:hover label { color: @tau_accent_fg; }",
	"tooltip, tooltip.background { background-color: @tau_surface; color: @tau_fg;",
	" border: 1px solid @tau_border; border-radius: 6px; }",
	"tooltip label { color: @tau_fg; }",
	/* Notification banners */
	"#tau-banner { background-color: transparent; }",
	"#tau-banner .tau-banner-card { background-color: @tau_surface; color: @tau_fg;",
	" border: 1px solid @tau_border; border-left: 4px solid @tau_accent; border-radius: 12px;"
	" padding: 12px 10px 12px 16px; }",
	"#tau-banner label { color: @tau_fg; }",
	"#tau-banner .tau-dim { color: @tau_dim; }",
	"#tau-banner button { background-image: none; background-color: transparent; color: @tau_dim;",
	" border: 0; border-radius: 99px; padding: 2px; box-shadow: none; }",
	"#tau-banner button:hover { background-color: @tau_hover; }",
	NULL,
};
char *tau_style_css(gboolean light) {
	g_autofree char *rules = g_strjoinv("", (char **)stylesheet);
	return g_strconcat(light ? light_palette : dark_palette, rules, NULL);
}

gboolean tau_style_saved_light(void) {
	g_autofree char *path = g_build_filename(g_get_user_config_dir(), "tauos", "appearance.ini", NULL);
	g_autoptr(GKeyFile) file = g_key_file_new();
	g_key_file_load_from_file(file, path, G_KEY_FILE_NONE, NULL);
	g_autofree char *theme = g_key_file_get_string(file, "Appearance", "theme", NULL);
	return g_strcmp0(theme, "light") == 0;
}

void tau_style_apply_saved(GdkScreen *screen) {
	gboolean light = tau_style_saved_light();
	g_autofree char *css = tau_style_css(light);
	g_autoptr(GtkCssProvider) provider = gtk_css_provider_new();
	gtk_css_provider_load_from_data(provider, css, -1, NULL);
	gtk_style_context_add_provider_for_screen(screen, GTK_STYLE_PROVIDER(provider),
		GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
	g_object_set(gtk_settings_get_for_screen(screen), "gtk-application-prefer-dark-theme", !light, NULL);
}

void tau_style_add_class(GtkWidget *widget, const char *name) {
	gtk_style_context_add_class(gtk_widget_get_style_context(widget), name);
}

GtkWidget *tau_icon_button(const char *icon, const char *label, const char *tooltip) {
	GtkWidget *button;
	if (icon != NULL && gtk_icon_theme_has_icon(gtk_icon_theme_get_default(), icon)) {
		button = gtk_button_new_from_icon_name(icon, GTK_ICON_SIZE_BUTTON);
	} else {
		button = gtk_button_new_with_label(label);
	}
	gtk_widget_set_tooltip_text(button, tooltip != NULL ? tooltip : label);
	// Keep an accessible name when the button shows only an icon.
	AtkObject *accessible = gtk_widget_get_accessible(button);
	if (accessible != NULL) {
		atk_object_set_name(accessible, label);
	}
	return button;
}
