/* SPDX-License-Identifier: GPL-3.0-only */
#include <stdlib.h>
#include <stdio.h>
#include <wlr/backend.h>
#include <wlr/types/wlr_compositor.h>
#include <wlr/types/wlr_cursor.h>
#include <wlr/types/wlr_data_device.h>
#include <wlr/types/wlr_keyboard_group.h>
#include <wlr/types/wlr_pointer.h>
#include <wlr/types/wlr_primary_selection.h>
#include <wlr/types/wlr_primary_selection_v1.h>
#include <wlr/types/wlr_scene.h>
#include <wlr/types/wlr_seat.h>
#include <wlr/types/wlr_xcursor_manager.h>
#include <wlr/types/wlr_xdg_shell.h>
#include <wlr/util/edges.h>
#include <xkbcommon/xkbcommon.h>

#include "server.h"

struct input {
	struct compositor *server;
	struct wlr_seat *seat;
	struct wlr_cursor *cursor;
	struct wlr_xcursor_manager *theme;
	struct wlr_keyboard_group *keys;
	struct wl_listener device, key, modifiers;
	struct wl_listener motion, absolute, button, axis, frame;
	struct wl_listener cursor_image, selection, primary_selection;
	struct wl_list devices;
	bool shortcut[256];
	struct window *grab;
	uint32_t edges;
	double grab_x, grab_y;
	struct wlr_box original;
};

struct attached_device {
	struct input *input;
	struct wl_list link;
	struct wl_listener destroy;
	bool pointer;
};

static void capabilities(struct input *input) {
	uint32_t caps = 0;
	if (!wl_list_empty(&input->keys->devices)) {
		caps |= WL_SEAT_CAPABILITY_KEYBOARD;
	}
	struct attached_device *device;
	wl_list_for_each(device, &input->devices, link) {
		if (device->pointer) {
			caps |= WL_SEAT_CAPABILITY_POINTER;
			break;
		}
	}
	if (!(caps & WL_SEAT_CAPABILITY_POINTER) && input->grab != NULL) {
		cancel_window_grab(input->grab);
	}
	wlr_seat_set_capabilities(input->seat, caps);
}

static void enter_window(struct input *input, struct window *window) {
	struct wlr_keyboard *keyboard = &input->keys->keyboard;
	uint32_t pressed[sizeof(keyboard->keycodes) / sizeof(keyboard->keycodes[0])];
	size_t count = 0;
	for (size_t i = 0; i < keyboard->num_keycodes; i++) {
		uint32_t key = keyboard->keycodes[i];
		if (key >= sizeof(input->shortcut) / sizeof(input->shortcut[0]) || !input->shortcut[key]) {
			pressed[count++] = key;
		}
	}
	wlr_seat_keyboard_notify_enter(input->seat, window->surface->surface,
		pressed, count, &keyboard->modifiers);
}

void focus_window(struct compositor *server, struct window *window) {
	struct window *previous = server->focused;
	if (previous == window) {
		return;
	}
	if (previous != NULL && previous->surface->initialized) {
		wlr_xdg_toplevel_set_activated(previous->toplevel, false);
	}
	server->focused = window;
	if (window == NULL) {
		wlr_seat_keyboard_notify_clear_focus(server->input->seat);
		return;
	}
	wlr_scene_node_raise_to_top(&window->tree->node);
	wl_list_remove(&window->mapped);
	wl_list_insert(&server->windows, &window->mapped);
	wlr_xdg_toplevel_set_activated(window->toplevel, true);
	enter_window(server->input, window);
}

void focus_workspace(struct compositor *server) {
	struct window *window;
	wl_list_for_each(window, &server->windows, mapped) {
		if (window->workspace == server->workspace) {
			focus_window(server, window);
			return;
		}
	}
	focus_window(server, NULL);
}

static bool handle_shortcut(struct input *input, xkb_keysym_t sym, uint32_t code) {
	struct compositor *server = input->server;
	if (sym >= XKB_KEY_F1 && sym <= XKB_KEY_F3) {
		server->workspace = sym - XKB_KEY_F1;
		if (server->focused != NULL) {
			cancel_window_grab(server->focused);
			if (wlr_keyboard_get_modifiers(&input->keys->keyboard) & WLR_MODIFIER_SHIFT) {
				server->focused->workspace = server->workspace;
			}
		}
		struct window *window;
		wl_list_for_each(window, &server->windows, mapped) {
			wlr_scene_node_set_enabled(&window->tree->node, window->workspace == server->workspace);
		}
		wlr_seat_pointer_notify_clear_focus(input->seat);
		focus_workspace(server);
		input->shortcut[code] = true;
		return true;
	}
	if (sym == XKB_KEY_Escape) {
		wl_display_terminate(server->display);
		return true;
	}
	if (server->focused == NULL || (sym != XKB_KEY_F4 && sym != XKB_KEY_F10 && sym != XKB_KEY_Tab)) {
		return false;
	}
	input->shortcut[code] = true;
	switch (sym) {
	case XKB_KEY_F4:
		wlr_xdg_toplevel_send_close(server->focused->toplevel);
		break;
	case XKB_KEY_F10:
		toggle_maximized(server->focused);
		break;
	case XKB_KEY_Tab:
		{
			struct window *next;
			wl_list_for_each_reverse(next, &server->windows, mapped) {
				if (next->workspace == server->workspace) {
					focus_window(server, next);
					break;
				}
			}
		}
		break;
	}
	return true;
}

