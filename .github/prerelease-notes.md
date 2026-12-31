## Download and start

Pre-release, built from `main` when a release was asked for, after all
checks passed. No ROM and no game data are included.

- `silver-dawn-windows-x86_64.zip`: Windows, 64-bit
- `silver-dawn-linux-x86_64.tar.gz`: Linux, 64-bit (needs X11 or Wayland)
- `silver-dawn-linux-x86_64.AppImage`: Linux and Steam Deck, the same in
  one file: make it executable and start it, nothing to unpack (Steam Deck:
  see the FAQ for adding it to Steam for Game Mode)
- `SHA256SUMS.txt`: checksums of the packages

Silver Dawn is Bright Dawn with Silver Dusk, the mod builder for *Dark Dawn*,
built in. Unpack and start **`silver-dawn`** (`silver-dawn.exe` on Windows);
only this one: Silver Dusk's town builder next to it is started from inside.
Drop your own ROM of *Golden Sun: Dark Dawn* (Europe, BO5P, or USA/Australia, BO5E) on the window. The
first time (and after each update) the game is built from it: its code
translated to C++ and compiled on your computer, which the program then runs
natively. Nothing needs installing for that: the compiler (and on Windows,
Python, if it is not installed) is downloaded for the build, checked, and
deleted with everything else the build made; about 2 GB of free space is
needed while it runs. Then **Play**.

- **Playing a mod:** drop its patch (`.xdelta`) on the window after your ROM.
  It is applied (no patching tool needed), the patched ROM written next to
  yours, built and played.
  A mod package (`.sdmod`) has a patch for each release: the one for your ROM
  (Europe or USA) is taken; mods with an update source are offered their
  newer versions on the Mods page.
- **Making a mod:** the **Mods** page opens your ROM in Silver Dusk's mod
  kit or its editors; the ROM it writes is taken over and played by itself.
- **Updating:** the card under the pages in the launcher says when a newer
  version is out; **Update now** downloads it, puts it in place and starts
  it. Saves (backed up first), settings and mods stay.
- A patched game keeps its own save and its own built game.

*Deutsch:* Entpacken, **`silver-dawn.exe`** starten (nur diese), die eigene
ROM ins Fenster ziehen, beim ersten Mal bauen lassen, dann **Play**. Einen Mod
spielst du, indem du danach seine `.xdelta` ins Fenster ziehst; eigene Mods
baust du über die Seite **Mods**. Ein Update holst du mit **Jetzt
aktualisieren** auf der Karte links; Spielstände und Mods bleiben. Unter
Linux und auf dem Steam Deck geht auch die `.AppImage`: ausführbar machen und
starten, nichts zu entpacken.

Keyboard: arrow keys, X = A, Z = B, S = X, A = Y, Q = L, W = R, Enter =
Start, Right Shift = Select. The left mouse button on the touch screen is the
stylus. Controllers work by button position, as on the DS. Escape (or a
controller's guide button): the menu, with the settings. F11 or Alt+Enter:
full screen. Tab: screens side by side or stacked. F12: whole-number scaling
or filling the window. F10: the top screen's picture. These can be bound
in Settings, Controls. The mouse wheel opens the game's own menu on the
field and turns its pages.

The game's save is kept in `saves` in the user data folder (below), with a
copy of it as it was before the last run that changed it (`.sav.backup`).

## Reporting a problem

*Report a problem*, on the launcher's Help & Info page or in the pause menu
(Escape), opens the project's form for a report on GitHub with the version,
system, renderer, game code and built game or interpreter filled in, and the
folder of the logs. Every run writes a log, in `logs` in the user data folder
(`%LOCALAPPDATA%\SilverDawn` on Windows, `~/.local/share/silver-dawn` on
Linux): please attach it. Never attach the ROM, saves or other game files.
