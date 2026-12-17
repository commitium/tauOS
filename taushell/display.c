/* SPDX-License-Identifier: GPL-3.0-only */
#include <gdk/gdkwayland.h>
#include <stdbool.h>
#include <stdlib.h>

#include "display.h"
#include "wlr-output-management-unstable-v1-client-protocol.h"

struct tau_mode {
	struct zwlr_output_mode_v1 *mode;
	int32_t width, height, refresh;
};

struct tau_display {
	GtkWidget *rows;
	GtkLabel *status;
	struct wl_registry *registry;
	struct zwlr_output_manager_v1 *manager;
	struct zwlr_output_configuration_v1 *pending;
	GPtrArray *heads;
	uint32_t serial;
};

struct tau_head {
	struct tau_display *display;
	struct zwlr_output_head_v1 *head;
	char *name;
	char *description;
	bool enabled;
	int32_t x, y;
	double scale;
	struct zwlr_output_mode_v1 *current;
	GPtrArray *modes;
	GtkToggleButton *enabled_button;
	GtkComboBox *mode_box;
	GtkWidget *scales;
	GtkSpinButton *x_spin;
	GtkSpinButton *y_spin;
};

static void mode_size(void *data, struct zwlr_output_mode_v1 *mode, int32_t width, int32_t height) {
	(void)mode;
	struct tau_mode *info = data;
	info->width = width;
	info->height = height;
}

static void mode_refresh(void *data, struct zwlr_output_mode_v1 *mode, int32_t refresh) {
	(void)mode;
	struct tau_mode *info = data;
	info->refresh = refresh;
}

static void mode_preferred(void *data, struct zwlr_output_mode_v1 *mode) {
	(void)data;
	(void)mode;
}

static void mode_finished(void *data, struct zwlr_output_mode_v1 *mode) {
	struct tau_mode *info = data;
	(void)mode;
	if (info->mode != NULL) {
		zwlr_output_mode_v1_release(info->mode);
		info->mode = NULL;
	}
}

static const struct zwlr_output_mode_v1_listener mode_listener = {
	.size = mode_size, .refresh = mode_refresh, .preferred = mode_preferred, .finished = mode_finished,
};

static void free_mode(gpointer data) {
	struct tau_mode *mode = data;
	if (mode->mode != NULL) {
		zwlr_output_mode_v1_release(mode->mode);
	}
	g_free(mode);
}

static void free_head(gpointer data) {
	struct tau_head *head = data;
	if (head->head != NULL) {
		zwlr_output_head_v1_release(head->head);
	}
	g_ptr_array_free(head->modes, TRUE);
	g_free(head->name);
	g_free(head->description);
	g_free(head);
}

static void status_text(struct tau_display *display, const char *text) {
	gtk_label_set_text(display->status, text);
}

static bool near_scale(double value, double expected) {
	double delta = value - expected;
	return (delta < 0 ? -delta : delta) < 0.01;
}

static void scale_toggled(GtkToggleButton *button, gpointer data) {
	(void)data;
	GtkStyleContext *style = gtk_widget_get_style_context(GTK_WIDGET(button));
	if (gtk_toggle_button_get_active(button)) {
		gtk_style_context_add_class(style, "on");
	} else {
		gtk_style_context_remove_class(style, "on");
	}
}

static GtkWidget *scale_button(GtkRadioButton *group, const char *id, const char *label, bool active) {
	GtkWidget *button = group == NULL ? gtk_radio_button_new_with_label(NULL, label) :
		gtk_radio_button_new_with_label_from_widget(group, label);
	gtk_toggle_button_set_mode(GTK_TOGGLE_BUTTON(button), FALSE);
	gtk_widget_set_hexpand(button, TRUE);
	gtk_style_context_add_class(gtk_widget_get_style_context(button), "scale");
	g_object_set_data_full(G_OBJECT(button), "scale-id", g_strdup(id), g_free);
	g_signal_connect(button, "toggled", G_CALLBACK(scale_toggled), NULL);
	if (active) {
		gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(button), TRUE);
	}
	scale_toggled(GTK_TOGGLE_BUTTON(button), NULL);
	return button;
}

