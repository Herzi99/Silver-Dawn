# Playthrough check

`playthrough.py` plays a stretch of the game headless from a save and checks
each step: a repeatable test run through the game, station by station (a
save somewhere in the game and the steps to play from it).

    tools/playthrough/playthrough.py --binary build/silver-dawn \
        --rom path/to/BO5P.nds --save path/to/a-save.sav \
        --steps tools/playthrough/example_steps.json \
        --settings settings.txt --out run-1

Run it once with the European ROM (BO5P) and once with the American (BO5E),
from the same save: the save works with both releases. The ROM and the
save are only read; they are copied into a temporary user data folder,
which is removed afterwards. Do not commit the output folder: it holds
pictures of the game's screen and its sound.

The game libraries come from `--user-data` (default
`~/.local/share/silver-dawn`): `game/` for the European release,
`game/9bcb2552/` for the American, as the launcher builds them
(`silver-dawn-game.so`, or `bright-dawn-game.so` of releases before
v0.1.0-pre.470).

## The steps file

JSON with `steps` (played one after the other) and, optionally, `reload`
(the save the game wrote, loaded in a second run). The title's presses
that load the save's first file are made by the tool; the first step begins
at frame 1300, when the field is shown.

Each step has a `name`, its length in `frames`, the presses in `hold` (the
frames counted from the step's start) and what to `expect`:

| press | meaning |
| --- | --- |
| `a@10-14` | hold A from frame 10 to 14 of the step (a, b, x, y, l, r, up, down, left, right, start, select) |
| `touch:X,Y@F-L` | touch the touch screen at pixel X,Y |
| `wheel:X,Y@F-L` | hold the Psynergy wheel open, the pointer at window pixel X,Y (the window is 256 by 384); let go after L |
| `stick:X,Y@F-L` | push the left stick |

| expectation | passes when |
| --- | --- |
| `{"log": "pattern"}` | a line of the log written in the step's frames matches (`"anywhere": true`: any line so far) |
| `{"no_log": "pattern"}` | no line of the step matches |
| `{"screen": "shown"}` | both screens show a picture (not one colour) at the step's end |
| `{"screen": "moved", "min": 6}` | some picture of the step differs from its first |
| `{"screen": "changed", "from": F, "min": 6}` | the step's last picture differs from the one at frame F of the step |
| `{"screen": "back", "at": F, "max": 14}` | the step's last picture is near the one at frame F (a menu closed again) |
| `{"sound": true, "min": 20}` | the sound of the step's frames is not silent |
| `{"save": "newer"}` | the save kept after the run was saved more often than the one given |

A step with `"anchor": "pattern"` begins at the frame where a line of the log
matching the pattern is first written (from the start of the step before),
for instance `"a battle began"`: the step before ends there. The tool finds
that frame by a first run up to the end of the step before; the game plays
the same each time from the same save and presses, so the second run meets
it at the same frame.

A step with `"until": "pattern"` ends at the frame where a line of the log
matching the pattern is first written in it, `"after"` frames later (0 if
not given), and its `"frames"` are the most it may last: the next step
begins after it, and presses of the step after its end are left out. A
battle is played that way: pressing on (A every second) until
`"back on the field after the battle"`, however many turns its enemies
take, and the save follows. That frame is found by a run up to the step's
latest end, as for an anchor; the step fails when the line does not come.

Every step also fails on a line of the log that says the game stopped
finishing frames, or on an error. The table at the end lists the warnings
of the log and where the game's code ran in the interpreter (not natively)
most. `report.json` in the output folder has all of it; `step-NAME.png` is
a contact sheet of the step's pictures; `run.not-native.log` is the run's
not-native log, for `tools/gamebuilder/harvest_entries.py`.

Exit status: 0 when every step passed, 1 when one failed, 2 for wrong
arguments.

## Stations: a run through the whole game

`stations.py` holds the stations of a test run through the game, in the
game's order (the inventor's shop, the world map, Ouroboros, the alchemy
forge, the cloud path, ...): each a place (its area number) and the steps
played there. Load (party, HUD, the Psynergy wheel), quick heal, a cast from
the Psynergy wheel, the status and the menu, a walk (through a door or an
exit where the station has one), a battle where the place has enemies
(Attack, Psynergy, Djinn, until it is won), save, and load that save again.

    tools/playthrough/stations.py write steps/
    tools/playthrough/stations.py run --list my-stations.txt \
        --binary build/silver-dawn --rom-eu BO5P.nds --rom-us BO5E.nds \
        --settings settings.txt --out stations-1

The list is your own file (keep it, and the saves, out of the repository):
a line a station, its name, the save made there and a label for the table:

    tueftler    /path/to/saves/inventors-shop.sav
    ouroboros   /path/to/saves/ouroboros.sav   ouroboros-late

Every station is played with both ROMs from the same save, one run after
the other; `table.md` in the output folder has PASS and FAIL a station,
release and step, and each run's folder its report and pictures.
