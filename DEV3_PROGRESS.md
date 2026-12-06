# tauOS 28.0-dev.3 Amsterdam progress

## December 6, 2026 — 28.0-dev.3

The checkout reports **tauOS 28.0-dev.3** / **tauWay 28.0-dev.3**. The FreeBSD package version is `28.0.a3`. This is the early tauShell desktop: the launcher, panel, workspaces, notifications, appearance, and power controls from the December 2 integration, plus display configuration.

### Display configuration

- tauWay advertises `wlr-output-management-unstable-v1`. Heads follow connected outputs, including outputs that are turned off.
- A client can test or apply mode, scale, position, and enabled state. The compositor commits the backend state, then moves outputs in the layout. Maximized windows follow the new usable area.
- Turning off every output is rejected. Variable refresh is left unchanged.
- tauShell Settings has Appearance and Display pages. Display lists each head and applies the selection immediately. The page is available in a tauWay session.
- Settings uses the shell palette. Each output is a card with its resolution, a scale choice, and position. The panel separates the window list from the system buttons.

### Verification

Built with Meson, warnings treated as errors, against wlroots 0.20. The suite passed: headless and nested Wayland frames, nested X11, the launcher, notifications, appearance, the panel session, and the new display configuration test. That test rejects disabling the only output, checks that a tested position is not applied, applies scale 2 at position 40,10, checks the maximized window uses the logical size, and restores the original output. A nested Pixman session under Xvfb showed the panel and the Display page for output `X11-1`.

The session ownership check now accepts GNU `stat -c` and FreeBSD `stat -f`. It still requires mode 700 and the session user.

### Still open

System tray, keyboard and pointer settings, network controls, multi-output shell layout, and the Latitude hardware checks remain open. A fresh dev.3 disk image still has to be assembled on FreeBSD amd64; this tree only bumps the version the image builder reads. No QEMU boot of a VHD was run, because image assembly requires FreeBSD amd64 as root.

## December 1, 2026

The checkout still reports `28.0-dev.2`. Work for dev.3 can be built and tested independently while the dev.2 hardware gate remains open. The Amsterdam roadmap stays in the [README](README.md).

### dev.2 verification

| Check | Evidence |
| --- | --- |
| Corrected dev.2 VHD | Recomputed its SHA-256 and matched the published checksum. |
| Compositor baseline | Rebuilt commit `505febd` on FreeBSD 15.1 amd64 with warnings treated as errors. All four Meson tests passed, including headless, nested Wayland and nested X11 rendering. |
| Graphical session and Firefox | Reviewed the recorded UEFI boot of the cache-corrected image and its HTTPS launch through the default browser association. The previous FreeBSD VM run verified native Wayland, keyboard input, scrolling, bidirectional Wayland clipboard, download bytes and window controls. |
| Dell Latitude 5400 and live USB | Pending physical access. Validate UHD 620 DRM/KMS, the internal panel, the touchpad and VT switching. Then boot the removable-media test image with internal storage unmounted. The current test host is an MSI desktop and VirtualBox supplies the guest display. |

### Launcher and package frontend

- `taushell` has a native GTK 3 Wayland application launcher. GIO discovers desktop entries, applies their visibility rules, and launches the selected application. The launcher is manually runnable from a Wayland session. The default boot image and session startup still use the dev.2 path.
- `tap` delegates installation and removal to FreeBSD `pkg`. It accepts literal package names, resolves `ffox` to `firefox`, and supports a dry run. Repository configuration, signature verification, dependency resolution and transaction confirmation stay with `pkg`.

### Launcher and package tests

