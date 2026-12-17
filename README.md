# tauOS

**The new GNU/BSD OS.**

tauOS is an independent desktop operating system in initial development. It targets amd64 and uses upstream FreeBSD for the kernel, drivers, boot stack, and essential system services. The distribution will use FreeBSD `pkg` and add GNU tools alongside the base system. The first desktop component is tauWay, a custom Wayland compositor.

## Amsterdam development

This checkout targets **tauOS 28.0-dev.3** and **tauWay 28.0-dev.3**. The verified `28.0-dev.1` image boots to a console, and `28.0-dev.2` added the graphical session. This version is the early tauShell desktop, including display configuration. tauWay supports a headless software output, nested Wayland and X11 output, and a DRM/KMS development path.

| Amsterdam milestone | Scope |
| --- | --- |
| `28.0-dev.1` | First bootable development image |
| `28.0-dev.2` | Working graphical session |
| `28.0-dev.3` | Early tauShell desktop |
| `28.0-beta.1` | First public testing release |
| `28.0-rc.1` | Release candidate |
| `28.0` | Stable Amsterdam release |

### Build and test on FreeBSD amd64

Install the build dependencies as an administrator. The build, tests, and compositor run under a regular account.

```sh
pkg install meson pkgconf wlroots020 wayland wayland-protocols pixman libxkbcommon
```

From the checkout, run the following as a regular user.

```sh
meson setup build
meson compile -C build
meson test -C build --print-errorlogs
./build/tauway --version
```

The integration suite covers headless and nested Wayland output. It renders a window and popup from successive client connections, checks maximize and restore, and verifies that SIGTERM removes the socket. With the FreeBSD `xorg-vfbserver` package installed before Meson setup, the suite also checks nested X11 output using software rendering.

### Assemble the amd64 development image

On FreeBSD amd64, download `base.txz` and `kernel.txz` from the FreeBSD 15.1-RELEASE amd64 distribution directory. The image builder verifies both archives against the checked-in SHA-256 hashes. Build and test tauWay using the steps above. Then run the image assembler as root, with at least 20 GiB free for the staging tree and disk files. [FreeBSD distribution archives](https://download.freebsd.org/releases/amd64/15.1-RELEASE/)

```sh
sh image/build.sh build build/tauOS-28.0-dev.3-amd64.vhd /path/to/distfiles
```

Attach a copy of the VHD to a new amd64 VM as a SATA disk. The image has boot loaders for BIOS and UEFI. The VGA console signs in as the unprivileged `tau` user, remote SSH is disabled, and the root password is locked. A VM operator can use FreeBSD's single-user boot mode for administrative setup.

```sh
tauway-check
tauway --version
pkg info tauway
```

The FreeBSD package uses the version `28.0.a3` so `pkg` sorts the development milestones before beta. The binary, image, and package's `tauos_release` annotation use `28.0-dev.3`. [Development image architecture](docs/architecture.md#development-image)

### Start a graphical development session

From the unprivileged console in a UEFI VM, run `tau-session --vm`. This starts a local X11 framebuffer host and uses Pixman to draw the tauWay output. From an existing Wayland or X11 session, run `tau-session --nested`. Both open the foot terminal. Run `tau-firefox` from foot to open Firefox as a native Wayland client.

- Alt+Tab cycles through windows.
- Alt+F1 through Alt+F3 select one of three workspaces. Hold Shift as well to take the focused window along.
- Alt+F10 toggles maximization.
- Alt+F4 closes the focused window.
- Alt+Escape exits tauWay and returns to the parent session.

Use client window controls to move and resize windows. Run `foot -o csd.border-width=6` to open a terminal with a visible resize border. See the hardware and Firefox validation notes for the dev.2 release checks. [Graphical development and validation](docs/architecture.md#graphical-development-and-validation)

### Try the dev.3 groundwork from source

With the FreeBSD `gtk3` package installed, Meson builds the first tauShell launcher. From the repository checkout inside the unprivileged Wayland session, run `./build/taushell`. Select an installed application and press Enter to open it.

Install the FreeBSD `gtk-layer-shell` package and reconfigure Meson to build the desktop panel. With foot and a default web browser installed, run this from an existing graphical session as a regular user.

```sh
meson setup --reconfigure build
meson compile -C build
PATH="$PWD/build:$PATH" TAU_SHELL=1 sh image/tau-session.sh --nested
```

The panel opens the application launcher, foot, and the default browser. Click a running window to bring it forward, or choose a numbered workspace. Settings saves the shell theme and wallpaper, and its Display page changes output mode, scale, position, and whether an output is enabled. The compositor rejects a configuration that would disable every output. Notifications opens the current session's notification history. Log Out ends the session.

The development image's Power dialog uses two fixed FreeBSD shutdown commands authorized through `doas`. [FreeBSD Handbook on doas](https://docs.freebsd.org/en/books/handbook/security/#security-doas)

Meson installs `tap` alongside `tauway`. Run package changes from an account authorized to use FreeBSD `pkg`.

```sh
tap -n ffox
tap neovim
tap -r neovim
```

Follow the verification status and outstanding shell work in [DEV3_PROGRESS.md](DEV3_PROGRESS.md).

### Toward 28.0-beta.1

The refreshed tauShell has a themed panel with notification banners, a searchable launcher, and a Settings window with Appearance, Displays, Keyboard & Pointer and About pages. tauWay reads `~/.config/tauos/input.ini` for keyboard layout, key repeat, natural scrolling, tap-to-click and pointer speed, and reloads it on SIGHUP. Settings saves that file and signals the compositor.

```ini
[Keyboard]
layout=nl
repeat-delay=600
repeat-rate=25

[Pointer]
natural-scroll=true
tap-to-click=true
speed=0.0
```

The release gates and their status are in [BETA1_PROGRESS.md](BETA1_PROGRESS.md).

### Run a manual headless session

Start the compositor with a private runtime directory.

```sh
runtime=$(mktemp -d)
XDG_RUNTIME_DIR="$runtime" ./build/tauway --headless
```

From another terminal under the same account, set `XDG_RUNTIME_DIR` to that directory and `WAYLAND_DISPLAY` to the value printed by tauWay. Run `./build/tests/headless-client` to submit a frame without a GPU. Use Ctrl+C in the compositor terminal to end the session, then run `rmdir "$runtime"`.

## Release roadmap

| Version | Codename | Target date |
| --- | --- | --- |
| 28.0 | Amsterdam | January 24, 2027 |
| 29.0 | Stockholm | January 25, 2028 |
| 30.0 | Copenhagen | January 26, 2029 |
| 31.0 | Oslo | January 27, 2030 |

First-party binaries derive their release version from the top-level Meson project. Upstream dependencies retain their own versions. See [the architecture notes](docs/architecture.md) for development choices and milestones.

New image builds require gtk3 and gtk-layer-shell on the build host. The graphical session opens tauShell when both shell binaries are installed. Set TAU_SHELL=0 to start foot directly.