static void add_scale(GtkBox *box, GtkRadioButton **group, const char *id, const char *label, bool active) {
	GtkWidget *button = scale_button(*group, id, label, active);
	*group = GTK_RADIO_BUTTON(button);
	gtk_box_pack_start(box, button, TRUE, TRUE, 0);
}

static const char *chosen_scale(struct tau_head *head) {
	GList *children = gtk_container_get_children(GTK_CONTAINER(head->scales));
	const char *id = "1";
	for (GList *child = children; child != NULL; child = child->next) {
		if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(child->data))) {
			const char *stored = g_object_get_data(G_OBJECT(child->data), "scale-id");
			if (stored != NULL) {
				id = stored;
			}
		}
	}
	g_list_free(children);
	return id;
}

static struct tau_mode *current_mode(struct tau_head *head) {
	struct tau_mode *fallback = head->modes->len > 0 ? g_ptr_array_index(head->modes, 0) : NULL;
	for (guint index = 0; index < head->modes->len; index++) {
		struct tau_mode *mode = g_ptr_array_index(head->modes, index);
		if (mode->mode == head->current) {
			return mode;
		}
	}
	return fallback;
}

static void rebuild_display(struct tau_display *display) {
	GList *children = gtk_container_get_children(GTK_CONTAINER(display->rows));
	for (GList *child = children; child != NULL; child = child->next) {
		gtk_widget_destroy(child->data);
	}
	g_list_free(children);
	if (display->heads->len == 0) {
		status_text(display, "No displays are available.");
		return;
	}

	for (guint i = 0; i < display->heads->len; i++) {
		struct tau_head *head = g_ptr_array_index(display->heads, i);
		struct tau_mode *shown = current_mode(head);
		GtkWidget *card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
		gtk_widget_set_name(card, "tau-output");
		if (head->description != NULL) {
			gtk_widget_set_tooltip_text(card, head->description);
		}

		GtkWidget *titles = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
		GtkWidget *title = gtk_label_new(head->name != NULL ? head->name : "Display");
		gtk_widget_set_name(title, "tau-output-name");
		gtk_style_context_add_class(gtk_widget_get_style_context(title), "tau-heading");
		gtk_label_set_xalign(GTK_LABEL(title), 0);
		gtk_box_pack_start(GTK_BOX(titles), title, FALSE, FALSE, 0);
		if (head->description != NULL && head->description[0] != '\0') {
			GtkWidget *detail = gtk_label_new(head->description);
			gtk_widget_set_name(detail, "tau-output-detail");
			gtk_style_context_add_class(gtk_widget_get_style_context(detail), "tau-dim");
			gtk_label_set_xalign(GTK_LABEL(detail), 0);
			gtk_label_set_line_wrap(GTK_LABEL(detail), TRUE);
			gtk_box_pack_start(GTK_BOX(titles), detail, FALSE, FALSE, 0);
		}
		const char *scale_text = near_scale(head->scale, 1.5) ? "150%" :
			near_scale(head->scale, 2) ? "200%" : "100%";
		char custom_scale[32];
		if (!near_scale(head->scale, 1) && !near_scale(head->scale, 1.5) && !near_scale(head->scale, 2) &&
				head->scale > 0) {
			g_snprintf(custom_scale, sizeof(custom_scale), "%g%%", head->scale * 100.0);
			scale_text = custom_scale;
		}
		g_autofree char *summary = shown == NULL ? g_strdup(scale_text) :
			shown->refresh > 0 ?
			g_strdup_printf("%d × %d @ %g Hz  ·  %s", shown->width, shown->height,
				shown->refresh / 1000.0, scale_text) :
			g_strdup_printf("%d × %d  ·  %s", shown->width, shown->height, scale_text);
		GtkWidget *summary_label = gtk_label_new(summary);
		gtk_widget_set_name(summary_label, "tau-output-summary");
		gtk_style_context_add_class(gtk_widget_get_style_context(summary_label), "tau-dim");
		gtk_label_set_xalign(GTK_LABEL(summary_label), 0);
		gtk_box_pack_start(GTK_BOX(titles), summary_label, FALSE, FALSE, 0);

		GtkWidget *enabled = gtk_check_button_new_with_label("Enabled");
		head->enabled_button = GTK_TOGGLE_BUTTON(enabled);
		gtk_toggle_button_set_active(head->enabled_button, head->enabled);
		gtk_widget_set_valign(enabled, GTK_ALIGN_CENTER);
		GtkWidget *header = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
		gtk_box_pack_start(GTK_BOX(header), titles, TRUE, TRUE, 0);
		gtk_box_pack_start(GTK_BOX(header), enabled, FALSE, FALSE, 0);
		gtk_box_pack_start(GTK_BOX(card), header, FALSE, FALSE, 0);

		GtkWidget *grid = gtk_grid_new();
		gtk_grid_set_row_spacing(GTK_GRID(grid), 10);
		gtk_grid_set_column_spacing(GTK_GRID(grid), 12);
		gtk_box_pack_start(GTK_BOX(card), grid, FALSE, FALSE, 0);

		GtkWidget *mode = gtk_combo_box_text_new();
		head->mode_box = GTK_COMBO_BOX(mode);
		int selected = 0;
		for (guint mode_index = 0; mode_index < head->modes->len; mode_index++) {
			struct tau_mode *info = g_ptr_array_index(head->modes, mode_index);
			g_autofree char *id = g_strdup_printf("%u", mode_index);
			g_autofree char *label = info->refresh > 0 ?
				g_strdup_printf("%d × %d @ %g Hz", info->width, info->height, info->refresh / 1000.0) :
				g_strdup_printf("%d × %d", info->width, info->height);
			gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(mode), id, label);
			if (info->mode == head->current) {
				selected = (int)mode_index;
			}
		}
		if (head->modes->len > 0) {
			gtk_combo_box_set_active(head->mode_box, selected);
		}
		GtkWidget *mode_name = gtk_label_new_with_mnemonic("_Resolution");
		gtk_label_set_mnemonic_widget(GTK_LABEL(mode_name), mode);
		gtk_widget_set_halign(mode_name, GTK_ALIGN_START);
		gtk_grid_attach(GTK_GRID(grid), mode_name, 0, 0, 1, 1);
		gtk_widget_set_hexpand(mode, TRUE);
		gtk_grid_attach(GTK_GRID(grid), mode, 1, 0, 1, 1);

		GtkWidget *scales = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
		gtk_style_context_add_class(gtk_widget_get_style_context(scales), "linked");
		head->scales = scales;
		GtkRadioButton *group = NULL;
		bool standard = near_scale(head->scale, 1) || near_scale(head->scale, 1.5) || near_scale(head->scale, 2);
		if (!standard && head->scale > 0) {
			char id[32], label[32];
			g_snprintf(id, sizeof(id), "%g", head->scale);
			g_snprintf(label, sizeof(label), "%g%%", head->scale * 100.0);
			add_scale(GTK_BOX(scales), &group, id, label, true);
		}
		add_scale(GTK_BOX(scales), &group, "1", "100%", near_scale(head->scale, 1) || head->scale <= 0);
		add_scale(GTK_BOX(scales), &group, "1.5", "150%", near_scale(head->scale, 1.5));
		add_scale(GTK_BOX(scales), &group, "2", "200%", near_scale(head->scale, 2));
		GtkWidget *scale_name = gtk_label_new_with_mnemonic("_Scale");
		gtk_label_set_mnemonic_widget(GTK_LABEL(scale_name), GTK_WIDGET(group));
		gtk_widget_set_halign(scale_name, GTK_ALIGN_START);
		gtk_grid_attach(GTK_GRID(grid), scale_name, 0, 1, 1, 1);
		gtk_grid_attach(GTK_GRID(grid), scales, 1, 1, 1, 1);

		GtkWidget *x_spin = gtk_spin_button_new_with_range(-8192, 8192, 1);
		GtkWidget *y_spin = gtk_spin_button_new_with_range(-8192, 8192, 1);
		head->x_spin = GTK_SPIN_BUTTON(x_spin);
		head->y_spin = GTK_SPIN_BUTTON(y_spin);
		gtk_entry_set_width_chars(GTK_ENTRY(x_spin), 5);
		gtk_entry_set_width_chars(GTK_ENTRY(y_spin), 5);
		gtk_spin_button_set_value(head->x_spin, head->x);
		gtk_spin_button_set_value(head->y_spin, head->y);
		GtkWidget *place = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
		gtk_box_pack_start(GTK_BOX(place), gtk_label_new("X"), FALSE, FALSE, 0);
		gtk_box_pack_start(GTK_BOX(place), x_spin, TRUE, TRUE, 0);
		gtk_box_pack_start(GTK_BOX(place), gtk_label_new("Y"), FALSE, FALSE, 0);
		gtk_box_pack_start(GTK_BOX(place), y_spin, TRUE, TRUE, 0);
		GtkWidget *place_name = gtk_label_new_with_mnemonic("_Position");
		gtk_label_set_mnemonic_widget(GTK_LABEL(place_name), x_spin);
		gtk_widget_set_halign(place_name, GTK_ALIGN_START);
		gtk_grid_attach(GTK_GRID(grid), place_name, 0, 2, 1, 1);
		gtk_grid_attach(GTK_GRID(grid), place, 1, 2, 1, 1);
		gtk_box_pack_start(GTK_BOX(display->rows), card, FALSE, FALSE, 0);
	}
	gtk_widget_show_all(display->rows);
	status_text(display, "");
}

