<!-- What's new in the coming version, for players: shown by the launcher
after the update (tools/release/whats_new.py). One "- " line a change, under its group. -->

## New

- Handheld PCs: on a Steam Deck, ROG Ally or Ally X, Legion Go or MSI Claw the recommended settings are lighter (3D at 2x, or 1x with a weak graphics device, no MSAA, the frame rate Original, worker threads on, full screen on the handheld's own screen); the log names the device found. Settings you chose stay as they are.
- When your computer cannot keep the game at full speed for half a minute (not counting fast forward, pauses, loading or the first minute), the game says so once a run: the music is then stretched. Its button Use lighter settings shows which settings it would change and changes them only after you say yes, without a restart (worker threads at the next start). Settings, Graphics, Hint when the game runs slowly turns it off. Escape or a controller's Guide button holds the game and lets you choose its buttons with the arrow keys or the d-pad (Enter or A confirms, Escape or B closes).
- Backups of your save: before the game saves over your save, the save as it was is kept, with the date and time. Backups... on the Play page lists the last ten of the game chosen (the original and every mod each have their own), with the name, level and time played of each, and restores one after asking; your save as it is then is kept as a backup first. Not while the game is running.
- Screenshots: F4 keeps the picture of the window as it is shown, as a PNG file with the date and time in its name, in the screenshots folder of your user data, and says Picture saved. The key (or a controller button) can be changed in Settings, Controls, where a button also opens the folder.
- Record a video: F8 starts a video of the window with the game's sound, F8 again saves it in the videos folder (a WebM file that Discord and browsers play), and a message opens the folder. A red dot shows while it records; quality and longest length (5 minutes) are in Settings, Videos, and the key can be changed in Settings, Controls.
- The compiler (about 95 MB) and, on Windows without Python, Python are downloaded once and kept, so the next setup downloads nothing.
- Silver Dusk 0.2.15: with the after-the-end option enabled, the Endless Wall is in daylight after the credits, without lightning or random battles; the sea in front is free of ice. Also "Export as file package (for other patchers)" next to "Save patch", a list of mods made with Silver Dusk, and the emulator build tested after the end in NooDS too.

## Better

- First start: a short page, before the game is set up, asks how the game should be shown, a window or full screen (a window is suggested on a desktop, full screen only on a handheld), and the quality, Beautiful, Balanced or Fast (suggested by the graphics card and the handheld found). A desktop no longer starts in full screen the first time. Both can be changed later in Settings; an existing settings file is never changed by this.
- Controller buttons are shown as printed on your controller: A, B, X and Y on Xbox and most controllers, the four shapes on PlayStation, Nintendo's layout (A on the right, B at the bottom) and the Steam Deck's own, in Settings, Controls and in the launcher's hints. The glyphs are drawn by Silver Dawn itself. With a controller used last, the launcher's hint names its Start button, which now opens the settings as Escape does; with the keyboard, key names are shown as before.
- Smooth backgrounds (Settings, Graphics, on by default): skies, far landscapes, ground and battle backgrounds no longer show large blocks at high 3D resolution. They are made four times as large and smooth while the game runs, from your own ROM; characters, text and menus stay as they are.
- Update backups of the saves include the enemies fought and the training records, are named after the version updated from, and only the last 10 are kept.
- Errors and warnings (the save that cannot be read or written, the game that stopped, the question before quitting with unsaved play) now appear in Silver Dawn's own look, inside its window: a card of parchment over the dimmed game, chosen with the mouse, the keys or a controller, and without leaving full screen. When the game stops, the card has Report a problem and Open the log folder. Every page and card of the launcher, the first start and a setup needed again included, has this look.
- The American release (BO5E) runs as fast as the European one: as much of its game code is now built for your computer. After this update the game is set up once again, with either ROM.

## Fixed

- A long note at the foot of the game's window (such as the one about the settings set for this computer) now wraps onto more lines instead of running off the window's edge.
- A mod that changes only data no longer shares the original's save: it has its own, made the first time as a copy, and the original's stays as it is.
- The Djinn counter in the side column and the menu's Djinn tracker left out the Djinn that come with a member who joins (Rief's, Amiti's, Eoleo's, Sveta's and Himi's): they now count every Djinn the party has, as the game's own Djinn menu does, the same with both releases. On the title screen the side column no longer shows the Djinn and chest counters; they appear once a game is loaded.
- Game text language, Automatic now follows your computer's language (French, German, Italian or Spanish, else English); it was always English.