static void key(struct wl_listener *listener, void *data) {
	struct input *input = wl_container_of(listener, input, key);
	const struct wlr_keyboard_key_event *event = data;
	struct wlr_keyboard *keyboard = &input->keys->keyboard;
	uint32_t code = event->keycode;
	if (code < sizeof(input->shortcut) / sizeof(input->shortcut[0])) {
		if (input->shortcut[code]) {
			input->shortcut[code] = event->state == WL_KEYBOARD_KEY_STATE_PRESSED;
			return;
		}
		if (event->state == WL_KEYBOARD_KEY_STATE_PRESSED &&
				(wlr_keyboard_get_modifiers(keyboard) & WLR_MODIFIER_ALT)) {
			xkb_keysym_t sym = xkb_state_key_get_one_sym(keyboard->xkb_state, code + 8);
			if (handle_shortcut(input, sym, code)) {
				return;
			}
		}
	}
	wlr_seat_keyboard_notify_key(input->seat, event->time_msec, code, event->state);
}

static void modifiers(struct wl_listener *listener, void *data) {
	(void)data;
	struct input *input = wl_container_of(listener, input, modifiers);
	wlr_seat_keyboard_notify_modifiers(input->seat, &input->keys->keyboard.modifiers);
}

static struct window *window_at(struct input *input, struct wlr_surface **surface,
		double *sx, double *sy) {
	*surface = NULL;
	struct wlr_scene_node *node = wlr_scene_node_at(&input->server->scene->tree.node,
		input->cursor->x, input->cursor->y, sx, sy);
	if (node == NULL || node->type != WLR_SCENE_NODE_BUFFER) {
		return NULL;
	}
	struct wlr_scene_surface *scene = wlr_scene_surface_try_from_buffer(wlr_scene_buffer_from_node(node));
	if (scene == NULL) {
		return NULL;
	}
	*surface = scene->surface;
	for (struct wlr_scene_tree *tree = node->parent; tree != NULL; tree = tree->node.parent) {
		if (tree->node.data != NULL) {
			return tree->node.data;
		}
	}
	return NULL;
}

void begin_window_grab(struct window *window, struct wlr_seat_client *seat,
		uint32_t serial, uint32_t edges) {
	struct input *input = window->server->input;
	if (window->mode != WINDOW_NORMAL || input->grab != NULL ||
			seat != input->seat->pointer_state.focused_client ||
			!wlr_seat_validate_pointer_grab_serial(input->seat, NULL, serial)) {
		return;
	}
	struct wlr_surface *surface;
	double sx, sy;
	if (window_at(input, &surface, &sx, &sy) != window) {
		return;
	}
	input->grab = window;
	input->edges = edges;
	input->grab_x = input->cursor->x;
	input->grab_y = input->cursor->y;
	input->original = (struct wlr_box) {
		.x = window->tree->node.x, .y = window->tree->node.y,
		.width = window->surface->geometry.width, .height = window->surface->geometry.height,
	};
	if (edges != 0) {
		wlr_xdg_toplevel_set_resizing(window->toplevel, true);
	}
}

void cancel_window_grab(struct window *window) {
	struct input *input = window->server->input;
	if (input->grab == window) {
		input->grab = NULL;
		if (input->edges != 0 && window->surface->initialized) {
			wlr_xdg_toplevel_set_resizing(window->toplevel, false);
		}
	}
}

static int constrain(int size, int minimum, int maximum) {
	if (size < minimum || size < 1) {
		return minimum > 0 ? minimum : 1;
	}
	return maximum > 0 && size > maximum ? maximum : size;
}

