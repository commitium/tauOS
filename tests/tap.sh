#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
set -eu

tap=$1
work=$(mktemp -d)
trap 'rm -f "$work/pkg"; rmdir "$work"' EXIT
cat >"$work/pkg" <<'EOF'
#!/bin/sh
printf '%s\n' "$*"
exit "${PKG_STATUS:-0}"
EOF
chmod +x "$work/pkg"
export PATH="$work:$PATH"

expect() {
    expected=$1
    shift
    actual=$(sh "$tap" "$@")
    [ "$actual" = "$expected" ] || {
        printf 'Expected %s, got %s\n' "$expected" "$actual" >&2
        exit 1
    }
}

expect 'install -g neovim' neovim
expect 'delete -g neovim' -r neovim
expect 'install -g firefox' ffox
expect 'delete -n -g firefox' -r -n ffox
for invalid in '-y' '--' 'fire*' './firefox.pkg' 'www/firefox' 'foo bar'; do
    status=0
    output=$(sh "$tap" "$invalid" 2>/dev/null) || status=$?
    [ "$status" = 2 ] && [ -z "$output" ]
done
status=0
PKG_STATUS=7 sh "$tap" neovim >/dev/null || status=$?
[ "$status" = 7 ]
