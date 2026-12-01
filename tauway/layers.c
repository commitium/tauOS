/* SPDX-License-Identifier: GPL-3.0-only */
#include <stdlib.h>
#include <wlr/types/wlr_layer_shell_v1.h>
#include <wlr/types/wlr_output_layout.h>
#include <wlr/types/wlr_scene.h>

#include "server.h"

struct layer_surface {
	struct compositor *server;
	struct wlr_layer_surface_v1 *surface;
	struct wlr_scene_layer_surface_v1 *scene;
	struct wl_list link;
	struct wl_listener commit, map, unmap, destroy, output_destroy, new_popup;
};

static void arrange_output(struct compositor *server, struct wlr_output *output) {
	struct wlr_box full;
	wlr_output_layout_get_box(server->layout, output, &full);
	struct wlr_box usable = full;
	// Reserve space from topmost layer to bottommost before placing other surfaces.
	for (int exclusive = 1; exclusive >= 0; exclusive--) {
		for (int level = DESKTOP_LAYER_COUNT - 1; level >= 0; level--) {
			struct layer_surface *layer;
			wl_list_for_each(layer, &server->layer_surfaces, link) {
				struct wlr_layer_surface_v1 *surface = layer->surface;
				if (surface->output != output || !surface->initialized ||
						surface->current.layer != (unsigned)level ||
						(surface->current.exclusive_zone > 0) != exclusive) {
					continue;
				}
				wlr_scene_layer_surface_v1_configure(layer->scene, &full, &usable);
			}
		}
	}
	set_usable_output_area(output, &usable);
}

void arrange_layers(struct compositor *server) {
	struct wlr_output_layout_output *entry;
	wl_list_for_each(entry, &server->layout->outputs, link) {
		arrange_output(server, entry->output);
	}
	update_window_sizes(server);
}

static void arrange_layers_idle(void *data) {
	struct compositor *server = data;
	server->layer_arrange_idle = NULL;
	arrange_layers(server);
}

static void queue_layer_arrange(struct compositor *server) {
	if (server->layer_arrange_idle == NULL) {
		struct wl_event_loop *loop = wl_display_get_event_loop(server->display);
		server->layer_arrange_idle = wl_event_loop_add_idle(loop, arrange_layers_idle, server);
		if (server->layer_arrange_idle == NULL) {
			arrange_layers(server);
		}
	}
}

static void handle_layout_change(struct wl_listener *listener, void *event) {
	(void)event;
	struct compositor *server = wl_container_of(listener, server, layout_change);
	arrange_layers(server);
}

static void handle_commit(struct wl_listener *listener, void *event) {
	(void)event;
	struct layer_surface *layer = wl_container_of(listener, layer, commit);
	struct wlr_layer_surface_v1 *surface = layer->surface;
	if (surface->initial_commit || surface->current.committed) {
		struct wlr_scene_tree *parent = layer->server->desktop_layers[surface->current.layer];
		if (layer->scene->tree->node.parent != parent) {
			wlr_scene_node_reparent(&layer->scene->tree->node, parent);
		}
		queue_layer_arrange(layer->server);
	}
}

static void handle_map(struct wl_listener *listener, void *event) {
	(void)event;
	struct layer_surface *layer = wl_container_of(listener, layer, map);
	queue_layer_arrange(layer->server);
}

static void handle_unmap(struct wl_listener *listener, void *event) {
	(void)event;
	struct layer_surface *layer = wl_container_of(listener, layer, unmap);
	queue_layer_arrange(layer->server);
}

static void handle_destroy(struct wl_listener *listener, void *event) {
	(void)event;
	struct layer_surface *layer = wl_container_of(listener, layer, destroy);
	wl_list_remove(&layer->link);
	wl_list_remove(&layer->commit.link);
	wl_list_remove(&layer->map.link);
	wl_list_remove(&layer->unmap.link);
	wl_list_remove(&layer->destroy.link);
	wl_list_remove(&layer->output_destroy.link);
	wl_list_remove(&layer->new_popup.link);
	free(layer);
}

static void handle_output_destroy(struct wl_listener *listener, void *event) {
	(void)event;
	struct layer_surface *layer = wl_container_of(listener, layer, output_destroy);
	layer->surface->output = NULL;
	wlr_layer_surface_v1_destroy(layer->surface);
}

static void handle_popup(struct wl_listener *listener, void *event) {
	struct layer_surface *layer = wl_container_of(listener, layer, new_popup);
	add_popup(event, layer->scene->tree);
}

static void handle_new_surface(struct wl_listener *listener, void *event) {
	struct compositor *server = wl_container_of(listener, server, new_layer_surface);
	struct wlr_layer_surface_v1 *surface = event;
	if (surface->output == NULL) {
		surface->output = wlr_output_layout_get_center_output(server->layout);
	}
	if (surface->output == NULL || wlr_output_layout_get(server->layout, surface->output) == NULL) {
		wlr_layer_surface_v1_destroy(surface);
		return;
	}

	struct layer_surface *layer = calloc(1, sizeof(*layer));
	if (layer == NULL) {
		wl_resource_post_no_memory(surface->resource);
		return;
	}
	layer->server = server;
	layer->surface = surface;
	layer->scene = wlr_scene_layer_surface_v1_create(server->desktop_layers[surface->pending.layer], surface);
	if (layer->scene == NULL) {
		wl_resource_post_no_memory(surface->resource);
		free(layer);
		return;
	}

	wl_list_insert(server->layer_surfaces.prev, &layer->link);
	layer->commit.notify = handle_commit;
	wl_signal_add(&surface->surface->events.commit, &layer->commit);
	layer->map.notify = handle_map;
	wl_signal_add(&surface->surface->events.map, &layer->map);
	layer->unmap.notify = handle_unmap;
	wl_signal_add(&surface->surface->events.unmap, &layer->unmap);
	layer->destroy.notify = handle_destroy;
	wl_signal_add(&surface->events.destroy, &layer->destroy);
	layer->output_destroy.notify = handle_output_destroy;
	wl_signal_add(&surface->output->events.destroy, &layer->output_destroy);
	layer->new_popup.notify = handle_popup;
	wl_signal_add(&surface->events.new_popup, &layer->new_popup);
}

bool setup_layers(struct compositor *server) {
	struct wlr_scene_tree *root = &server->scene->tree;
	for (int level = 0; level < DESKTOP_LAYER_COUNT; level++) {
		if (level == ZWLR_LAYER_SHELL_V1_LAYER_TOP) {
			server->application_layer = wlr_scene_tree_create(root);
			if (server->application_layer == NULL) {
				return false;
			}
		}
		if (level == ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY) {
			server->fullscreen_layer = wlr_scene_tree_create(root);
			if (server->fullscreen_layer == NULL) {
				return false;
			}
		}
		server->desktop_layers[level] = wlr_scene_tree_create(root);
		if (server->desktop_layers[level] == NULL) {
			return false;
		}
	}
	struct wlr_layer_shell_v1 *shell = wlr_layer_shell_v1_create(server->display, 5);
	if (shell == NULL) {
		return false;
	}
	server->new_layer_surface.notify = handle_new_surface;
	wl_signal_add(&shell->events.new_surface, &server->new_layer_surface);
	server->layout_change.notify = handle_layout_change;
	wl_signal_add(&server->layout->events.change, &server->layout_change);
	return true;
}

void finish_layers(struct compositor *server) {
	if (server->layer_arrange_idle != NULL) {
		wl_event_source_remove(server->layer_arrange_idle);
	}
	wl_list_remove(&server->new_layer_surface.link);
	wl_list_remove(&server->layout_change.link);
}