static void head_name(void *data, struct zwlr_output_head_v1 *head, const char *name) {
	(void)head;
	struct tau_head *info = data;
	g_free(info->name);
	info->name = g_strdup(name);
}

static void head_description(void *data, struct zwlr_output_head_v1 *head, const char *description) {
	(void)head;
	struct tau_head *info = data;
	g_free(info->description);
	info->description = g_strdup(description);
}

static void head_physical_size(void *data, struct zwlr_output_head_v1 *head, int32_t width, int32_t height) {
	(void)data;
	(void)head;
	(void)width;
	(void)height;
}

static void head_mode(void *data, struct zwlr_output_head_v1 *head, struct zwlr_output_mode_v1 *mode) {
	(void)head;
	struct tau_head *info = data;
	struct tau_mode *stored = g_new0(struct tau_mode, 1);
	stored->mode = mode;
	g_ptr_array_add(info->modes, stored);
	zwlr_output_mode_v1_add_listener(mode, &mode_listener, stored);
}

static void head_enabled(void *data, struct zwlr_output_head_v1 *head, int32_t enabled) {
	(void)head;
	struct tau_head *info = data;
	info->enabled = enabled != 0;
}

static void head_current_mode(void *data, struct zwlr_output_head_v1 *head, struct zwlr_output_mode_v1 *mode) {
	(void)head;
	struct tau_head *info = data;
	info->current = mode;
}

