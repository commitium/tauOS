#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
set -eu

# Run in the image root so cache entries use installed paths.
export PATH=/sbin:/bin:/usr/sbin:/usr/bin:/usr/local/sbin:/usr/local/bin
# The boot-time ldconfig service has not run in the staging root.
export LD_LIBRARY_PATH=/usr/local/lib
gdk-pixbuf-query-loaders --update-cache
update-mime-database /usr/local/share/mime
update-desktop-database /usr/local/share/applications
test -s /usr/local/share/mime/mime.cache
gdk-pixbuf-csource /usr/local/share/icons/AdwaitaLegacy/16x16/status/image-missing.png >/dev/null
# tauShell's panel uses symbolic SVG icons from Adwaita.
gtk-update-icon-cache -f /usr/local/share/icons/Adwaita
symbolic=$(find /usr/local/share/icons/Adwaita -name 'system-shutdown-symbolic.svg' | head -1)
test -n "$symbolic"
gdk-pixbuf-csource "$symbolic" >/dev/null
