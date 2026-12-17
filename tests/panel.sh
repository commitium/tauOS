#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
set -eu

panel=$1
session=$2
client=$3
xdotool=$4
backend=$5
work=$(mktemp -d)
desktop=
cleanup() {
    status=$?
    if [ -n "$desktop" ]; then
        kill "$desktop" 2>/dev/null || :
        wait "$desktop" 2>/dev/null || :
    fi
    if [ "$status" -ne 0 ]; then
        tail -100 "$work/session.log" >&2
    fi
    rm -rf "$work"
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM

export PATH="$(dirname "$panel"):$PATH"
export XDG_RUNTIME_DIR="$work/runtime" XDG_DATA_HOME="$work/data" XDG_CONFIG_HOME="$work/config"
mkdir -m 700 "$XDG_RUNTIME_DIR"
mkdir -p "$XDG_DATA_HOME/applications" "$XDG_CONFIG_HOME"
cat >"$XDG_DATA_HOME/applications/test.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=000 Panel Test
Exec=/usr/bin/touch $work/launched
EOF
unset DBUS_SESSION_BUS_ADDRESS
unset TAU_SHELL
WAYLAND_DEBUG=client sh "$session" "$backend" >"$work/session.log" 2>&1 &
desktop=$!

await_log() {
    attempts=0
    until grep -Eq -- "$1" "$work/session.log"; do
        kill -0 "$desktop" 2>/dev/null
        [ "$attempts" -lt 8 ]
        sleep 1
        attempts=$((attempts + 1))
    done
}

await_log 'zwlr_layer_surface_v1#[0-9]+\.set_exclusive_zone\([1-9][0-9]*\)'
await_log 'zwlr_layer_surface_v1#[0-9]+\.ack_configure\('
await_log 'wl_callback#[0-9]+\.done\('
output=$("$xdotool" search --onlyvisible --maxdepth 1 --name '.*' | tail -1)
[ -n "$output" ]
height=$("$xdotool" getwindowgeometry --shell "$output" | sed -n 's/^HEIGHT=//p')
width=$("$xdotool" getwindowgeometry --shell "$output" | sed -n 's/^WIDTH=//p')
zone=$(sed -En 's/.*zwlr_layer_surface_v1#[0-9]+\.set_exclusive_zone\(([1-9][0-9]*)\).*/\1/p' "$work/session.log" | tail -1)
[ "$zone" -gt 0 ] && [ "$zone" -lt "$height" ]

export WAYLAND_DISPLAY=wayland-0
"$client" "$((height - zone))"

"$xdotool" windowfocus --sync "$output"
"$xdotool" mousemove --window "$output" 45 "$((height - zone / 2))" click 1
await_log 'xdg_surface#[0-9]+\.ack_configure\('
await_log 'zwlr_foreign_toplevel_handle_v1#[0-9]+\.title\("Applications"\)'
await_log 'ext_workspace_handle_v1#[0-9]+\.name\("3"\)'
# Panel layout: Apps, Terminal, Web, then workspaces 1-3, then the running windows.
"$xdotool" mousemove --window "$output" 259 "$((height - zone / 2))" click 1
await_log 'ext_workspace_handle_v1#[0-9]+\.activate\('
"$xdotool" key Return
sleep 1
[ ! -f "$work/launched" ]
"$xdotool" key alt+F1 alt+shift+F3
"$xdotool" key alt+F1 Return
sleep 1
[ ! -f "$work/launched" ]
"$xdotool" mousemove --window "$output" 330 "$((height - zone / 2))" click 1
await_log 'zwlr_foreign_toplevel_handle_v1#[0-9]+\.activate\('
"$xdotool" key Return
attempts=0
until [ -f "$work/launched" ]; do
    [ "$attempts" -lt 8 ]
    sleep 1
    attempts=$((attempts + 1))
done

# The power button opens the session dialog with Log Out focused.
"$xdotool" mousemove --window "$output" "$((width - 25))" "$((height - zone / 2))" click 1
await_log 'zwlr_foreign_toplevel_handle_v1#[0-9]+\.title\("Power"\)'
sleep 1
"$xdotool" key Return
wait "$desktop"
desktop=
[ ! -S "$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY" ]
