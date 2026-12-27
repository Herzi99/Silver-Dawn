<!-- What's new in the coming version, for players: shown by the launcher
after the update (tools/release/whats_new.py). One "- " line a change, under its group. -->

## New

- Silver Dusk 0.2.13 is included: mods can now also be built for emulators and phones (project tab, target "For emulators / phone" or "Both"). That build keeps within a real DS's limits and was tested in melonDS, DeSmuME and NooDS.

## Fixed

- On Windows PCs with more than 61 processor threads, building the game or a mod no longer fails at the translation step: the builder now runs at most 32 jobs at once.
