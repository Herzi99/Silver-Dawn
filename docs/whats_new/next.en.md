<!-- What's new in the coming version, for players: shown by the launcher
after the update (tools/release/whats_new.py). One "- " line a change, under its group. -->

## Better

- The 3D resolution stays at To fit the window (the default) unless lowering it really helps: when the game runs too slowly, Silver Dawn lowers it a step, and now takes that step back if the game does not get faster. If Silver Dawn had lowered it for you (for example to 2x), it is set back to To fit the window once; a value you chose yourself is kept.
- The music keeps a steadier pace: if the sound ever runs out because frames come late, Silver Dawn keeps a little more sound ready so it does not happen again.
- The log now says how fast the game's sound played over each minute and how often it ran out, so a report about the music can be checked.

## Fixed

- Full screen at the first start: the picture now fills the screen right away; you no longer need to switch full screen off and on again (F11).
- Mods: Silver Dawn now always runs a mod's changed code. Before, some mod changes could still run the original game's code, which could crash with things like own bosses, speaking portraits or new Psynergy.
