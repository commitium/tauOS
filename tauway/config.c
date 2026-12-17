/* SPDX-License-Identifier: GPL-3.0-only */
#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"

void input_config_defaults(struct input_config *config) {
	*config = (struct input_config){
		.repeat_rate = 25,
		.repeat_delay = 600,
		.tap_to_click = true,
	};
}

static char *trim(char *text) {
	while (isspace((unsigned char)*text)) {
		text++;
	}
	char *end = text + strlen(text);
	while (end > text && isspace((unsigned char)end[-1])) {
		*--end = '\0';
	}
	return text;
}

static bool parse_bool(const char *value, bool *out) {
	if (strcmp(value, "true") == 0 || strcmp(value, "1") == 0) {
		*out = true;
	} else if (strcmp(value, "false") == 0 || strcmp(value, "0") == 0) {
		*out = false;
	} else {
		return false;
	}
	return true;
}

static bool parse_int(const char *value, int minimum, int maximum, int *out) {
	char *end;
	errno = 0;
	long number = strtol(value, &end, 10);
	if (errno != 0 || end == value || *end != '\0' || number < minimum || number > maximum) {
		return false;
	}
	*out = (int)number;
	return true;
}

static bool parse_double(const char *value, double minimum, double maximum, double *out) {
	char *end;
	errno = 0;
	double number = strtod(value, &end);
	if (errno != 0 || end == value || *end != '\0' || number < minimum || number > maximum) {
		return false;
	}
	*out = number;
	return true;
}

// XKB names are short identifiers; reject anything that could not be one.
static bool copy_name(char *out, size_t size, const char *value) {
	size_t length = strlen(value);
	if (length >= size) {
		return false;
	}
	for (const char *c = value; *c != '\0'; c++) {
		if (!isalnum((unsigned char)*c) && strchr("_-,:()+", *c) == NULL) {
			return false;
		}
	}
	memcpy(out, value, length + 1);
	return true;
}

static bool apply_entry(struct input_config *config, const char *section, const char *key,
		const char *value) {
	if (strcmp(section, "Keyboard") == 0) {
		if (strcmp(key, "layout") == 0) {
			return copy_name(config->layout, sizeof(config->layout), value);
		} else if (strcmp(key, "variant") == 0) {
			return copy_name(config->variant, sizeof(config->variant), value);
		} else if (strcmp(key, "options") == 0) {
			return copy_name(config->options, sizeof(config->options), value);
		} else if (strcmp(key, "repeat-rate") == 0) {
			return parse_int(value, 1, 100, &config->repeat_rate);
		} else if (strcmp(key, "repeat-delay") == 0) {
			return parse_int(value, 100, 2000, &config->repeat_delay);
		}
	} else if (strcmp(section, "Pointer") == 0) {
		if (strcmp(key, "natural-scroll") == 0) {
			return parse_bool(value, &config->natural_scroll);
		} else if (strcmp(key, "tap-to-click") == 0) {
			return parse_bool(value, &config->tap_to_click);
		} else if (strcmp(key, "speed") == 0) {
			return parse_double(value, -1.0, 1.0, &config->pointer_speed);
		}
	}
	return true; // Unknown keys are left for newer releases.
}

char *input_config_path(void) {
	const char *base = getenv("XDG_CONFIG_HOME");
	const char *suffix = "/tauos/input.ini";
	const char *home_suffix = "/.config/tauos/input.ini";
	if (base == NULL || base[0] != '/') {
		base = getenv("HOME");
		if (base == NULL || base[0] != '/') {
			return NULL;
		}
		suffix = home_suffix;
	}
	size_t length = strlen(base) + strlen(suffix) + 1;
	char *path = malloc(length);
	if (path != NULL) {
		snprintf(path, length, "%s%s", base, suffix);
	}
	return path;
}

bool load_input_config(const char *path, struct input_config *config) {
	input_config_defaults(config);
	if (path == NULL) {
		return true;
	}
	FILE *file = fopen(path, "r");
	if (file == NULL) {
		return errno == ENOENT;
	}
	char line[512], section[32] = "";
	bool ok = true;
	unsigned number = 0;
	while (fgets(line, sizeof(line), file) != NULL) {
		number++;
		char *text = trim(line);
		if (*text == '\0' || *text == '#' || *text == ';') {
			continue;
		}
		if (*text == '[') {
			char *end = strchr(text, ']');
			size_t length = end == NULL ? 0 : (size_t)(end - text - 1);
			if (end == NULL || length >= sizeof(section)) {
				fprintf(stderr, "tauway: %s:%u: Invalid section\n", path, number);
				ok = false;
				section[0] = '\0';
				continue;
			}
			memcpy(section, text + 1, length);
			section[length] = '\0';
			continue;
		}
		char *equals = strchr(text, '=');
		if (equals == NULL) {
			fprintf(stderr, "tauway: %s:%u: Expected key=value\n", path, number);
			ok = false;
			continue;
		}
		*equals = '\0';
		const char *key = trim(text), *value = trim(equals + 1);
		if (!apply_entry(config, section, key, value)) {
			fprintf(stderr, "tauway: %s:%u: Ignored invalid %s value\n", path, number, key);
			ok = false;
		}
	}
	fclose(file);
	return ok;
}
