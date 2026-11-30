#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
if [ "$(id -u)" -eq 0 ] || [ -z "${WAYLAND_DISPLAY:-}${WAYLAND_SOCKET:-}" ]; then
    printf 'tau-firefox: Start Firefox from an unprivileged Wayland session\n' >&2
    exit 1
fi
export MOZ_ENABLE_WAYLAND=1 GDK_BACKEND=wayland
exec firefox "$@"
