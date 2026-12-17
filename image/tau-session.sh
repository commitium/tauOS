#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
set -eu

die() {
    printf 'tau-session: %s\n' "$*" >&2
    exit 1
}

[ "$(id -u)" -ne 0 ] || die 'Sign in as a regular user to start a session'
[ "$#" -eq 1 ] || die 'Usage: tau-session --vm | --nested | --drm'
case "$1" in
    --vm)
        [ -z "${DISPLAY:-}${WAYLAND_DISPLAY:-}${WAYLAND_SOCKET:-}" ] ||
            die 'Use --nested from an existing graphical session'
        command -v xauth >/dev/null || die 'The VM framebuffer session needs xauth'
        export WLR_RENDERER=pixman
        exec startx /usr/local/bin/tau-session --nested -- -nolisten tcp
        ;;
    --nested|--drm) ;;
    *) die 'Usage: tau-session --vm | --nested | --drm' ;;
esac

if [ -z "${DBUS_SESSION_BUS_ADDRESS:-}" ]; then
    exec dbus-run-session -- /bin/sh "$0" "$@"
fi
command -v foot >/dev/null || die 'The foot Wayland terminal is required'
if [ -z "${TAU_SHELL+x}" ]; then
    TAU_SHELL=0
    if command -v taupanel >/dev/null && command -v taushell >/dev/null; then
        TAU_SHELL=1
    fi
fi
case "$TAU_SHELL" in
    0) ;;
    1)
        command -v taupanel >/dev/null && command -v taushell >/dev/null ||
            die 'The tauShell session needs taupanel and taushell'
        ;;
    *) die 'TAU_SHELL must be 0 or 1' ;;
esac

state=$(mktemp -d "${TMPDIR:-/tmp}/tau-session.XXXXXXXX")
compositor=
desktop=
cleanup() {
    trap - EXIT HUP INT TERM
    if [ -n "$desktop" ]; then
        kill "$desktop" 2>/dev/null || :
        wait "$desktop" 2>/dev/null || :
    fi
    if [ -n "$compositor" ]; then
        kill "$compositor" 2>/dev/null || :
        wait "$compositor" 2>/dev/null || :
    fi
    rm -f "$state/ready"
    rmdir "$state"
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM

if [ -z "${XDG_RUNTIME_DIR:-}" ]; then
    XDG_RUNTIME_DIR=$state
fi
case "$XDG_RUNTIME_DIR" in
    /*) ;;
    *) die 'XDG_RUNTIME_DIR must be absolute' ;;
esac
# GNU stat uses -c. FreeBSD stat uses -f. Both must report the owner and mode 700.
runtime_owner=$(stat -c '%u:%a' "$XDG_RUNTIME_DIR" 2>/dev/null ||
    stat -f '%u:%Lp' "$XDG_RUNTIME_DIR" 2>/dev/null || true)
[ -d "$XDG_RUNTIME_DIR" ] && [ "$runtime_owner" = "$(id -u):700" ] ||
    die 'XDG_RUNTIME_DIR must be a private directory owned by the session user'
export XDG_RUNTIME_DIR XDG_SESSION_TYPE=wayland XDG_CURRENT_DESKTOP=tauOS
export MOZ_ENABLE_WAYLAND=1

tauway "$1" > "$state/ready" &
compositor=$!
tries=0
while :; do
    WAYLAND_DISPLAY=$(sed -n 's/^WAYLAND_DISPLAY=//p' "$state/ready")
    if [ -n "$WAYLAND_DISPLAY" ] && [ -S "$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY" ]; then
        break
    fi
    kill -0 "$compositor" 2>/dev/null || die 'The compositor exited during startup'
    [ "$tries" -lt 15 ] || die 'Timed out waiting for the compositor'
    sleep 1
    tries=$((tries + 1))
done
# Settings sends SIGHUP here to reload keyboard and pointer settings.
export WAYLAND_DISPLAY TAUWAY_PID=$compositor
unset DISPLAY WAYLAND_SOCKET
status=0
if [ "${TAU_SHELL:-0}" = 1 ]; then
    taupanel &
    desktop=$!
    wait "$desktop" || status=$?
    desktop=
else
    foot &
    desktop=$!
    wait "$compositor" || status=$?
    compositor=
fi
exit "$status"