static void transform_window(struct input *input) {
	int dx = (int)(input->cursor->x - input->grab_x);
	int dy = (int)(input->cursor->y - input->grab_y);
	struct wlr_box box = input->original;
	struct window *window = input->grab;
	uint32_t edges = input->edges;
	if (edges == 0) {
		wlr_scene_node_set_position(&window->tree->node, box.x + dx, box.y + dy);
		return;
	}
	int width = box.width + ((edges & WLR_EDGE_LEFT) ? -dx : (edges & WLR_EDGE_RIGHT) ? dx : 0);
	int height = box.height + ((edges & WLR_EDGE_TOP) ? -dy : (edges & WLR_EDGE_BOTTOM) ? dy : 0);
	const struct wlr_xdg_toplevel_state *state = &window->toplevel->current;
	width = constrain(width, state->min_width, state->max_width);
	height = constrain(height, state->min_height, state->max_height);
	wlr_xdg_toplevel_set_size(window->toplevel, width, height);
	wlr_scene_node_set_position(&window->tree->node,
		box.x + ((edges & WLR_EDGE_LEFT) ? box.width - width : 0),
		box.y + ((edges & WLR_EDGE_TOP) ? box.height - height : 0));
}

static void pointer_motion(struct input *input, uint32_t time) {
	if (input->grab != NULL) {
		transform_window(input);
		return;
	}
	struct wlr_surface *surface;
	double sx, sy;
	window_at(input, &surface, &sx, &sy);
	if (surface != NULL) {
		wlr_seat_pointer_notify_enter(input->seat, surface, sx, sy);
		wlr_seat_pointer_notify_motion(input->seat, time, sx, sy);
	} else {
		wlr_seat_pointer_notify_clear_focus(input->seat);
		wlr_cursor_set_xcursor(input->cursor, input->theme, "default");
	}
}

static void motion(struct wl_listener *listener, void *data) {
	struct input *input = wl_container_of(listener, input, motion);
	const struct wlr_pointer_motion_event *event = data;
	wlr_cursor_move(input->cursor, &event->pointer->base, event->delta_x, event->delta_y);
	pointer_motion(input, event->time_msec);
}

static void absolute(struct wl_listener *listener, void *data) {
	struct input *input = wl_container_of(listener, input, absolute);
	const struct wlr_pointer_motion_absolute_event *event = data;
	wlr_cursor_warp_absolute(input->cursor, &event->pointer->base, event->x, event->y);
	pointer_motion(input, event->time_msec);
}

static void button(struct wl_listener *listener, void *data) {
	struct input *input = wl_container_of(listener, input, button);
	const struct wlr_pointer_button_event *event = data;
	if (input->grab == NULL && event->state == WL_POINTER_BUTTON_STATE_PRESSED) {
		struct wlr_surface *surface;
		double sx, sy;
		struct window *window = window_at(input, &surface, &sx, &sy);
		if (window != NULL || surface == NULL) {
			focus_window(input->server, window);
		}
	}
	wlr_seat_pointer_notify_button(input->seat, event->time_msec, event->button, event->state);
	if (input->grab != NULL && input->seat->pointer_state.button_count == 0) {
		cancel_window_grab(input->grab);
		pointer_motion(input, event->time_msec);
	}
}

static void axis(struct wl_listener *listener, void *data) {
	struct input *input = wl_container_of(listener, input, axis);
	const struct wlr_pointer_axis_event *event = data;
	wlr_seat_pointer_notify_axis(input->seat, event->time_msec, event->orientation,
		event->delta, event->delta_discrete, event->source, event->relative_direction);
}

static void frame(struct wl_listener *listener, void *data) {
	(void)data;
	struct input *input = wl_container_of(listener, input, frame);
	wlr_seat_pointer_notify_frame(input->seat);
}

static void cursor_image(struct wl_listener *listener, void *data) {
	struct input *input = wl_container_of(listener, input, cursor_image);
	const struct wlr_seat_pointer_request_set_cursor_event *event = data;
	if (event->seat_client == input->seat->pointer_state.focused_client) {
		wlr_cursor_set_surface(input->cursor, event->surface, event->hotspot_x, event->hotspot_y);
	}
}

static void selection(struct wl_listener *listener, void *data) {
	struct input *input = wl_container_of(listener, input, selection);
	const struct wlr_seat_request_set_selection_event *event = data;
	wlr_seat_set_selection(input->seat, event->source, event->serial);
}

static void primary_selection(struct wl_listener *listener, void *data) {
	struct input *input = wl_container_of(listener, input, primary_selection);
	const struct wlr_seat_request_set_primary_selection_event *event = data;
	wlr_seat_set_primary_selection(input->seat, event->source, event->serial);
}

static void remove_device(struct wl_listener *listener, void *data) {
	(void)data;
	struct attached_device *device = wl_container_of(listener, device, destroy);
	wl_list_remove(&device->destroy.link);
	wl_list_remove(&device->link);
	capabilities(device->input);
	free(device);
}

