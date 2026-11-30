# Amsterdam architecture

## System foundation

Use upstream FreeBSD on amd64. The development baseline is FreeBSD 15.1. Its scheduled support ends March 31, 2027, before Amsterdam's April 8 target, so select and revalidate a supported FreeBSD release before shipping. Preserve the kernel ABI, bootloader, base libraries, system services, and `pkg` integration. Install GNU utilities from packages and make their use opt-in for interactive and development workflows. Any change to base command resolution needs an audit of shell scripts, package scripts, and recovery commands. [FreeBSD release information](https://www.freebsd.org/releases/)

## Development image

The first image assembles upstream FreeBSD base and kernel release archives into a fresh UFS root. The build installs FreeBSD Ports packages for GNU Bash, GNU coreutils, and the compositor's runtime dependencies. GNU tools keep their packaged command names, including `gls`. The build packages tauWay with its headless check and adds it using `pkg`. BIOS and UEFI loaders share a GPT disk. The image targets a local VM console and has no installer.

## Wayland compositor

tauWay uses the wlroots 0.20 library. Its FreeBSD port supports software rendering and can build DRM/KMS and libinput backends with FreeBSD dependencies. The prototype uses Pixman with one fixed virtual output. A nested compositor with input and focus is the next desktop milestone. Direct hardware testing needs a FreeBSD graphics driver, seat management, and an exercise of console switching and session teardown. [FreeBSD wlroots port](https://github.com/freebsd/freebsd-ports/blob/2026Q4/x11-toolkits/wlroots020/Makefile) · [FreeBSD Wayland handbook](https://docs.freebsd.org/en/books/handbook/wayland/)

Keep window policy in tauWay and run desktop interfaces as Wayland clients. Desktop integration will need keyboard and pointer focus, window management, launchers, workspaces, panels, notifications, settings, an output management protocol, and clipboard handling. Evaluate XWayland after native Wayland input and window lifecycles work reliably.

## Desktop toolkit evaluation

Qt 6 with QML is a candidate for tauShell and tauKit. FreeBSD Ports provides Qt Declarative and Qt Wayland, including a Wayland client backend. Qt's upstream supported-platforms list excludes FreeBSD, so practical support depends on the ports and our own testing. Qt Quick would provide declarative layouts and reusable, custom-styled controls. A native prototype needs to verify software and hardware rendering, input methods, text scaling, accessibility, and the licenses of the specific Qt modules it uses. [FreeBSD Qt Declarative port](https://github.com/freebsd/freebsd-ports/blob/2026Q4/x11-toolkits/qt6-declarative/Makefile) · [FreeBSD Qt Wayland port](https://cgit.freebsd.org/ports/tree/graphics/qt6-wayland/Makefile) · [Qt supported platforms](https://doc.qt.io/qt-6/supported-platforms.html)

GTK 4 is another candidate. It has a Wayland backend, C APIs, and a FreeBSD port. Its widget and styling model would make it easier to share C tooling with tauWay, while Qt Quick offers a declarative model for a custom shell. Compare both on the same FreeBSD event, rendering, and accessibility checks before selecting a toolkit. [FreeBSD GTK 4 port](https://github.com/freebsd/freebsd-ports/blob/2026Q4/x11-toolkits/gtk40/Makefile) · [GTK Wayland backend](https://docs.gtk.org/gtk4/wayland.html)

## First-party scope

tauShell will own the desktop experience and tauKit will supply shared controls and appearance, including light and dark themes. The planned applications are tauFiles, tauSettings, tauStore, and tauTerminal. The planned system interfaces are tauLogin, tauUpdate, and tauInstall. Keep package and system privileges in the existing FreeBSD mechanisms until those interfaces have a defined authorization model.