static void head_position(void *data, struct zwlr_output_head_v1 *head, int32_t x, int32_t y) {
	(void)head;
	struct tau_head *info = data;
	info->x = x;
	info->y = y;
}

static void head_transform(void *data, struct zwlr_output_head_v1 *head, int32_t transform) {
	(void)data;
	(void)head;
	(void)transform;
}

static void head_scale(void *data, struct zwlr_output_head_v1 *head, wl_fixed_t scale) {
	(void)head;
	struct tau_head *info = data;
	info->scale = wl_fixed_to_double(scale);
}

static void head_finished(void *data, struct zwlr_output_head_v1 *head) {
	(void)head;
	struct tau_head *info = data;
	if (info->head != NULL) {
		zwlr_output_head_v1_release(info->head);
		info->head = NULL;
	}
	g_ptr_array_remove(info->display->heads, info);
}

static void head_make(void *data, struct zwlr_output_head_v1 *head, const char *make) {
	(void)data;
	(void)head;
	(void)make;
}

static void head_model(void *data, struct zwlr_output_head_v1 *head, const char *model) {
	(void)data;
	(void)head;
	(void)model;
}

static void head_serial(void *data, struct zwlr_output_head_v1 *head, const char *serial) {
	(void)data;
	(void)head;
	(void)serial;
}

