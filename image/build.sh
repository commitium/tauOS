#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
set -eu
export LC_ALL=C

die() {
    printf 'tauOS image: %s\n' "$*" >&2
    exit 1
}

[ "$#" -eq 3 ] || die 'Usage: sh image/build.sh BUILD_DIRECTORY OUTPUT.vhd DISTFILES_DIRECTORY'
[ "$(uname -s):$(uname -m)" = FreeBSD:amd64 ] || die 'Build the image on FreeBSD amd64'
[ "$(id -u)" -eq 0 ] || die 'Image assembly needs root for file ownership and package installation'
pkg -N >/dev/null || die 'Install FreeBSD pkg on the build host'

image_dir=$(cd "$(dirname "$0")" && pwd -P)
build=$(realpath "$1")
out_dir=$(cd "$(dirname "$2")" && pwd -P)
output="$out_dir/$(basename "$2")"
distfiles=$(realpath "$3")
[ -d "$distfiles" ] || die 'DISTFILES_DIRECTORY must be an existing directory'
case "$output" in
    *.vhd) ;;
    *) die 'The output filename must end in .vhd' ;;
esac
[ ! -e "$output" ] && [ ! -L "$output" ] || die "Output already exists: $output"
[ -x "$build/tauway" ] && [ -x "$build/tests/headless-client" ] &&
    [ -f "$build/tauos-os-release" ] && [ -f "$build/tauway-check" ] ||
    die 'Build tauWay with Meson before assembling the image'
version=$(sed -n 's/^VERSION_ID="\([0-9][0-9a-z.-]*\)"$/\1/p' "$build/tauos-os-release")
[ -x "$build/taupanel" ] && [ -x "$build/taushell" ] ||
    die 'Install gtk3 and gtk-layer-shell and rebuild the desktop with Meson'
case "$version" in
    ''|*[!0-9a-z.-]*) die 'Could not read the tauOS version' ;;
esac
# FreeBSD pkg sorts alphabetic suffixes. Keep development builds before beta.
pkg_version=$(printf '%s\n' "$version" | sed -e 's/-dev\./.a/' -e 's/-beta\./.b/' -e 's/-rc\./.rc/')

while read -r expected archive; do
    [ -f "$distfiles/$archive" ] || die "Missing FreeBSD archive: $distfiles/$archive"
    [ "$(sha256 -q "$distfiles/$archive")" = "$expected" ] ||
        die "FreeBSD archive checksum mismatch: $archive"
done < "$image_dir/freebsd-15.1-amd64.sha256"

