/* SPDX-License-Identifier: GPL-3.0-only */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <wlr/backend.h>
#include <wlr/types/wlr_output.h>
#include <wlr/types/wlr_output_layout.h>
#include <wlr/types/wlr_output_management_v1.h>
#include <wlr/types/wlr_scene.h>

#include "server.h"
#include "wlr-output-management-unstable-v1-protocol.h"

struct output {
	struct compositor *server;
	struct wlr_output *device;
	struct wlr_scene_output *scene;
	struct wlr_box usable;
	struct wl_list link;
	struct wl_listener frame, request_state, destroy;
	int x, y;
};

struct wlr_box usable_output_area(struct compositor *server, struct wlr_output *device) {
	struct output *output = device->data;
	if (output != NULL) {
		return output->usable;
	}
	struct wlr_box box;
	wlr_output_layout_get_box(server->layout, device, &box);
	return box;
}

void set_usable_output_area(struct wlr_output *device, const struct wlr_box *box) {
	struct output *output = device->data;
	if (output != NULL) {
		output->usable = *box;
	}
}

static void publish_outputs(struct compositor *server) {
	if (server->output_manager == NULL || server->closing) {
		return;
	}
	struct wlr_output_configuration_v1 *config = wlr_output_configuration_v1_create();
	if (config == NULL) {
		return;
	}
	struct output *output;
	wl_list_for_each(output, &server->monitors, link) {
		struct wlr_output_configuration_head_v1 *head =
			wlr_output_configuration_head_v1_create(config, output->device);
		if (head == NULL) {
			wlr_output_configuration_v1_destroy(config);
			return;
		}
		if (wlr_output_layout_get(server->layout, output->device) != NULL) {
			struct wlr_box box;
			wlr_output_layout_get_box(server->layout, output->device, &box);
			output->x = box.x;
			output->y = box.y;
		}
		head->state.x = output->x;
		head->state.y = output->y;
	}
	wlr_output_manager_v1_set_configuration(server->output_manager, config);
}

static void frame(struct wl_listener *listener, void *data) {
	(void)data;
	struct output *output = wl_container_of(listener, output, frame);
	if (!wlr_scene_output_commit(output->scene, NULL)) {
		fputs("tauway: Output rendering failed\n", stderr);
		return;
	}
	struct timespec now;
	if (clock_gettime(CLOCK_MONOTONIC, &now) == 0) {
		wlr_scene_output_send_frame_done(output->scene, &now);
	}
}

static void request_state(struct wl_listener *listener, void *data) {
	struct output *output = wl_container_of(listener, output, request_state);
	const struct wlr_output_event_request_state *event = data;
	if (wlr_output_commit_state(output->device, event->state)) {
		arrange_layers(output->server);
		publish_outputs(output->server);
	} else {
		fputs("tauway: Output rejected the requested mode\n", stderr);
	}
}

static void destroy(struct wl_listener *listener, void *data) {
	(void)data;
	struct output *output = wl_container_of(listener, output, destroy);
	struct compositor *server = output->server;
	wl_list_remove(&output->link);
	wl_list_remove(&output->frame.link);
	wl_list_remove(&output->request_state.link);
	wl_list_remove(&output->destroy.link);
	output->device->data = NULL;
	free(output);
	if (--server->outputs == 0 && server->exit_on_last_output) {
		wl_display_terminate(server->display);
	}
	publish_outputs(server);
}

static void new_output(struct wl_listener *listener, void *data) {
	struct compositor *server = wl_container_of(listener, server, new_output);
	struct wlr_output *device = data;
	struct output *output = calloc(1, sizeof(*output));
	if (output == NULL || !wlr_output_init_render(device, server->allocator, server->renderer)) {
		goto fail;
	}
	struct wlr_output_state state;
	wlr_output_state_init(&state);
	wlr_output_state_set_enabled(&state, true);
	struct wlr_output_mode *mode = wlr_output_preferred_mode(device);
	if (mode != NULL) {
		wlr_output_state_set_mode(&state, mode);
	}
	bool enabled = wlr_output_commit_state(device, &state);
	wlr_output_state_finish(&state);
	if (!enabled) {
		goto fail;
	}

	struct wlr_output_layout_output *layout = wlr_output_layout_add_auto(server->layout, device);
	if (layout == NULL) {
		goto fail;
	}
	output->scene = wlr_scene_output_create(server->scene, device);
	if (output->scene == NULL) {
		wlr_output_layout_remove(server->layout, device);
		goto fail;
	}
	wlr_scene_output_layout_add_output(server->scene_layout, layout, output->scene);
	output->server = server;
	output->device = device;
	device->data = output;
	struct wlr_box box;
	wlr_output_layout_get_box(server->layout, device, &box);
	output->x = box.x;
	output->y = box.y;
	wl_list_insert(&server->monitors, &output->link);
	output->frame.notify = frame;
	output->request_state.notify = request_state;
	output->destroy.notify = destroy;
	wl_signal_add(&device->events.frame, &output->frame);
	wl_signal_add(&device->events.request_state, &output->request_state);
	wl_signal_add(&device->events.destroy, &output->destroy);
	server->outputs++;
	workspace_output_enter(server, device);
	arrange_layers(server);
	publish_outputs(server);
	return;

fail:
	fprintf(stderr, "tauway: Could not configure output %s\n", device->name);
	free(output);
}

