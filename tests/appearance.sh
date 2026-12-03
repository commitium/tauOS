#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
set -eu

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
export XDG_CONFIG_HOME="$work"
GDK_BACKEND=x11 G_DEBUG=fatal-warnings "$2" -- "$1"
