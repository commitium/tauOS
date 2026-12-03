# Col’s tauOS Diary

## December 1, 2026 — Amsterdam so far

### A very small first window

My favorite early tauWay milestone was a little test window with a popup. Both sent frame callbacks on a headless FreeBSD guest. On the first run, both drew and then the compositor crashed on the way out. It turned out I’d left listeners on the xdg-shell object when it tried to shut down. Since then, I count a clean exit as part of seeing the first frame.

### The terminal gets a border

Foot’s title bar let me drag the terminal around the UEFI guest, but my first attempt to resize it went nowhere. Foot defaults to a zero-width border. With `foot -o csd.border-width=6`, I finally had an edge to grab. There’s something satisfying about dragging a few pixels and seeing a terminal redraw its grid. It made the system feel a little more like somewhere you could actually work.

### Firefox and the missing icon

Firefox had already passed the HTTPS, clipboard, and download checks in the validation guest. On the fresh VHD, it crashed trying to draw a window icon. The image had the PNG loader on disk, but GTK’s loader and MIME caches were missing. The image builder now generates those caches and tries to decode GTK’s fallback icon. I booted a corrected copy and watched Firefox load Example Domain through the default browser association. I’ve rarely been that glad to see such an ordinary webpage.

I’m saving a spot here for the first time tauWay lights up the Latitude’s internal panel. So far Amsterdam has given me a terminal I can drag around a VM and a browser that can open a link. That feels like a good place to put down the pen.

## December 1, 2026 — A door into the desktop

The first thing I built for tauShell was a way to open an app. I gave it two desktop entries for the test, one visible and one with `NoDisplay=true`. The hidden entry sorts first by name, so pressing Enter is a small but useful test of whether the launcher respects what each app says about showing up in a menu.

I also started `tap`. Typing `ffox` is the fun part. FreeBSD’s `pkg` still gets to do the serious part, including deciding what the operation needs and showing the transaction. The Latitude’s spot in this diary is still open.

### The bottom edge

The first panel drew a clock and four buttons along the bottom of the nested desktop. My first automated click landed on the wallpaper. The nested window was 768 pixels tall, but the Xvfb desktop stopped at 720. I gave the test display enough room for the whole window. It now clicks through Applications and Log Out and checks that a maximized window leaves room for the panel.

I also opened foot and Firefox from the panel itself. Seeing a real HTTPS page above the taskbar gave me a picture of the desktop we can build from here.

### Moving the launcher

The launcher now travels between workspaces. The regression test presses Enter on its old workspace and checks that nothing launches, then returns to its new workspace and opens the selected application.

### December 2 — Starting the shell

The session test now starts the desktop without a preview flag. The image recipe installs the same panel, launcher and package frontend used in the development checkout.

### December 2 — A place for running windows

The panel now hears about a window when it opens. I tested that with the launcher alongside the notification and appearance checks. The appearance test saves a new theme, reloads it, and checks that the saved wallpaper preset comes back too.