static void head_adaptive_sync(void *data, struct zwlr_output_head_v1 *head, uint32_t state) {
	(void)data;
	(void)head;
	(void)state;
}

static const struct zwlr_output_head_v1_listener head_listener = {
	.name = head_name, .description = head_description, .physical_size = head_physical_size,
	.mode = head_mode, .enabled = head_enabled, .current_mode = head_current_mode,
	.position = head_position, .transform = head_transform, .scale = head_scale,
	.finished = head_finished, .make = head_make, .model = head_model,
	.serial_number = head_serial, .adaptive_sync = head_adaptive_sync,
};

static void config_finished(struct tau_display *display, struct zwlr_output_configuration_v1 *config,
		const char *text) {
	if (display->pending == config) {
		display->pending = NULL;
	}
	zwlr_output_configuration_v1_destroy(config);
	status_text(display, text);
}

static void config_succeeded(void *data, struct zwlr_output_configuration_v1 *config) {
	config_finished(data, config, "Display configuration applied.");
}

static void config_failed(void *data, struct zwlr_output_configuration_v1 *config) {
	config_finished(data, config, "The display rejected that configuration.");
}

static void config_cancelled(void *data, struct zwlr_output_configuration_v1 *config) {
	config_finished(data, config, "Display configuration is out of date. Try again.");
}

static const struct zwlr_output_configuration_v1_listener config_listener = {
	.succeeded = config_succeeded, .failed = config_failed, .cancelled = config_cancelled,
};

static void apply_display(GtkButton *button, gpointer data) {
	(void)button;
	struct tau_display *display = data;
	if (display->manager == NULL) {
		status_text(display, "This session does not publish display configuration.");
		return;
	}
	if (display->pending != NULL) {
		status_text(display, "Display configuration is still pending.");
		return;
	}
	if (display->heads->len == 0) {
		status_text(display, "No displays are available.");
		return;
	}
	struct zwlr_output_configuration_v1 *config =
		zwlr_output_manager_v1_create_configuration(display->manager, display->serial);
	for (guint i = 0; i < display->heads->len; i++) {
		struct tau_head *head = g_ptr_array_index(display->heads, i);
		if (!gtk_toggle_button_get_active(head->enabled_button)) {
			zwlr_output_configuration_v1_disable_head(config, head->head);
			continue;
		}
		const char *mode_id = gtk_combo_box_get_active_id(head->mode_box);
		char *end = NULL;
		unsigned long mode_index = mode_id == NULL ? head->modes->len : strtoul(mode_id, &end, 10);
		if (mode_id == NULL || *end != '\0' || mode_index >= head->modes->len) {
			zwlr_output_configuration_v1_destroy(config);
			status_text(display, "Choose a mode for each enabled display.");
			return;
		}
		struct tau_mode *mode = g_ptr_array_index(head->modes, mode_index);
		struct zwlr_output_configuration_head_v1 *configured =
			zwlr_output_configuration_v1_enable_head(config, head->head);
		zwlr_output_configuration_head_v1_set_mode(configured, mode->mode);
		zwlr_output_configuration_head_v1_set_position(configured,
			gtk_spin_button_get_value_as_int(head->x_spin),
			gtk_spin_button_get_value_as_int(head->y_spin));
		const char *scale_id = chosen_scale(head);
		zwlr_output_configuration_head_v1_set_scale(configured,
			wl_fixed_from_double(g_ascii_strtod(scale_id, NULL)));
	}
	display->pending = config;
	zwlr_output_configuration_v1_add_listener(config, &config_listener, display);
	zwlr_output_configuration_v1_apply(config);
}

