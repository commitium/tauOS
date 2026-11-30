#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
set -eu

compositor=$1
client=$2
version=$3
mode=${4:---headless}
runtime=$(mktemp -d "${TMPDIR:-/tmp}/tauway-test.XXXXXXXX")
pid=
cleanup() {
    status=$?
    if [ -n "$pid" ]; then
        kill "$pid" 2>/dev/null || :
        wait "$pid" 2>/dev/null || :
    fi
    if [ "$status" -ne 0 ] && [ -f "$runtime/server.log" ]; then
        cat "$runtime/server.log" >&2
    fi
    rm -f "$runtime/ready" "$runtime/server.log" "$runtime/wayland-0" "$runtime/wayland-0.lock"
    rmdir "$runtime"
}
trap cleanup EXIT

unset WAYLAND_SOCKET
export XDG_RUNTIME_DIR="$runtime"
if [ "$("$compositor" --version)" != "tauWay $version" ]; then
    echo "tauway --version did not report the project version" >&2
    exit 1
fi
if "$compositor" --unknown >"$runtime/ready" 2>"$runtime/server.log"; then
    echo "tauway accepted an unknown option" >&2
    exit 1
fi
if [ "$mode" = --headless ] &&
    env -u XDG_RUNTIME_DIR "$compositor" --headless >"$runtime/ready" 2>"$runtime/server.log"; then
    echo "tauway started without XDG_RUNTIME_DIR" >&2
    exit 1
fi

"$compositor" "$mode" >"$runtime/ready" 2>"$runtime/server.log" &
pid=$!
export WAYLAND_DISPLAY=wayland-0
attempt=0
until grep -qx "WAYLAND_DISPLAY=$WAYLAND_DISPLAY" "$runtime/ready"; do
    if ! kill -0 "$pid" 2>/dev/null || [ "$attempt" -ge 5 ]; then
        echo "tauway exited or did not announce its socket" >&2
        exit 1
    fi
    sleep 1
    attempt=$((attempt + 1))
done

"$client"
"$client"
kill -TERM "$pid"
wait "$pid"
pid=
test ! -S "$runtime/$WAYLAND_DISPLAY"
