# tauOS 28.0-beta.1 Amsterdam progress

`28.0-beta.1` is the first public testing release. The checkout still reports **28.0-dev.3**: change the version only after the release gates below pass on FreeBSD amd64 and are recorded here.

## December 17, 2026 — beta groundwork and tauShell refresh

### Keyboard and pointer settings

- tauWay reads `$XDG_CONFIG_HOME/tauos/input.ini` at startup and again on SIGHUP. `[Keyboard]` sets the XKB `layout`, `variant` and `options`, `repeat-rate` and `repeat-delay`. `[Pointer]` sets `natural-scroll`, `tap-to-click` and `speed`.
- Natural scrolling is applied by the compositor for every pointer, including nested sessions. Tap-to-click and pointer speed use libinput, so they apply only to DRM sessions.
- An unknown layout keeps the working keymap. Invalid values are reported and ignored, and the remaining entries still apply. XKB names are limited to identifier characters before they reach libxkbcommon.
- tau-session exports `TAUWAY_PID`. The new **Keyboard & Pointer** page in Settings saves `input.ini` and asks tauWay to reload it.

### tauShell interface

- One stylesheet with dark and light palettes styles the panel, launcher, Settings, notification history and session dialog. The launcher, a separate process, loads the saved theme.
- The panel has an accent **Apps** button, icon buttons for Terminal and Web, workspace pills, task buttons with the window's application icon, a notification bell with an unread badge, Settings, the date and time, and a power button. Icons fall back to text labels when the icon theme lacks them.
- New notifications appear as a banner in the top-right corner for six seconds, unless the history is open. Clicking a banner opens the history.
- The launcher searches names, descriptions, keywords and commands as you type, shows icons and descriptions, and supports arrow keys, Enter and Escape. It closes after a successful launch.
- Settings uses a sidebar with Appearance, Displays, Keyboard & Pointer and About pages. About shows the build and copies system details for bug reports. A fourth wallpaper, *Polder morning*, was added.
- The power button opens one session dialog with Log Out, Restart and Shut Down. Restart and Shut Down stay disabled when the session is not authorized through `doas`.
- The panel draws a wallpaper on every output and moves to another output when its own disconnects.
- tauWay centers new windows on the output under the pointer, centers dialogs over their parent window, and offsets windows that would land exactly on top of another.

### Image

The image installs `adwaita-icon-theme`, `librsvg2-rust` and `libinput` and declares them as package dependencies. `desktop-caches.sh` refreshes the Adwaita icon cache and checks that a symbolic SVG icon decodes.

### Verification

This round was verified on **Linux**, not FreeBSD: a Fedora 45 container with wlroots 0.20.2, GTK 3.24.52 and GCC, warnings treated as errors. All 11 Meson tests passed. The new test `tauway reloads input settings` checks a valid reload, an unavailable layout, invalid values and rejected characters. The panel test now logs out through the session dialog. Screenshots of a nested Pixman session under Xvfb confirmed the panel, banner, launcher search, Settings in both themes, and the centered session dialog.

The tree did not build with GCC and `-Werror` before this round: `windows.c` used `const static`. The launcher test now links `glycin-loaders` into its private data directory so GTK can load icons on systems that use glycin.

## Release gates for 28.0-beta.1

| Gate | Status |
| --- | --- |
| Build and all Meson tests on FreeBSD 15.1 amd64 with warnings as errors | Open: this round was verified only on Linux |
| Assemble a fresh VHD and boot it under UEFI and BIOS | Open |
| Booted image: panel icons render, banners appear, Settings changes the keyboard layout and natural scrolling, Log Out returns to the console | Open |
| Power dialog restarts and shuts down the VM through `doas` | Open |
| Dell Latitude 5400: UHD 620 DRM/KMS, internal panel, touchpad tap-to-click and speed, VT switching | Open: needs the laptop |
| Two physical or virtual outputs: a wallpaper on each, and the panel moves when one is disabled | Open: verified only on a single output |
| Network status and controls | Not started |
| System tray (StatusNotifierItem) | Not started |
| Choose the supported FreeBSD release for Amsterdam (15.1 support ends March 31, 2027) | Open |
| Tester notes: known issues, how to report bugs, and how to copy system details | Open |
