#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# tauWay reads input.ini at startup and reloads it on SIGHUP.
set -eu

compositor=$1
work=$(mktemp -d)
server=
cleanup() {
    status=$?
    if [ -n "$server" ]; then
        kill "$server" 2>/dev/null || :
        wait "$server" 2>/dev/null || :
    fi
    [ "$status" -eq 0 ] || cat "$work/server.log" >&2
    rm -rf "$work"
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM

export XDG_RUNTIME_DIR="$work/runtime" XDG_CONFIG_HOME="$work/config"
mkdir -m 700 "$XDG_RUNTIME_DIR"
mkdir -p "$XDG_CONFIG_HOME/tauos"
settings="$XDG_CONFIG_HOME/tauos/input.ini"
printf '[Keyboard]\nlayout=nl\nrepeat-rate=30\n' >"$settings"

await_log() {
    attempts=0
    until grep -Fq -- "$1" "$work/server.log"; do
        kill -0 "$server" 2>/dev/null
        [ "$attempts" -lt 16 ]
        sleep 0.5
        attempts=$((attempts + 1))
    done
}

"$compositor" --headless >"$work/ready" 2>"$work/server.log" &
server=$!
attempts=0
until [ -s "$work/ready" ]; do
    kill -0 "$server" 2>/dev/null
    [ "$attempts" -lt 16 ]
    sleep 0.5
    attempts=$((attempts + 1))
done

# A valid change applies, including natural scrolling.
printf '[Keyboard]\nlayout=de\n[Pointer]\nnatural-scroll=true\nspeed=0.5\n' >"$settings"
kill -HUP "$server"
await_log 'Applied input settings: layout=de natural-scroll=true'

# An unknown layout keeps the working keymap, and bad values are reported but not fatal.
printf '[Keyboard]\nlayout=zz-not-a-layout\nrepeat-rate=fast\n' >"$settings"
kill -HUP "$server"
await_log 'Keyboard layout "zz-not-a-layout" is unavailable; keeping the current layout'
await_log 'Ignored invalid repeat-rate value'
await_log 'Applied input settings: layout=de natural-scroll=false'

# Characters outside XKB names are rejected before they reach libxkbcommon.
printf '[Keyboard]\nlayout=us;rm\n' >"$settings"
kill -HUP "$server"
await_log 'Ignored invalid layout value'
kill -0 "$server"

kill -TERM "$server"
wait "$server"
server=
[ ! -S "$XDG_RUNTIME_DIR/wayland-0" ]