work=$(mktemp -d "$out_dir/.tauos-image.XXXXXXXX")
root="$work/root"
mounted=no
cleanup() {
    status=$?
    if [ "$mounted" = yes ]; then
        umount "$root/dev" || die "Unmount $root/dev before removing $work"
    fi
    # The work directory is created above and is the only tree removed here.
    chflags -R noschg,nouchg "$work" && rm -rf "$work"
    exit "$status"
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM

printf 'Extracting FreeBSD base and kernel\n'
mkdir "$root"
tar -xpf "$distfiles/base.txz" -C "$root"
tar -xpf "$distfiles/kernel.txz" -C "$root"

printf 'Installing runtime packages\n'
mount -t devfs devfs "$root/dev"
mounted=yes
pkg -r "$root" -o PKG_CACHEDIR=/var/cache/pkg install -y -r FreeBSD-ports \
    pkg bash coreutils wlroots020 firefox foot ca_root_nss dejavu dbus gtk3 gtk-layer-shell doas \
    adwaita-icon-theme librsvg2-rust libinput xdg-utils xorg-server xinit xauth xf86-video-scfb xf86-input-libinput

printf 'Packaging tauWay %s\n' "$version"
package_root="$work/tauway"
mkdir "$package_root"
install -d -m 0755 "$package_root/usr/local/bin" "$package_root/usr/local/libexec/tauway"
install -m 0555 "$build/tauway" "$package_root/usr/local/bin/tauway"
install -m 0555 "$build/taupanel" "$build/taushell" "$package_root/usr/local/bin/"
install -m 0555 "$image_dir/../tap/tap.sh" "$package_root/usr/local/bin/tap"
install -m 0555 "$build/tauway-check" "$package_root/usr/local/bin/tauway-check"
install -m 0444 "$image_dir/../tests/headless.sh" "$package_root/usr/local/libexec/tauway/headless.sh"
install -m 0555 "$build/tests/headless-client" "$package_root/usr/local/libexec/tauway/headless-client"
install -m 0555 "$image_dir/tau-session.sh" "$package_root/usr/local/bin/tau-session"
install -m 0555 "$image_dir/tau-firefox.sh" "$package_root/usr/local/bin/tau-firefox"
install -d -m 0755 "$package_root/usr/local/share/applications"
install -m 0444 "$image_dir/tau-firefox.desktop" "$package_root/usr/local/share/applications/"
cat > "$work/plist" <<'EOF'
bin/tauway
bin/taupanel
bin/taushell
bin/tap
bin/tauway-check
bin/tau-session
bin/tau-firefox
libexec/tauway/headless.sh
libexec/tauway/headless-client
share/applications/tau-firefox.desktop
EOF
{
    cat <<EOF
name: tauway
version: "$pkg_version"
origin: x11-wm/tauway
comment: tauOS Wayland compositor
desc: Wayland compositor, session launcher, and frame check for tauOS.
www: "https://github.com/commitium/tauOS"
maintainer: "https://github.com/commitium/tauOS/issues"
prefix: /usr/local
licenselogic: single
licenses: ["GPLv3"]
annotations: { tauos_release: "$version" }
deps: {
EOF
    for package in wlroots020 wayland pixman libxkbcommon libinput dbus foot firefox gtk3 gtk-layer-shell \
            adwaita-icon-theme librsvg2-rust pkg; do
        entry=$(pkg -r "$root" query '%o %v' "$package")
        [ -n "$entry" ] || die "Missing installed dependency: $package"
        printf '  %s: { origin: "%s", version: "%s" },\n' \
            "$package" "${entry% *}" "${entry##* }"
    done
    printf '}\n'
} > "$work/+MANIFEST"
pkg create -m "$work" -r "$package_root" -p "$work/plist" -o "$work"
pkg -r "$root" add "$work/tauway-$pkg_version.pkg"

printf 'Generating desktop caches\n'
chroot "$root" /bin/sh -s < "$image_dir/desktop-caches.sh"
umount "$root/dev"
mounted=no

printf 'Configuring the development console\n'
rm -f "$root/etc/os-release"
install -m 0644 "$build/tauos-os-release" "$root/etc/os-release"
cat > "$root/etc/fstab" <<'EOF'
/dev/gpt/tauos-root  /  ufs  rw  1  1
EOF
cat > "$root/etc/rc.conf" <<'EOF'
hostname="tauos"
ifconfig_DEFAULT="DHCP"
sshd_enable="NO"
dbus_enable="YES"
EOF
install -d -m 0755 "$root/etc/xdg"
install -m 0644 "$image_dir/mimeapps.list" "$root/etc/xdg/mimeapps.list"
install -d -m 0755 "$root/usr/local/etc/X11/xorg.conf.d"
install -m 0644 "$image_dir/scfb.conf" "$root/usr/local/etc/X11/xorg.conf.d/50-tau-vm.conf"
pw -R "$root" useradd tau -m -s /bin/sh -w no
install -o root -g wheel -m 0600 "$image_dir/doas.conf" "$root/usr/local/etc/doas.conf"
pw -R "$root" lock root
# Offer a local, unprivileged console for the development VM.
printf '\ntauos-console:al=tau:tc=Pc:\n' >> "$root/etc/gettytab"
sed -i '' '/^ttyv0[[:space:]]/s/getty Pc/getty tauos-console/' "$root/etc/ttys"
sed -n 's/^PRETTY_NAME="\(.*\)"$/\1/p' "$build/tauos-os-release" > "$root/etc/motd.template"
printf '\nRun tau-session --vm from a UEFI VM console. Run tauway-check for a headless test.\n' >> "$root/etc/motd.template"

printf 'Creating the virtual disk\n'
mkdir -p "$work/esp/EFI/BOOT"
install -m 0644 "$root/boot/loader.efi" "$work/esp/EFI/BOOT/BOOTX64.EFI"
install -m 0644 "$root/boot/pmbr" "$root/boot/gptboot" "$work/"
makefs -t msdos -o fat_type=16 -s 32m "$work/efi.fs" "$work/esp"
makefs -t ffs -B little -D -o version=2 -o softupdates=1 -s 8g "$work/root.fs" "$root"
# Reclaim the extracted tree before writing another copy of the filesystem.
chflags -R noschg,nouchg "$root"
rm -rf "$root"
mkimg -s gpt -f vhd -b "$work/pmbr" \
    -p "freebsd-boot:=$work/gptboot" -p "efi:=$work/efi.fs" \
    -p "freebsd-ufs/tauos-root:=$work/root.fs" -o "$work/tauos.vhd"
ln -h "$work/tauos.vhd" "$output"
printf 'Built %s\n' "$output"
