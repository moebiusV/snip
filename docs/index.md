---
title: snip
description: The PrtSc key takes a screenshot straight into cropping. Enter saves it.
---

<div align="center">

# snip

**The PrtSc key takes a screenshot straight into cropping. Enter saves it.**<br>
No window to click through first: the screen freezes, a crop box is already around it, you drag a corner (or steer it with the keys, which glide like a car), and Enter puts the file in `Pictures\Screenshots` with the name Windows would give it. Esc throws it away. That is the whole workflow.

[![License: GPL v3](https://img.shields.io/badge/license-GPLv3%2B-blue.svg)](https://github.com/moebiusV/snip/blob/main/COPYING)
[![Release](https://img.shields.io/github/v/release/moebiusV/snip?display_name=tag)](https://github.com/moebiusV/snip/releases/latest)
![Windows](https://img.shields.io/badge/Windows-10%20%7C%2011-0078d4)

</div>

## What you get

- **PrtSc** freezes every monitor at once and shows it full screen, ready to crop. **Shift+PrtSc** takes the focused window, all of it, even the parts that are off the screen, fitted to the monitor (cropping is in the window's own pixels and the file is saved at full size).
- **Crop with the mouse**: drag a corner or an edge, or drag anywhere else for a new box, as often as you like; a click puts the box back around everything.
- **Or with the keys**, as in vim's visual mode: the arrows or `h j k l` move the active corner, `o` jumps to the opposite corner, `O` to the other corner on the same side. A tap moves one pixel; held, the corner pulls away like a car and closes in on its top speed, then slows down and glides in to the edge of the picture or the other side of its own box, so it never overshoots. Shift goes ten times as far.
- **Enter** saves at once as `Screenshot YYYY-MM-DD HHMMSS.png` in `Pictures\Screenshots`, the folder and the name Windows uses. **Space** opens the save dialog to choose the name. **e** saves and opens the picture in your image editor. **c** copies it to the clipboard, ready to paste into a chat. **Esc** or **q** throws it away.
- A **key bar** at the foot of the screen lists the keys, as a classic text-mode program does; **F1** or **?** shows them all.
- **One small .exe**, no dependencies, no administrator rights, nothing in Windows changed to get the key; it sits in the notification area.

| Key | What it does |
|---|---|
| PrtSc / Shift+PrtSc | the whole screen / the focused window, straight into cropping |
| drag | move a corner or an edge, or draw a new box |
| ← ↓ ↑ → / h j k l | move the active corner: tap for 1 pixel, hold to glide (Shift ×10) |
| o / O | the opposite corner / the other corner on the same side |
| Enter | save as `Screenshot YYYY-MM-DD HHMMSS.png` in Pictures\Screenshots |
| Space | save as... |
| e | save, then open in the editor set for PNG files |
| c | copy to the clipboard |
| Esc / q | throw it away |
| F1 / ? | all the keys |

## Install

Download `snip-VERSION-win64.zip` from the [latest release](https://github.com/moebiusV/snip/releases/latest), unpack it and double-click **install.cmd**. No administrator rights are needed: snip is installed for you alone in `%LOCALAPPDATA%\Programs\snip`, with a Start Menu entry, Win+R `snip` and an entry in **Settings > Apps**. It starts now and at every sign-in, and the installer checks that PrtSc is connected before it says it is done.

From PowerShell the options are: `install.ps1 [-DisableSnipKey] [-NoStartup] [-Desktop] [-InstallDir DIR] [-DryRun]`. The details are in [windows/README.txt](https://github.com/moebiusV/snip/blob/main/windows/README.txt) and [INSTALL](https://github.com/moebiusV/snip/blob/main/INSTALL).

**Uninstall**: Settings > Apps > snip > Uninstall (or `uninstall.cmd` in its folder). It removes everything the installer added, checks that nothing is left, and PrtSc does again what it did before.

## How it gets the PrtSc key

snip takes the key with a low-level keyboard hook while it runs, ahead of the screenshot program that had it (Snip & Sketch, the Snipping Tool), so no Windows setting needs changing and that program has the key back the moment snip stops. Some keyboards (Lenovo laptops among them) have no real PrtSc: the key sends **Win+Shift+S**, the snipping shortcut, as one burst. snip takes that too, and a Shift held before the burst means the window. `snip.exe --trace LOG` shows what a key sends, and `snip.exe --probe` says whether snip is running and PrtSc connected.

Only if the old program still opens as well, install with `-DisableSnipKey`: it turns off Windows' *Use the Print screen button to open screen snipping* after recording how it was, and uninstalling puts back exactly that (a number, or no value at all). Everything snip writes is under `HKEY_CURRENT_USER` and listed in [snip(1)](https://github.com/moebiusV/snip/blob/main/snip.1), REGISTRY.

## Building

snip is C on plain Win32 (GDI, GDI+ for PNG), cross-compiled with mingw-w64 from Linux or WSL, with the GNU build steps:

```
./configure && make && make check
make zip                  # snip-VERSION-win64.zip
make install-windows      # from WSL: install it for the current Windows user
```

`make check` tests the cropping and key-motion logic natively. See [INSTALL](https://github.com/moebiusV/snip/blob/main/INSTALL) and [HACKING](https://github.com/moebiusV/snip/blob/main/HACKING).

## Credits and licence

Written by David Walther. GNU General Public License, version 3 or later ([COPYING](https://github.com/moebiusV/snip/blob/main/COPYING)).
