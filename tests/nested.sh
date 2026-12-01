#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
set -eu

backend=$1
parent=$2
shift 2
work=$(mktemp -d "${TMPDIR:-/tmp}/tauway-nested.XXXXXXXX")
server=
cleanup() {
    status=$?
    if [ -n "$server" ]; then
        kill "$server" 2>/dev/null || :
        wait "$server" 2>/dev/null || :
    fi
    if [ "$status" -ne 0 ]; then
        cat "$work/parent.log" >&2
    fi
    rm -f "$work/display" "$work/parent.log" "$work/wayland-0" "$work/wayland-0.lock"
    rmdir "$work"
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM
unset WAYLAND_DISPLAY WAYLAND_SOCKET
case "$backend" in
    wayland)
        XDG_RUNTIME_DIR="$work" "$parent" --headless >"$work/display" 2>"$work/parent.log" &
        ;;
    x11)
        "$parent" -displayfd 1 -screen 0 1280x900x24 -nolisten tcp >"$work/display" 2>"$work/parent.log" &
        ;;
    *) exit 1 ;;
esac
server=$!
attempt=0
until [ -s "$work/display" ]; do
    kill -0 "$server" 2>/dev/null || exit 1
    [ "$attempt" -lt 8 ] || exit 1
    sleep 1
    attempt=$((attempt + 1))
done
if [ "$backend" = wayland ]; then
    export WAYLAND_DISPLAY="$work/wayland-0"
else
    export DISPLAY=":$(cat "$work/display")"
fi
export WLR_RENDERER=pixman
sh "$@" --nested
