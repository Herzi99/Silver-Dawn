## Download and start

Pre-release, built from `main` when a release was asked for, after all
checks passed. No ROM and no game data are included.

- `bright-dawn-windows-x86_64.zip`: Windows, 64-bit
- `bright-dawn-linux-x86_64.tar.gz`: Linux, 64-bit (needs X11 or Wayland)
- `SHA256SUMS.txt`: checksums of the packages

Silver Dawn is Bright Dawn with Silver Dusk, the mod builder for *Dark Dawn*,
built in. Unpack and start **`bright-dawn`** (`bright-dawn.exe` on Windows);
only this one: Silver Dusk's town builder next to it is started from inside.
Drop your own ROM of *Golden Sun: Dark Dawn* (Europe, BO5P) on the window. The
first time (and after each update) the game is built from it: its code
translated to C++ and compiled on your computer, which the program then runs
natively. Nothing needs installing for that: the compiler (and on Windows,
Python, if it is not installed) is downloaded for the build, checked, and
deleted with everything else the build made; about 2 GB of free space is
needed while it runs. Then **Play**.

- **Playing a mod:** drop its patch (`.xdelta`) on the window after your ROM.
  It is applied (no patching tool needed), the patched ROM written next to
  yours, built and played.
- **Making a mod:** the **Silver Dusk** page in the menu opens your ROM in
  Silver Dusk's town builder; the ROM it writes is taken over, built and
  played by itself.
- A patched game keeps its own save and its own built game.

*Deutsch:* Entpacken, **`bright-dawn.exe`** starten (nur diese), die eigene
ROM ins Fenster ziehen, beim ersten Mal bauen lassen, dann **Play**. Einen Mod
spielst du, indem du danach seine `.xdelta` ins Fenster ziehst; eigene Mods
baust du über den Reiter **Silver Dusk**.

Keyboard: arrow keys, X = A, Z = B, S = X, A = Y, Q = L, W = R, Enter =
Start, Right Shift = Select. The left mouse button on the touch screen is the
stylus. Controllers work by button position, as on the DS. Escape (or a
controller's guide button): the menu, with the settings. F11 or Alt+Enter:
full screen. Tab: screens side by side or stacked. F12: whole-number scaling
or filling the window.

The game's save is kept in `saves` in the user data folder (below), with a
copy of it as it was before the last run that changed it (`.sav.backup`).

## Reporting a problem

*Report a problem*, on the launcher's Log page or in the pause menu
(Escape), opens the project's form for a report on GitHub with the version,
system, renderer, game code and built game or interpreter filled in, and the
folder of the logs. Every run writes a log, in `logs` in the user data folder
(`%LOCALAPPDATA%\SilverDawn` on Windows, `~/.local/share/silver-dawn` on
Linux): please attach it. Never attach the ROM, saves or other game files.
