# Amsterdam architecture

## System foundation

Use upstream FreeBSD on amd64. The development baseline is FreeBSD 15.1. Its scheduled support ends March 31, 2027, before Amsterdam's April 8 target, so select and revalidate a supported FreeBSD release before shipping. Preserve the kernel ABI, bootloader, base libraries, system services, and `pkg` integration. Install GNU utilities from packages and make their use opt-in for interactive and development workflows. Any change to base command resolution needs an audit of shell scripts, package scripts, and recovery commands. [FreeBSD release information](https://www.freebsd.org/releases/)

## Development image

The image assembles upstream FreeBSD base and kernel release archives into a fresh UFS root. The build installs FreeBSD packages for GNU Bash, GNU coreutils, Firefox, foot, and the compositor's runtime dependencies. GNU tools keep their packaged names, including `gls`. The image enables DHCP and D-Bus and ships CA certificates and DejaVu fonts. BIOS and UEFI loaders share a GPT disk. The image targets a local VM console and has no installer.

## Wayland compositor

tauWay uses wlroots 0.20 for headless, nested Wayland, nested X11, and DRM/KMS output. The headless mode uses a fixed virtual output and Pixman. The nested modes use the parent session for input and presentation. The DRM mode uses libinput and needs a kernel driver and an active seat. Pointer and keyboard focus follow mapped windows on a single seat, and clipboard and primary selection use the Wayland seat protocols. Clipboard ownership is scoped to the tauWay session. [FreeBSD wlroots port](https://github.com/freebsd/freebsd-ports/blob/2026Q4/x11-toolkits/wlroots020/Makefile) · [FreeBSD Wayland handbook](https://docs.freebsd.org/en/books/handbook/wayland/)

Keep window policy in tauWay and run desktop interfaces as Wayland clients. tauWay publishes wlr-output-management-unstable-v1 alongside layer shell, foreign toplevels, and ext-workspace. A client submits one configuration for every head. tauWay tests the modes with the backend, then applies scale, transform, and position. It rejects a configuration that disables every output and leaves variable refresh unchanged. XWayland compatibility remains a later milestone.

## Graphical development and validation

### Dell Latitude 5400

Confirm the Intel UHD 620 PCI device with `pciconf -lv`. On a FreeBSD test system, install the `drm-kmod` and firmware packages matched to the running kernel, enable `i915kms` and `seatd`, and add the local test user to the `video` group. After a fresh login on the active virtual terminal, start `tau-session --drm`. Check the internal panel, keyboard, pointer, touchpad scrolling, VT switching, and exit to the console. Keep this configuration opt-in so the VM image can use software rendering. [FreeBSD Intel graphics setup](https://docs.freebsd.org/en/books/handbook/x11/#x-graphic-card-drivers-intel) · [FreeBSD Wayland seat setup](https://docs.freebsd.org/en/books/handbook/wayland/)

For a future live USB trial, validate a removable-media image in a UEFI VM before using it on the laptop. Give the live root a distinct GPT label, mount it read-only, and use memory for scratch writes. Confirm that internal disks are unmounted throughout the test. Physical DRM and live USB boot remain validation gates.

### Firefox acceptance

The session runs the FreeBSD Firefox package as the logged-in user. The default desktop entry and HTTP and HTTPS associations invoke `tau-firefox`, which selects the Wayland GTK backend and keeps Firefox's normal security settings.

1. Confirm that `about:support` reports Wayland for Window Protocol and that a public trusted HTTPS page renders without certificate errors.
2. Verify regular typing, pointer clicks, and scrolling on a long page. Copy text between Firefox and foot in both directions.
3. Download a known small file, check its saved contents, and open an HTTPS link through the default desktop association.
4. Repeat window move, resize, maximize, close, focus changes, and session exit with Firefox and foot active.

In the FreeBSD 15.1 amd64 validation guest, Firefox 161 launched alongside foot inside tauWay's nested Pixman session. `about:support` reported Wayland. The checks exercised public HTTPS rendering, keyboard input, pointer scrolling, clipboard transfer in both directions with separate Wayland clients, download byte verification, and the compositor's close request.

From the UEFI guest console, `tau-session --vm` opened foot and `xdg-open` loaded an HTTPS page in the configured Firefox launcher. Window switching, dragging, resizing through a client border, and exit to the console worked in the VM. The X11 framebuffer host required its session cookie. The Dell graphics and touchpad checks still need the laptop.

The image build generates the GdkPixbuf and MIME caches in the staged root and checks that GTK's fallback PNG can be decoded. This catches a failure that appeared only on the fresh disk image. After generating the caches on a clean copy, a fresh UEFI boot opened Firefox through `xdg-open` and rendered a trusted HTTPS page.

## Desktop toolkit evaluation

Qt 6 with QML is a candidate for tauShell and tauKit. FreeBSD Ports provides Qt Declarative and Qt Wayland, including a Wayland client backend. Qt's upstream supported-platforms list excludes FreeBSD, so practical support depends on the ports and our own testing. Qt Quick would provide declarative layouts and reusable, custom-styled controls. A native prototype needs to verify software and hardware rendering, input methods, text scaling, accessibility, and the licenses of the specific Qt modules it uses. [FreeBSD Qt Declarative port](https://github.com/freebsd/freebsd-ports/blob/2026Q4/x11-toolkits/qt6-declarative/Makefile) · [FreeBSD Qt Wayland port](https://cgit.freebsd.org/ports/tree/graphics/qt6-wayland/Makefile) · [Qt supported platforms](https://doc.qt.io/qt-6/supported-platforms.html)

GTK 4 is another candidate. It has a Wayland backend, C APIs, and a FreeBSD port. Its widget and styling model would make it easier to share C tooling with tauWay, while Qt Quick offers a declarative model for a custom shell. Compare both on the same FreeBSD event, rendering, and accessibility checks before selecting a toolkit. [FreeBSD GTK 4 port](https://github.com/freebsd/freebsd-ports/blob/2026Q4/x11-toolkits/gtk40/Makefile) · [GTK Wayland backend](https://docs.gtk.org/gtk4/wayland.html)

### tauShell preview

The launcher uses GTK 3 and delegates desktop-entry discovery and launch to GIO. The panel uses GTK Layer Shell on the primary output for the wallpaper and taskbar. It opens the configured HTTPS handler through GIO and starts foot directly. With `TAU_SHELL=1`, the unprivileged session runner starts the panel once the Wayland socket is ready and stops tauWay when the panel exits. [GTK Layer Shell API](https://github.com/wmww/gtk-layer-shell/blob/master/include/gtk-layer-shell.h)

tauWay groups wallpaper, applications, panels, fullscreen windows and overlays in the wlroots scene. Layer surfaces recalculate the usable area on geometry, mapping and output changes. Maximized windows use that area and fullscreen windows span the whole output. The preview uses pointer input on the panel and keeps keyboard focus with the current application. Layer-surface keyboard modes and multi-output shell behavior need further work and verification. The repository carries the layer-shell protocol XML from wlroots 0.20.2 so Meson can generate the header used by the compositor. [wlroots protocol XML](https://gitlab.freedesktop.org/wlroots/wlroots/-/blob/0.20.2/protocol/wlr-layer-shell-unstable-v1.xml) · [Dev.3 progress](../DEV3_PROGRESS.md)

## First-party scope

The taskbar uses wlr-foreign-toplevel-management for window titles and activation, and ext-workspace for workspace state and selection. The panel receives desktop notifications over the session bus. Appearance settings use a per-user configuration file. Display settings talk to tauWay over wlr-output-management and apply immediately. The image gives its development console account permission through `doas` to run `/sbin/shutdown -p now` and `/sbin/shutdown -r now`.

tauShell will own the desktop experience and tauKit will supply shared controls and appearance, including light and dark themes. The planned applications are tauFiles, tauSettings, tauStore, and tauTerminal. The planned system interfaces are tauLogin, tauUpdate, and tauInstall. Keep package and system privileges in the existing FreeBSD mechanisms until those interfaces have a defined authorization model.
