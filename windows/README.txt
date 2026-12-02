snip for Windows
================

snip.exe makes the PrtSc key take a screenshot straight into cropping.  It is one file with no
dependency, and runs in the background (an icon in the notification area).

  PrtSc            the whole screen, frozen, ready to crop
  Shift+PrtSc      the focused window, all of it, fitted to the screen
  drag             a corner, an edge, or anywhere for a new box
  arrows, h j k l  move the active corner (tap 1 pixel, hold to glide; Shift x10)
  o  O             change corner, as in vim
  Enter            save in Pictures\Screenshots as "Screenshot YYYY-MM-DD HHMMSS.png"
  Space            save as... (choose the name)
  e                save, then open in the editor set for PNG files
  c                copy to the clipboard
  Esc  q           throw it away
  F1  ?            all the keys

Install (no administrator rights needed): double-click install.cmd, or

    powershell -ExecutionPolicy Bypass -File install.ps1

It puts snip in %LOCALAPPDATA%\Programs\snip, adds the Start Menu entry, Win+R "snip" and an entry
in Settings > Apps, starts snip now and at every sign-in, and checks that PrtSc is connected.

Nothing in Windows is changed to get the key: snip takes PrtSc ahead of the screenshot program that
had it, for as long as snip runs.  On keyboards whose PrtSc key sends Win+Shift+S (Lenovo laptops),
snip takes that.  If the old program still opens as well, install with -DisableSnipKey: it turns off
"Use the Print screen button to open screen snipping", after recording how it was.

Uninstall: Settings > Apps > snip > Uninstall, or uninstall.cmd in the program's folder.  snip is
stopped and removed from sign-in, everything the installer added is removed, the PrtSc setting is
put back exactly as it was if -DisableSnipKey changed it, and PrtSc does again what it did before.

Options of install.ps1: -NoStartup, -DisableSnipKey, -Desktop, -InstallDir DIR, -DryRun.
snip.exe --probe says whether snip is running and PrtSc connected; --trace LOG shows what a key sends.
