#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
set -eu

compositor=$1
launcher=$2
xdotool=$3
dbus=$4
gtk_data=$5
backend=$6
work=$(mktemp -d)
server=
shell=
cleanup() {
    status=$?
    for pid in "$shell" "$server"; do
        if [ -n "$pid" ]; then
            kill "$pid" 2>/dev/null || :
            wait "$pid" 2>/dev/null || :
        fi
    done
    if [ "$status" -ne 0 ]; then
        cat "$work/server.log" "$work/launcher.log" >&2
    fi
    rm -rf "$work"
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM
export XDG_RUNTIME_DIR="$work/runtime" XDG_DATA_HOME="$work/data"
export XDG_DATA_DIRS="$work/data" XDG_CONFIG_HOME="$work/config" XDG_CURRENT_DESKTOP=tauOS
export LAUNCH_RESULT="$work/launched"
mkdir -m 700 "$XDG_RUNTIME_DIR"
mkdir -p "$XDG_DATA_HOME/applications" "$XDG_CONFIG_HOME"
for data in glib-2.0 glycin-loaders icons mime; do
    if [ -d "$gtk_data/$data" ]; then
        ln -s "$gtk_data/$data" "$XDG_DATA_HOME/$data"
    fi
done
cat >"$work/application.sh" <<'EOF'
printf '%s\n' "$1" >"$LAUNCH_RESULT"
EOF
cat >"$XDG_DATA_HOME/applications/hidden.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=A Hidden Fixture
Exec=/bin/sh $work/application.sh hidden
NoDisplay=true
EOF
cat >"$XDG_DATA_HOME/applications/visible.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=Visible Fixture
Exec=/bin/sh $work/application.sh visible
EOF

wait_for_file() {
    attempt=0
    until [ -s "$1" ]; do
        [ "$attempt" -lt 8 ] || return 1
        sleep 1
        attempt=$((attempt + 1))
    done
}

"$compositor" "$backend" >"$work/ready" 2>"$work/server.log" &
server=$!
wait_for_file "$work/ready"
export WAYLAND_DISPLAY=$(sed -n 's/^WAYLAND_DISPLAY=//p' "$work/ready")
WAYLAND_DEBUG=1 "$dbus" -- "$launcher" >"$work/launcher.log" 2>&1 &
shell=$!
attempt=0
until grep -q 'xdg_surface.*ack_configure' "$work/launcher.log"; do
    kill -0 "$shell" 2>/dev/null || exit 1
    [ "$attempt" -lt 8 ] || exit 1
    sleep 1
    attempt=$((attempt + 1))
done

# Focus the nested output and activate the selected application using the keyboard.
output=$("$xdotool" search --onlyvisible --maxdepth 1 --name '.*' | tail -1)
[ -n "$output" ]
"$xdotool" windowfocus --sync "$output"
"$xdotool" key Return
wait_for_file "$LAUNCH_RESULT"
result=$(cat "$LAUNCH_RESULT")
[ "$result" = visible ] || { printf 'Unexpected desktop entry launched: %s\n' "$result" >&2; exit 1; }
