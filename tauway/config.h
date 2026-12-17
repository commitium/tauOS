/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef TAUWAY_CONFIG_H
#define TAUWAY_CONFIG_H

#include <stdbool.h>

// Per-user input settings from $XDG_CONFIG_HOME/tauos/input.ini.
struct input_config {
	char layout[64], variant[64], options[128];
	int repeat_rate, repeat_delay;
	bool natural_scroll, tap_to_click;
	double pointer_speed;
};

void input_config_defaults(struct input_config *config);
char *input_config_path(void);
// Returns false when the file is unreadable or has invalid entries. Valid entries still apply.
bool load_input_config(const char *path, struct input_config *config);

#endif
