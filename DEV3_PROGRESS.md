# tauOS 28.0-dev.3 Amsterdam progress

## December 1, 2026

The checkout still reports `28.0-dev.2`. Work for dev.3 can be built and tested independently while the dev.2 hardware gate remains open. The Amsterdam roadmap stays in the [README](README.md).

### dev.2 verification

| Check | Evidence |
| --- | --- |
| Corrected dev.2 VHD | Recomputed its SHA-256 and matched the published checksum. |
| Compositor baseline | Rebuilt commit `505febd` on FreeBSD 15.1 amd64 with warnings treated as errors. All four Meson tests passed, including headless, nested Wayland and nested X11 rendering. |
| Graphical session and Firefox | Reviewed the recorded UEFI boot of the cache-corrected image and its HTTPS launch through the default browser association. The previous FreeBSD VM run verified native Wayland, keyboard input, scrolling, bidirectional Wayland clipboard, download bytes and window controls. |
| Dell Latitude 5400 and live USB | Pending physical access. Validate UHD 620 DRM/KMS, the internal panel, the touchpad and VT switching. Then boot the removable-media test image with internal storage unmounted. The current test host is an MSI desktop and VirtualBox supplies the guest display. |

### Implemented in this checkpoint

- `taushell` has a native GTK 3 Wayland application launcher. GIO discovers desktop entries, applies their visibility rules, and launches the selected application. The launcher is manually runnable from a Wayland session. The default boot image and session startup still use the dev.2 path.
- `tap` delegates installation and removal to FreeBSD `pkg`. It accepts literal package names, resolves `ffox` to `firefox`, and supports a dry run. Repository configuration, signature verification, dependency resolution and transaction confirmation stay with `pkg`.

### Checkpoint tests

- The FreeBSD amd64 build passed with warnings treated as errors. All six Meson tests passed three consecutive times. The new launcher test sends Enter through a nested Wayland session and checks that the visible desktop entry runs while a hidden fixture stays out of the list.
- A staged Meson install produced executable `taushell` and `tap` files. The argument-forwarding test covers the alias, install and removal modes, invalid names, dry runs and the native command's exit status.
- In the disposable FreeBSD guest, `tap -n ffox` resolved to the installed Firefox package. `tap neovim` installed Neovim 0.12.5 from FreeBSD Ports with its dependencies. `nvim --version` ran successfully, and `tap -r neovim` removed it. The guest repositories used fingerprint verification.

### Next integration work

| Area | Open work |
| --- | --- |
| Shell surfaces | Implement wallpaper and a taskbar with reserved screen space. Add clock, application indicators, window switching and workspaces. |
| Desktop services | Implement notification history and tray items through the session bus. |
| Settings and controls | Add appearance, display, input and network settings. Use an authorized system path for network changes, shutdown and restart. Verify logout returns to the console. |
| Session and image | Start tauShell automatically after the Wayland socket is ready. Test foot and Firefox with the shell running, and package `tap` with the dev.3 image. |
| tauWay | Provide the shell protocols needed for panel placement, window tracking, workspaces and display settings. Check stability and performance with the shell active while keeping the existing regression tests. |

Dev.3 completion requires an integrated graphical session that can launch apps, manage windows, change settings and perform session controls. Record new test results here before changing the release version or publishing a dev.3 image.