static void manager_head(void *data, struct zwlr_output_manager_v1 *manager, struct zwlr_output_head_v1 *head) {
	(void)manager;
	struct tau_display *display = data;
	struct tau_head *info = g_new0(struct tau_head, 1);
	info->display = display;
	info->head = head;
	info->modes = g_ptr_array_new_with_free_func(free_mode);
	info->scale = 1;
	g_ptr_array_add(display->heads, info);
	zwlr_output_head_v1_add_listener(head, &head_listener, info);
}

static void manager_done(void *data, struct zwlr_output_manager_v1 *manager, uint32_t serial) {
	(void)manager;
	struct tau_display *display = data;
	display->serial = serial;
	rebuild_display(display);
}

static void manager_finished(void *data, struct zwlr_output_manager_v1 *manager) {
	(void)manager;
	struct tau_display *display = data;
	display->manager = NULL;
	status_text(display, "Display configuration is no longer available.");
}

static const struct zwlr_output_manager_v1_listener manager_listener = {
	.head = manager_head, .done = manager_done, .finished = manager_finished,
};

static void registry_global(void *data, struct wl_registry *registry, uint32_t name,
		const char *interface, uint32_t version) {
	struct tau_display *display = data;
	if (display->manager == NULL && g_strcmp0(interface, zwlr_output_manager_v1_interface.name) == 0) {
		uint32_t bound = version < 4 ? version : 4;
		display->manager = wl_registry_bind(registry, name, &zwlr_output_manager_v1_interface, bound);
		zwlr_output_manager_v1_add_listener(display->manager, &manager_listener, display);
	}
}

static void registry_remove(void *data, struct wl_registry *registry, uint32_t name) {
	(void)data;
	(void)registry;
	(void)name;
}

static void free_display(gpointer data) {
	struct tau_display *display = data;
	if (display->pending != NULL) {
		zwlr_output_configuration_v1_destroy(display->pending);
	}
	g_ptr_array_free(display->heads, TRUE);
	if (display->manager != NULL) {
		zwlr_output_manager_v1_stop(display->manager);
		zwlr_output_manager_v1_destroy(display->manager);
	}
	wl_registry_destroy(display->registry);
	g_free(display);
}

GtkWidget *tau_display_page(void) {
	GdkDisplay *gdk = gdk_display_get_default();
	if (gdk == NULL || !GDK_IS_WAYLAND_DISPLAY(gdk)) {
		GtkWidget *label = gtk_label_new("Display configuration is available in a tauWay session.");
		gtk_label_set_line_wrap(GTK_LABEL(label), TRUE);
		gtk_label_set_xalign(GTK_LABEL(label), 0);
		gtk_style_context_add_class(gtk_widget_get_style_context(label), "tau-dim");
		return label;
	}

	struct tau_display *display = g_new0(struct tau_display, 1);
	display->heads = g_ptr_array_new_with_free_func(free_head);
	GtkWidget *page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
	display->rows = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
	gtk_box_pack_start(GTK_BOX(page), display->rows, TRUE, TRUE, 0);
	GtkWidget *status = gtk_label_new("Waiting for displays.");
	display->status = GTK_LABEL(status);
	gtk_label_set_line_wrap(display->status, TRUE);
	gtk_label_set_xalign(display->status, 0);
	gtk_box_pack_start(GTK_BOX(page), status, FALSE, FALSE, 0);
	GtkWidget *apply = gtk_button_new_with_mnemonic("_Apply");
	gtk_widget_set_halign(apply, GTK_ALIGN_END);
	gtk_style_context_add_class(gtk_widget_get_style_context(apply), "suggested-action");
	g_signal_connect(apply, "clicked", G_CALLBACK(apply_display), display);
	gtk_box_pack_start(GTK_BOX(page), apply, FALSE, FALSE, 0);

	display->registry = wl_display_get_registry(gdk_wayland_display_get_wl_display(gdk));
	static const struct wl_registry_listener listener = { registry_global, registry_remove };
	wl_registry_add_listener(display->registry, &listener, display);
	g_object_set_data_full(G_OBJECT(page), "tau-display", display, free_display);
	return page;
}
