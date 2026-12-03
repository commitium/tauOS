/* SPDX-License-Identifier: GPL-3.0-only */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <wlr/backend.h>
#include <wlr/types/wlr_output_layout.h>
#include <wlr/types/wlr_scene.h>

#include "server.h"

struct output {
	struct compositor *server;
	struct wlr_output *device;
	struct wlr_scene_output *scene;
	struct wlr_box usable;
	struct wl_listener frame, request_state, destroy;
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
	} else {
		fputs("tauway: Output rejected the requested mode\n", stderr);
	}
}

static void destroy(struct wl_listener *listener, void *data) {
	(void)data;
	struct output *output = wl_container_of(listener, output, destroy);
	wl_list_remove(&output->frame.link);
	wl_list_remove(&output->request_state.link);
	wl_list_remove(&output->destroy.link);
	struct compositor *server = output->server;
	output->device->data = NULL;
	if (--server->outputs == 0 && server->exit_on_last_output) {
		wl_display_terminate(server->display);
	}
	free(output);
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
	output->frame.notify = frame;
	output->request_state.notify = request_state;
	output->destroy.notify = destroy;
	wl_signal_add(&device->events.frame, &output->frame);
	wl_signal_add(&device->events.request_state, &output->request_state);
	wl_signal_add(&device->events.destroy, &output->destroy);
	server->outputs++;
	workspace_output_enter(server, device);
	arrange_layers(server);
	return;

fail:
	fprintf(stderr, "tauway: Could not configure output %s\n", device->name);
	free(output);
}

void setup_outputs(struct compositor *server) {
	server->new_output.notify = new_output;
	wl_signal_add(&server->backend->events.new_output, &server->new_output);
}
