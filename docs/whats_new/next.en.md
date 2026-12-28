<!-- What's new in the coming version, for players: shown by the launcher
after the update (tools/release/whats_new.py). One "- " line a change, under its group. -->

## New

- The compiler (about 95 MB) and, on Windows without Python, Python are downloaded once and kept, so the next setup downloads nothing.

## Better

- Update backups of the saves include the enemies fought and the training records, are named after the version updated from, and only the last 10 are kept.

## Fixed

- A mod that changes only data no longer shares the original's save: it has its own, made the first time as a copy, and the original's stays as it is.
- Errors and warnings (the save that cannot be read or written, the game that stopped, the question before quitting with unsaved play) now appear in Silver Dawn's own look, inside its window: a card of parchment over the dimmed game, chosen with the mouse, the keys or a controller, and without leaving full screen. When the game stops, the card has Report a problem and Open the log folder.
