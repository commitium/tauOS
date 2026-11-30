# tauOS

**The new GNU/BSD OS.**

tauOS is an independent desktop operating system in initial development. It targets amd64 and uses upstream FreeBSD for the kernel, drivers, boot stack, and essential system services. The distribution will use FreeBSD `pkg` and add GNU tools alongside the base system. The first desktop component is tauWay, a custom Wayland compositor.

## Amsterdam development

This checkout builds **tauOS 28.0-dev.1** and **tauWay 28.0-dev.1**. The development image boots to a console and includes FreeBSD `pkg`, GNU Bash, GNU coreutils, and tauWay. The compositor runs a 1280×720 virtual output with Pixman software rendering. Native Wayland clients can create xdg-shell windows and submit shared-memory frames.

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
pkg install meson pkgconf wlroots020 wayland wayland-protocols pixman
```

From the checkout, run the following as a regular user.

```sh
meson setup build
meson compile -C build
meson test -C build --print-errorlogs
./build/tauway --version
```

The integration test opens a private compositor socket, renders a window and popup from each of two successive client connections, checks their frame callbacks, and verifies that SIGTERM removes the socket.

### Assemble the amd64 development image

On FreeBSD amd64, download `base.txz` and `kernel.txz` from the FreeBSD 15.1-RELEASE amd64 distribution directory. The image builder verifies both archives against the checked-in SHA-256 hashes. Build and test tauWay using the steps above. Then run the image assembler as root, with the output directory on a filesystem that has at least 16 GiB free for the staging tree and disk files. [FreeBSD distribution archives](https://download.freebsd.org/releases/amd64/15.1-RELEASE/)

```sh
sh image/build.sh build build/tauOS-28.0-dev.1-amd64.vhd /path/to/distfiles
```

Attach a copy of the VHD to a new amd64 VM as a SATA disk. The image has boot loaders for BIOS and UEFI. The VGA console signs in as the unprivileged `tau` user, remote SSH is disabled, and the root password is locked. A VM operator can use FreeBSD's single-user boot mode for administrative setup.

```sh
tauway-check
tauway --version
pkg info tauway
```

The FreeBSD package uses the version `28.0.a1` so `pkg` sorts the development milestones before beta. The binary, image, and package's `tauos_release` annotation use `28.0-dev.1`. [Development image architecture](docs/architecture.md#development-image)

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
| 28.0 | Amsterdam | April 8, 2027 |
| 29.0 | Stockholm | April 9, 2028 |
| 30.0 | Copenhagen | April 10, 2029 |
| 31.0 | Oslo | April 11, 2030 |

First-party binaries derive their release version from the top-level Meson project. Upstream dependencies retain their own versions. See [the architecture notes](docs/architecture.md) for development choices and milestones.
