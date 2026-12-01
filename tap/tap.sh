#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
set -eu
export LC_ALL=C

usage() {
    printf 'Usage: tap [-n] [-r] package\n'
    printf '  -n  Preview the pkg transaction\n'
    printf '  -r  Remove an installed package\n'
    printf 'Alias: ffox = firefox\n'
}

if [ "$#" -eq 1 ] && [ "$1" = --help ]; then
    usage
    exit 0
fi

operation=install
preview=no
while getopts ':nr' option; do
    case "$option" in
        n) preview=yes ;;
        r) operation=delete ;;
        *) usage >&2; exit 2 ;;
    esac
done
shift "$((OPTIND - 1))"
[ "$#" -eq 1 ] || { usage >&2; exit 2; }

case "$1" in
    ''|[!A-Za-z0-9]*|*[!A-Za-z0-9._+-]*)
        printf 'tap: Expected a package name\n' >&2
        exit 2
        ;;
    ffox) package=firefox ;;
    *) package=$1 ;;
esac

set -- "$operation" -g "$package"
if [ "$preview" = yes ]; then
    set -- "$operation" -n -g "$package"
fi
exec pkg "$@"