static void device(struct wl_listener *listener, void *data) {
	struct input *input = wl_container_of(listener, input, device);
	struct wlr_input_device *dev = data;
	if (dev->type != WLR_INPUT_DEVICE_KEYBOARD && dev->type != WLR_INPUT_DEVICE_POINTER) {
		return;
	}
	struct attached_device *attached = calloc(1, sizeof(*attached));
	if (attached == NULL) {
		fputs("tauway: Could not allocate input device state\n", stderr);
		return;
	}
	if (dev->type == WLR_INPUT_DEVICE_KEYBOARD) {
		struct wlr_keyboard *keyboard = wlr_keyboard_from_input_device(dev);
		if (!wlr_keyboard_set_keymap(keyboard, input->keys->keyboard.keymap)) {
			fputs("tauway: Could not configure keyboard keymap\n", stderr);
			free(attached);
			return;
		}
		wlr_keyboard_set_repeat_info(keyboard, 25, 600);
		if (!wlr_keyboard_group_add_keyboard(input->keys, keyboard)) {
			fputs("tauway: Could not attach keyboard\n", stderr);
			free(attached);
			return;
		}
	} else {
		attached->pointer = true;
		wlr_cursor_attach_input_device(input->cursor, dev);
	}
	attached->input = input;
	attached->destroy.notify = remove_device;
	wl_signal_add(&dev->events.destroy, &attached->destroy);
	wl_list_insert(&input->devices, &attached->link);
	capabilities(input);
}

#define LISTEN(field, signal) do { \
	input->field.notify = field; \
	wl_signal_add((signal), &input->field); \
} while (0)

bool setup_input(struct compositor *server) {
	struct input *input = calloc(1, sizeof(*input));
	if (input == NULL) {
		return false;
	}
	input->server = server;
	input->seat = wlr_seat_create(server->display, "seat0");
	input->cursor = wlr_cursor_create();
	input->theme = wlr_xcursor_manager_create(NULL, 24);
	input->keys = wlr_keyboard_group_create();
	struct xkb_context *context = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
	struct xkb_keymap *keymap = context == NULL ? NULL :
		xkb_keymap_new_from_names(context, NULL, XKB_KEYMAP_COMPILE_NO_FLAGS);
	bool ok = input->seat != NULL && input->cursor != NULL && input->theme != NULL &&
		input->keys != NULL && keymap != NULL &&
		wlr_keyboard_set_keymap(&input->keys->keyboard, keymap) &&
		wlr_data_device_manager_create(server->display) != NULL &&
		wlr_primary_selection_v1_device_manager_create(server->display) != NULL;
	xkb_keymap_unref(keymap);
	xkb_context_unref(context);
	if (!ok) {
		if (input->keys != NULL) wlr_keyboard_group_destroy(input->keys);
		if (input->theme != NULL) wlr_xcursor_manager_destroy(input->theme);
		if (input->cursor != NULL) wlr_cursor_destroy(input->cursor);
		free(input);
		return false;
	}
	server->input = input;
	wl_list_init(&input->devices);
	wlr_keyboard_set_repeat_info(&input->keys->keyboard, 25, 600);
	wlr_seat_set_keyboard(input->seat, &input->keys->keyboard);
	wlr_cursor_attach_output_layout(input->cursor, server->layout);
	wlr_cursor_set_xcursor(input->cursor, input->theme, "default");
	LISTEN(device, &server->backend->events.new_input);
	LISTEN(key, &input->keys->keyboard.events.key);
	LISTEN(modifiers, &input->keys->keyboard.events.modifiers);
	LISTEN(motion, &input->cursor->events.motion);
	LISTEN(absolute, &input->cursor->events.motion_absolute);
	LISTEN(button, &input->cursor->events.button);
	LISTEN(axis, &input->cursor->events.axis);
	LISTEN(frame, &input->cursor->events.frame);
	LISTEN(cursor_image, &input->seat->events.request_set_cursor);
	LISTEN(selection, &input->seat->events.request_set_selection);
	LISTEN(primary_selection, &input->seat->events.request_set_primary_selection);
	return true;
}
#undef LISTEN

void finish_input(struct compositor *server) {
	struct input *input = server->input;
	if (input == NULL) {
		return;
	}
	wl_list_remove(&input->device.link);
	wl_list_remove(&input->key.link);
	wl_list_remove(&input->modifiers.link);
	wl_list_remove(&input->motion.link);
	wl_list_remove(&input->absolute.link);
	wl_list_remove(&input->button.link);
	wl_list_remove(&input->axis.link);
	wl_list_remove(&input->frame.link);
	wl_list_remove(&input->cursor_image.link);
	wl_list_remove(&input->selection.link);
	wl_list_remove(&input->primary_selection.link);
	struct attached_device *device, *next;
	wl_list_for_each_safe(device, next, &input->devices, link) {
		remove_device(&device->destroy, NULL);
	}
	wlr_seat_set_keyboard(input->seat, NULL);
	wlr_keyboard_group_destroy(input->keys);
	wlr_cursor_destroy(input->cursor);
	wlr_xcursor_manager_destroy(input->theme);
	free(input);
}