- The FreeBSD amd64 build passed with warnings treated as errors. All six Meson tests passed three consecutive times. The new launcher test sends Enter through a nested Wayland session and checks that the visible desktop entry runs while a hidden fixture stays out of the list.
- A staged Meson install produced executable `taushell` and `tap` files. The argument-forwarding test covers the alias, install and removal modes, invalid names, dry runs and the native command's exit status.
- In the disposable FreeBSD guest, `tap -n ffox` resolved to the installed Firefox package. `tap neovim` installed Neovim 0.12.5 from FreeBSD Ports with its dependencies. `nvim --version` ran successfully, and `tap -r neovim` removed it. The guest repositories used fingerprint verification.

### Native desktop preview

- `taupanel` draws the primary-output wallpaper and bottom panel using Wayland layer shell. It shows the local time and opens Applications, foot, or the configured default browser. Log Out exits the preview session.
- tauWay reserves the mapped panel's screen space for maximized windows and keeps the fullscreen scene above the panel. The existing headless and nested backends continue to build and pass their tests.
- `TAU_SHELL=1` starts the panel after the unprivileged Wayland socket is ready. The existing dev.2 image and default session path still boot to the console and launch the terminal session on request.

### Desktop preview tests

- Built on FreeBSD 15.1 amd64 with warnings treated as errors. All seven Meson tests passed three consecutive times. The new nested Pixman test clicks Applications, launches a desktop entry with Enter, verifies a maximized window uses the output height minus the panel's exclusive zone, and clicks Log Out. It checks that the Wayland socket is removed. A staged install produced executable `taupanel`, `taushell`, and `tap` files.
- In a separate nested FreeBSD VM session, clicked Terminal and Web. Foot registered a native Wayland window, and Firefox rendered an HTTPS page using a temporary profile and a test default browser association. Closed both applications and logged out from the panel.
- Output hotplug, multi-monitor setup, the Dell Latitude and live USB boot still need verification. Automatic shell startup is verified in the opt-in nested preview.

### Next integration work

| Area | Open work |
| --- | --- |
| Shell surfaces | Add application indicators, window switching and workspaces. Extend and verify the wallpaper and panel across multiple outputs. |
| Desktop services | Implement notification history and tray items through the session bus. |
| Settings and controls | Add appearance, display, input and network settings. Use an authorized system path for network changes, shutdown and restart. Verify logout from a booted VM returns to the console. |
| Session and image | Package tauShell and `tap` with the dev.3 image and enable automatic shell startup in that image when it is ready. |
| tauWay | Provide the shell protocols needed for window tracking, workspaces and display settings. Check stability and performance with the shell active while keeping the existing regression tests. |

Dev.3 completion requires an integrated graphical session that can launch apps, manage windows, change settings and perform session controls. Record new test results here before changing the release version or publishing a dev.3 image.

### Workspace checkpoint

Three keyboard-selectable workspaces support moving the focused window. Alt+Tab cycles within the selected workspace. All seven FreeBSD regression tests passed, including switching away from the launcher, moving it to workspace three and launching from there. Graphical workspace controls and running-window indicators remain open.

### December 2 image integration

The image builder now packages taupanel, taushell and tap and declares the desktop runtime dependencies. The nested regression exercises automatic desktop selection with TAU_SHELL unset. Full image assembly and a fresh boot of this revision still need verification.

### December 2 desktop controls

- The taskbar lists running windows and brings a selected window forward, including across workspaces. Its three numbered buttons select workspaces through the Wayland workspace protocol.
- The notification center receives session D-Bus notifications and keeps an in-memory history. Appearance settings apply the shell theme and wallpaper immediately and save them per user.
- The Power dialog confirms shutdown or restart. The image policy delegates two exact shutdown commands to the development console user. The FreeBSD `doas` policy check accepted both commands and rejected a shell and alternate shutdown arguments.
- All nine FreeBSD tests passed with compiler warnings treated as errors. The nested suite verified workspace and taskbar protocol updates. The appearance and notification tests verified setting reload and notification replacement, dismissal and expiry. Physical power actions and the fresh UEFI boot need verification.
- The system tray, display, input and networking controls, and Latitude hardware checks remain open.
