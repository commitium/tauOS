# tauOS

**The new GNU/BSD OS.**

tauOS is an independent desktop operating system in initial development. It targets amd64 and uses upstream FreeBSD for the kernel, drivers, boot stack, and essential system services. The distribution will use FreeBSD `pkg` and add GNU tools alongside the base system. The first desktop component is tauWay, a custom Wayland compositor.

## Amsterdam development

This checkout builds **tauWay 28.0**. Its first milestone runs a 1280×720 virtual output with Pixman software rendering. Native Wayland clients can connect over a Unix socket, create xdg-shell windows, and submit shared-memory frames. The compositor places windows in a simple cascade. Physical displays, input, window controls, and the desktop shell are later milestones.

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