static bool configuration_complete(const struct wlr_output_configuration_v1 *config) {
	struct wlr_output_head_v1 *head;
	wl_list_for_each(head, &config->manager->heads, link) {
		bool found = false;
		struct wlr_output_configuration_head_v1 *configured;
		wl_list_for_each(configured, &config->heads, link) {
			if (configured->state.output == head->state.output) {
				found = true;
				break;
			}
		}
		if (!found) {
			return false;
		}
	}
	return true;
}

static bool head_acceptable(const struct wlr_output_head_v1_state *state) {
	if (state->output == NULL || state->output->data == NULL) {
		return false;
	}
	if (!state->enabled) {
		return true;
	}
	if (state->scale <= 0) {
		return false;
	}
	return state->mode != NULL ||
		(state->custom_mode.width > 0 && state->custom_mode.height > 0);
}

static int enabled_count(struct compositor *server, const struct wlr_output_configuration_v1 *config) {
	int count = 0;
	struct output *output;
	wl_list_for_each(output, &server->monitors, link) {
		bool enabled = output->device->enabled;
		struct wlr_output_configuration_head_v1 *head;
		wl_list_for_each(head, &config->heads, link) {
			if (head->state.output == output->device) {
				enabled = head->state.enabled;
				break;
			}
		}
		count += enabled;
	}
	return count;
}

static bool commit_outputs(struct compositor *server, struct wlr_output_configuration_v1 *config,
		bool apply) {
	size_t count = 0;
	struct wlr_backend_output_state *states = wlr_output_configuration_v1_build_state(config, &count);
	if (states == NULL) {
		return false;
	}
	for (size_t i = 0; i < count; i++) {
		/* Nested and headless backends reject a variable-refresh request. */
		states[i].base.committed &= ~WLR_OUTPUT_STATE_ADAPTIVE_SYNC_ENABLED;
	}
	bool ok = wlr_backend_test(server->backend, states, count);
	if (ok && apply) {
		ok = wlr_backend_commit(server->backend, states, count);
	}
	for (size_t i = 0; i < count; i++) {
		wlr_output_state_finish(&states[i].base);
	}
	free(states);
	if (!ok || !apply) {
		return ok;
	}

	struct wlr_output_configuration_head_v1 *head;
	wl_list_for_each(head, &config->heads, link) {
		struct output *output = head->state.output->data;
		output->x = head->state.x;
		output->y = head->state.y;
		if (head->state.enabled) {
			if (wlr_output_layout_add(server->layout, output->device, head->state.x, head->state.y) == NULL) {
				return false;
			}
		} else {
			wlr_output_layout_remove(server->layout, output->device);
		}
	}
	arrange_layers(server);
	return true;
}

static void apply_output_configuration(struct compositor *server,
		struct wlr_output_configuration_v1 *config, bool apply) {
	if (!configuration_complete(config)) {
		if (config->resource != NULL) {
			wl_resource_post_error(config->resource,
				ZWLR_OUTPUT_CONFIGURATION_V1_ERROR_UNCONFIGURED_HEAD,
				"every head must be enabled or disabled");
		}
		wlr_output_configuration_v1_destroy(config);
		return;
	}

	bool acceptable = enabled_count(server, config) > 0;
	if (acceptable) {
		struct wlr_output_configuration_head_v1 *head;
		wl_list_for_each(head, &config->heads, link) {
			acceptable = acceptable && head_acceptable(&head->state);
		}
	}
	/* Keep one enabled output so the session still has a place to draw. */
	bool ok = acceptable && commit_outputs(server, config, apply);
	if (ok) {
		wlr_output_configuration_v1_send_succeeded(config);
	} else {
		wlr_output_configuration_v1_send_failed(config);
	}
	wlr_output_configuration_v1_destroy(config);
	if (ok && apply) {
		publish_outputs(server);
	}
}

static void handle_output_apply(struct wl_listener *listener, void *data) {
	struct compositor *server = wl_container_of(listener, server, output_apply);
	apply_output_configuration(server, data, true);
}

static void handle_output_test(struct wl_listener *listener, void *data) {
	struct compositor *server = wl_container_of(listener, server, output_test);
	apply_output_configuration(server, data, false);
}

bool setup_outputs(struct compositor *server) {
	server->output_manager = wlr_output_manager_v1_create(server->display);
	if (server->output_manager == NULL) {
		return false;
	}
	server->output_apply.notify = handle_output_apply;
	wl_signal_add(&server->output_manager->events.apply, &server->output_apply);
	server->output_test.notify = handle_output_test;
	wl_signal_add(&server->output_manager->events.test, &server->output_test);
	server->new_output.notify = new_output;
	wl_signal_add(&server->backend->events.new_output, &server->new_output);
	return true;
}

void finish_outputs(struct compositor *server) {
	wl_list_remove(&server->new_output.link);
	wl_list_remove(&server->output_apply.link);
	wl_list_remove(&server->output_test.link);
}
