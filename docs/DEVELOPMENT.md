# Development

How Silver Dawn is built, packaged and released, and how its tools are used.
Players do not need any of this: they download a pre-release (see the
[README](../README.md)).

## Pre-built packages

Every change is built and checked, but nothing is published by a push, not
even to `main`. A pre-release is made only when the owner asks for one (a
published Silver Dusk release counts as that: see
[Silver Dusk releases reach players](#silver-dusk-releases-reach-players-a-rule)): on
GitHub, *Actions*, *CI*, *Run workflow* on `main` (a `workflow_dispatch`
run). That run builds and checks `main` as a push does; if every check
passes, its release job publishes the packages it built on the repository's
Releases page, for Windows and Linux (64-bit), tagged `vX.Y.Z-pre.N` with the
run's number. A run asked for on another branch is checked, not published.
Builds that are not published say `dev` in their version. A package holds
one folder, `Silver Dawn`, with what a player needs and nothing else:
`silver-dawn` (the only program at the top), `README.txt`
(`tools/release/README.txt`), this project's licence, the licences of the
third-party code built into it (`licenses/`), `Silver Dusk/` with Silver
Dusk's mod kit, and `builder/`, with which the launcher sets the game up
(see below): the translator and the few headers the translated code is
compiled with. No ROM, no game data, and none of the tests, developer
documents or tools beyond the builder's. The release lists the packages'
SHA-256 in `SHA256SUMS.txt`.

An installed Silver Dawn updates itself (`src/app/self_update.h`): when the
launcher's check finds a newer release, *Update now* (under the list of
pages, and on Help & Info) downloads the release's package for the system
(`silver-dawn-<system>-x86_64`, or `bright-dawn-...` for releases from
before the name), checks its size and SHA-256 (GitHub's digest of the
asset, else `SHA256SUMS.txt`), unpacks it in `update.download` next to the
program, and moves its files into the program's folder: each file it
replaces is renamed to `<name>.old` first (a running program can be renamed
on Windows, not overwritten), and files of older packages the new one does
not have there (`bright-dawn.exe`, Silver Dusk beside the program) are put
aside the same way. Then the new program is started and the launcher
closes; the new program removes the `.old` files listed in
`update-old.txt` once it has started. A step that fails puts everything
back. *Update automatically* (Settings, Program; off by default) does it by
itself while the launcher's first page is shown. Saves, settings and the
game set up are in the user data folder and are not touched. In the user
data folder's `game/`, the launcher removes the game set up for mods that
are no longer among the games it knows (`games.txt`): a mod changed again
in Silver Dusk has new code, and a game library of its own, each time.

A pre-release's description starts with the state of the project
(`.github/release-state.md`: whether the game is playable, and what does not
work yet), then lists the big changes since the last pre-release, then how to
start (`.github/prerelease-notes.md`). `tools/release/release_notes.py` writes
it from the commits since the last pre-release's tag: each `Release-Note:`
trailer of a commit is one entry, a commit without one is listed by its
subject, and one with `Release-Note: none` is left out. Every run of the
checks shows in its summary the description a release made from it would
get; the changes listed are those since the last pre-release, however many
pushes to `main` there were in between.

For a post on Discord, `tools/discord_note.py` prints a short announcement
from the notes written for players: the version, the download link and three
to six short points. It reads `.github/release-notes-next.md` by default, a
file with `--notes`, or a published release's description with `--tag`
(`python3 tools/discord_note.py --tag v0.1.0-pre.436`).

The same entries are built into the program, for the launcher's page *What's
new*, shown once after an update with the changes since the version the
player had before (`src/ui/whats_new.h`). `tools/release/whats_new.py` writes
them at every build (one section a pre-release in the history, and one for
the build itself), so the CI build checks out every commit and tag. The page
groups them into new, better and fixed: an entry may name its group by
starting with `New:`, `Better:` or `Fixed:` (the release's description leaves
that word out); otherwise the group is guessed from its words. Entries for
developers only (tests, the project map, reverts, work in progress) are not
shown there.

Players read notes written for them in place of those entries, where there
are some: `docs/whats_new/next.<lang>.md` for the coming version (lang: `de`,
`en`, `fr`, `it`, `es`), with the groups as headings (`## New`, `## Better`,
`## Fixed`, or the same in the file's language) and a `- ` line for each
change. Write them before a release; a version takes them as they were at
its commit if they changed since the pre-release before it, so they need no
new name afterwards (a file `<tag>.<lang>.md`, such as
`v0.1.0-pre.71.de.md`, is used instead where there is one). The launcher
shows them in the player's language, else in English, else the entries from
the commits; versions skipped are merged.

Every release must keep working for players of both releases of the game,
Europe (BO5P) and USA/Australia (BO5E): the program is built from the
player's own ROM, so a release has no ROM in it, but the launcher's paths
(choosing the ROM, mods, mod packages and their updates, What's new in the
player's language, English for an English game) are checked for both before
a release is asked for.

### Mod packages and their updates

A mod package of Silver Dusk (`src/ui/mod_package.h`, `src/app/mod_install.h`)
is a `.sdmod` (zip of `mod.json` and the patches), or a folder or zip with
`<Mod>.sdmod.json` and the patches beside it. Its manifest names a patch for
each release (`"release": "EU"`/`"US"`, `"game"`, `"file"`, the SHA-1 of the
patch, of the clean ROM it applies to and of the patched ROM). Dropped on the
window (or chosen as a patch is), the patch whose release is the chosen ROM's
is applied to the player's unchanged ROM of that release (the chosen one or
one of the games known, checked by its SHA-1; it is only read), the result
checked against the manifest and written next to it as `<patch name>.nds`;
a mod without a patch for that release is refused with a line that says
which releases it has. The mod is remembered in `mods.txt` in the user data
folder (id, version, release, update source, name, ROM): the release it was
installed for is kept, and an update takes the same release's patch.

With the program's own update check (Settings, Program, Check for updates),
each installed mod with an update source is asked about: a GitHub source
(`https://github.com/<owner>/<repo>` or `github:<owner>/<repo>`) through the
API's newest release of the repository and its `.sdmod.json` asset, an
`https://….sdmod.json` directly. Nothing but those answers is downloaded
until the player clicks **Update** on the Mods page ("Update for <Mod>: x.y
to x.z"): then the patch (the GitHub release's asset of its name, else the
manifest's `url`, else beside the manifest) is downloaded over https only
(curl `--proto =https`, also after redirects), checked by GitHub's SHA-256
where it gives one and by the manifest's SHA-1, the mod's save copied to
`saves/before-<id>-<version>/`, the patch applied to the clean ROM and the
mod's ROM replaced in place (written whole first). The mod is then chosen
again: its save goes on with it as for a mod built again in Silver Dusk.

A mod of either release without a game library of its own plays with its
release's: a European mod with `game/silver-dawn-game.*`, an American mod
with the American game's (`game/9bcb2552/`), compared with that release's
code kept when the original was played (`game/release-code.bin`,
`game/release-code-BO5E.bin`); what the mod changed is interpreted.

A story patch (`"kind": "story"` in its manifest, made with Silver Dawn Story
Patch's Patch fertigstellen) goes on from the player's save of the original
game of its release: the Mods page offers *Continue from my save of the
original game*, which copies `saves/BO5P.sav` (or `BO5E-9bcb2552.sav`) to
the patch's own save (its save of before copied aside first; the original's
is never moved). Saves are kept one per program code, so which game a save
belongs to is known by its name: a save of any other game (a mod of Silver
Dusk's town builder) is refused, also in *Take over a save from...*, and the
original's save is checked too (`ui::original_save_problem`): one with a
flag set that only mods use (0x1000–0x13ff, 0x1c00–0x1dff) or standing in one
of the areas own towns are built in is refused.

Silver Dawn Story Patch is never part of a package: if the Silver Dusk
release the CI takes has the program (`SilverDawnStoryPatch.exe`,
`silverdawn-storypatch`), the package step takes it out. The Mods page
shows its button only when a `Silver Dawn Story Patch/` folder with it is
next to the program (a developer's own install).

### Silver Dusk releases reach players (a rule)

Every Silver Dusk release reaches players only inside a Silver Dawn
release. A published Silver Dusk release counts as the owner's request for
the Silver Dawn release that brings it: the scheduled workflow builds it and
publishes it automatically once all CI jobs pass. Before the owner publishes
a Silver Dusk release, the both-ROM checks run with Silver Dawn and that
Silver Dusk. The release job refuses to publish while a newer Silver Dusk is
out than the one it bundles. Otherwise Silver Dawn releases happen only when
the owner asks.

How it works:

- **The pin.** The CI workflow's `silver-dusk` job pins `sd_tag` and the
  sha256 of both archives (`sd_sha256_windows`, `sd_sha256_linux`). A run
  started by hand or by the schedule may be given another tag and its sums
  (the `workflow_dispatch` inputs `sd_tag`, `sd_sha256_windows`,
  `sd_sha256_linux`); without them the pin is taken. The job checks the
  release with `tools/release/silver_dusk.py resolve`: published, both
  archives there, each one's sha256 digest on GitHub equal to the sum given
  (a release without a valid digest fails the run), and notes with a list
  of changes. Both platforms' packages then download that one release and
  check each archive by its sum; `Silver Dusk/silver-dusk-version.txt` in
  the package, and the same file attached to the release, names it.
- **The notes.** The same job adds to `docs/whats_new/next.<lang>.md` (the
  launcher's What's new) and `.github/release-notes-next.md` (the release's
  description), for the run only, one line for every Silver Dusk release
  since the one the latest Silver Dawn release bundles: its points' titles,
  in English and German, and the English marked as such ("auf Englisch",
  "en anglais", ...) where a release has no German notes and in French,
  Italian and Spanish. A version the notes name already ("Silver Dusk
  0.2.15") gets no second line; a notes file unchanged since the latest
  release starts afresh, so its old lines are not repeated.
- **The guard.** The release job's first step,
  `tools/ci/check_silver_dusk_current.py`, refuses to publish while the
  latest published Silver Dusk is newer than the one the run bundles, or
  when a sum is not its archive's digest.
- **The schedule.** `.github/workflows/silver-dusk-updates.yml` looks every
  hour (and when run by hand), on `main` only, with
  `tools/release/silver_dusk.py decide`: when the latest published Silver
  Dusk is newer than the one the latest Silver Dawn release bundles (read
  from its `silver-dusk-version.txt`, or for older releases from `sd_tag` in
  `ci.yml` at its tag), it runs the CI workflow on `main` with that tag and
  its sums (`gh workflow run`; a dispatch made with the workflow's own token
  starts a run). Nothing is started while a release run is under way, nor
  again for a version whose run (named "Silver Dawn release with Silver
  Dusk vX") failed: fix it and run the CI workflow by hand. The run then
  publishes the pre-release under the same rules as one asked for by hand.
- **By hand**, as before: pin the new `sd_tag` and both sums in `ci.yml`
  and run the workflow on `main`, or give the tag and sums as the run's
  inputs.

Without a window: `silver-dawn --install-mod <package> <clean ROM>` and
`silver-dawn --update-mods <mods.txt> <clean ROM>`; with
`--mod-test-local-http` sources and downloads may also be `http://127.0.0.1`
or `http://localhost` (for tests with a local server only).

## Using silver-dawn

Start `silver-dawn` without anything else. It opens its launcher; the very
first time, its Play page asks for your ROM (it is remembered), and the game
is built from it (next section) on a card of the Play page, with the log
behind Details. When the game has to be set up again later (after an update
that changed the game key, or for a mod built again with changed code), the
launcher does it on the same card (see *When the game is set up again*). The
launcher is in a 4 by 3 window that is not resized: its
pages are listed down the left of its wooden board: Play, Build (building
the game again), Settings, Updates, Log (where the log is) and Debug. Play,
the first, shows what your save holds (name, level, time played, coins) and
the ROM, each on a strip of parchment, and the Play button below them;
Escape, or a click on the message bar, opens the settings. Every page is on
the game's settings menu (its wooden board, title ribbon, parchment strips
and message bar, the travel journal's parchment), and works with the mouse,
the keys and a controller: the arrow keys or the pad go between the list of
pages, the page and the message bar, starting on Play; Enter or the
controller's bottom button chooses. The pictures and the game's font are read from your ROM; nothing
of the game comes with Silver Dawn. Started with a ROM, it plays it at once,
built or not:

```bash
build/silver-dawn path/to/your-rom.nds
```

| Input | DS |
| --- | --- |
| Arrow keys | The +Control Pad |
| X, Z, S, A | A, B, X, Y |
| Q, W | L, R |
| Enter, Right Shift | Start, Select |
| Left mouse button on the touch screen | The stylus |
| Mouse wheel | On the field, opens the game's menu (as X); in it, down goes to the next page of its bar and up to the one before (as Right and Left) |
| Left / right mouse button in the game's menu or a battle | Left: on one of the game's icons or buttons a touch there, a drag the stylus's, elsewhere A (confirm); right: B (back); Settings, Game, *Clicks confirm in menus* (on by default). On the field, the world map and the name entry the left button stays the stylus |
| A controller | By position, as on the DS: the right face button is A, the bottom one B, the top one X, the left one Y; the shoulders and triggers L and R; the pad the directions, and the left stick too (on the field it walks, see below) |

These are the defaults. Settings, Controls binds another key or controller
button to each DS button: click the binding, then press the key or button.
A controller's buttons are shown there as printed on the controller used
last, or else on the one connected (`input/pad_glyphs.h`, from
`SDL_GetGamepadType` and, for the Steam Deck, Valve's vendor and product):
A, B, X and Y in their colours (Xbox, and any controller of no known kind),
the four shapes (PlayStation), Nintendo's places (A on the right, B at the
bottom), the Steam Deck's letters and back buttons. The glyphs are simple
shapes the program draws (`menu::pad_glyph`), no maker's art. The launcher's
hint beside Play shows the Start button's glyph when a controller was used
last (Start opens the settings as Escape does); the keyboard's names stay
as they were.

*Left stick: analog walking* (Settings, Controls; on by default): on the
field, the left stick walks in any direction, from the game's walk to its
run by how far it is pushed (a dead zone of 20%, the run at 90%). It uses the
game's own walk to a point, the walk a touch leaves behind
(`src/game/stick_walk.h`). Where the game's field control does not run (menus,
text boxes, events, battles) and on a ladder (the climb reads the d-pad;
a walk to a point would take the character back down) the stick is the
d-pad; on a ladder a stick within 45° of straight up or down is pure Up or
Down. A climb starts only when the character, held against the ladder,
faces straight at it, and the game shows no ladder before that: so a stick
within 30° of straight up or down that is held against something (the
character stopped, or sliding along it, for two of the game's frames) walks
straight up or down, as the d-pad does, until the stick leaves that cone,
is let go, or the walk goes freely again. A stick a little to one side then
climbs, and does not slide past the ladder; the cost is that against a wall
such a stick stops, as the d-pad does, and slides along it only when pushed
more than 30° to the side. The d-pad, keys and the
stylus win over it; B with it runs. Its limits: the slowest pace is the
game's walk; another button held (A, for example) stops the walk while it is held,
as in the game; the European and the American release (BO5P and BO5E,
version 0) only, with others the stick is the d-pad. `--stick X,Y@F[-L]` pushes it in a scripted
run (percent, -100 to 100).

*Party walks behind* (Settings, Game; 3 by default, Off, 1, 2 or
3): on the field the front row of the party walks behind the leader, as in
the earlier Golden Sun games (`src/game/party_follow.h`). The DS has neither
the time nor the memory for it, so it is the program's: the machine runs it
right after the field's per-frame function returns (`Machine::CallHook`),
before the frame is drawn, and it calls the game's own functions
(`Machine::call_guest`) to make each companion into a free townspeople slot,
then sets its place on the leader's trail, its facing and its animation
(STAND, WALK, RUN) every frame. A companion the game puts into a scene
itself is not drawn twice. On the world map too (there is room for their
textures); on the ship they are hidden, and come out at the leader's place
ashore. The European and the American release only.

The game's addresses that Silver Dawn's own features use (the quick heal,
the Psynergy wheel, the party walking behind, the stick walk, the trackers,
the enemies' HP, the encounter rate, the practice battle, the menu wheel,
more memory and texture room) are kept for each release in tables:
`src/game/release.h` for the game's state and the field, which several
features share, and a feature's own (`kEurope`, `kUsa`) for the rest. The
American release's were found by matching the code around each European
address in both programs (the same instructions, a little lower in
memory). For the Japanese release (BO5J) none are known: there these
features stay off.

Escape, or a controller's guide button, pauses the game and opens its menu:
continue, the settings, report a problem, back to the launcher, quit. A key
and a controller button of their own can open it too (*Open Silver Dawn
menu*, Settings, Controls; `ui::opens_menu`): none by default, but on a Steam
Deck the back button L4 (`paddle2`), as Steam keeps the Guide button in Game
Mode. The Deck is known before the settings are read (`app::steam_deck_here`:
SteamDeck=1, or a controller of the Deck's own, 28de:1205), so that its
default goes into a new settings file and one of before; `SD_PAD_STYLE=deck`
says so for tests. F11 or Alt+Enter switches
full screen, Tab puts the screens side by side or one above the other, F9
shows the touch screen alone or goes back (a binding of Settings, Controls),
F8 records a video clip (below), F12 switches between
whole-number scaling and filling the window. The title bar
shows the game's frames a second (the console's rate is 59.83) and the
pictures shown a second.

*Screen filtering* (Settings, Picture) says how the screens are scaled to the
window. With *Sharp
pixels, smooth edges*, the default, each DS pixel stays a crisp block, every one the same size,
with the edges between them softened over one window pixel: the look of
melonDS's display. The screen is enlarged without smoothing to the next whole
multiple of its size, then smoothed (bilinear) down to the window, both by the
graphics hardware. A picture of the graphics hardware made at more pixels than
the window has for it (8x in a 1080p window) is made smaller by averaging the
pixels each window pixel covers, for smooth edges without stairs.
*Smooth* is plain bilinear, *Sharp* plain nearest. The
textures of 3D scenes are separate: sharp, as on the DS, unless *Textures in 3D
scenes* (Settings, Graphics) is set to Smooth (bilinear: four texels mixed)
or N64 (3-point: the N64's filter, three texels mixed), with the processor or
the graphics hardware, each texture wrapped as it asks and never mixed with
its neighbours in the atlas, nor across a polygon's seam (below); polygons
drawn without perspective, as a game draws its HUD in 3D, keep their texels
either way.

*Recommended settings* (`ui/recommended_settings.h`): at the first start of
a version that recommends anew (`program.recommended` below
`recommended::kVersion`), the program looks at the display the window is on
(its desktop mode), the Vulkan device (the MSAA it takes, its type and its
memory) and vsync, and sets what suits them, for each setting still at its
default or at an earlier version's default (never one the player changed,
nor one the command line sets for the run): on a display
1.5 times as wide as high or wider the side column, else the large touch
screen; widescreen as wide as the room the touch screen has (beside the
column: a 16:9 display has none, 21:9 has 16:9); the Widescreen HUD wide;
filling the window; the window as large as fits nine tenths of the display's
width and 85 hundredths of its height, in whole times the DS's size; MSAA
4x, 2x on an integrated device or one with less than 2 GB, none on llvmpipe,
at most what the device takes (the frame rate stays Original for now: the
3D drawn between the game's pictures still makes figures flicker). The log
says what was chosen and why. The settings the program set itself are kept
in `program.set_by_program` until the player sets one. On a computer too
slow for them (`recommended::StepDown`: below 57 frames a second for five
seconds of play in a row, not the first ten seconds, not with the menu open,
held or fast), it turns off the frame rate above the game's and MSAA, then,
the next times, lowers the 3D resolution a step (To fit the window: to the
step below the one in use, at most 3x; then down to 2x), ten seconds apart,
only where the program set them or they are at their defaults, and says so
once at the foot of the window. Settings, Picture, *Recommended settings* sets
every picture and graphics setting anew (the rest to their defaults; full
screen stays), after asking. On a handheld PC (`ui::handheld_name()`, from
the firmware's product name: `/sys/class/dmi/id/product_name` and
`sys_vendor` on Linux, `SystemProductName` and `SystemManufacturer` under
`HKLM\HARDWARE\DESCRIPTION\System\BIOS` on Windows: Steam Deck
Jupiter/Galileo, ROG Ally RC71L, Ally X RC72LA, Legion Go 83E1, Go 2
83N0/83N1, Go S, MSI Claw) the recommendations are the light profile
(`recommended::light_profile`: 3D at 2x, 1x on a device that is a program or
has less than 1 GB; MSAA off; frame rate Original; worker threads Auto) and
full screen; an install from before (`program.recommended` below 5) takes
them once, for the settings still as the program had them. Below 57 frames
a second on average over 30 seconds of normal play (`recommended::SlowHint`:
not fast, held, with the menu open or loading, not the first minute of the
run) the game says once a run that the music is stretched, with a button
that offers the light profile and asks before it changes anything (worker
threads take effect at the next start); `graphics.slow_hint` turns it off.
`SD_SLOW_HINT=SECONDS[,ask][,focus]` shows it at that second, for tests (`focus`: held for the keys at once, as after Escape). Escape or a controller's Guide button while it shows holds the game and gives its buttons to the keys and the controller (`ui::recommended::SlowHintButtons`, the menu's page `MenuPage::SlowHint`): the arrows or the d-pad move the focus, Enter, Space or the bottom face button press it, Escape, Backspace, the right face button or Guide close it. At the first
start (no `settings.txt` before it: `program.first_choices` is then "due";
a file of before never has it, and is never changed by it) a desktop starts
in a window, not full screen, and the launcher shows, once the game is set
up, a page of two choices (`recommended::apply_first_start`): a window or
full screen (preselected: full screen only on a handheld) and the quality,
Beautiful (the recommendations), Balanced (3D at most 3x, MSAA at most 2x,
frame rate Original) or Fast (the light profile), preselected by
`recommended::suggested_quality`; taken as the program's, so a slow
computer may still lower them. `--launcher-page first` shows it. With the large touch screen, the top screen's
small picture never covers a touch screen that shows neither the field nor
a battle (the name entry, the menus, the story's pages, as the game's own
scene tells them, `game::MenuWheel::shown`): it goes
beside it where the window has room, else the two are laid out one above the
other (`gfx::LayoutOptions::bottom_2d`).

The settings are kept in `settings.txt` in the per-user data directory
(`%LOCALAPPDATA%\SilverDawn` on Windows, `~/.local/share/silver-dawn` on
Linux), a text file with each setting described. Every run writes a log to
`logs/` there, keeping the last ten: the system, the settings, what was done
and how the run ended, including a crash (where it happened, in the program
and in the game's code) or the game not finishing a frame for 10 seconds.
With the built game, `logs/not-native-` and the same time lists where the
game's code ran in the interpreter instead of natively, the most
instructions first, with the instruction and why (no translated code starts
there, or its overlay was not in memory): the places still to work on. At
its end it counts the frames whose 3D the graphics hardware drew and the
frames the processor drew instead, with the reason. It is
written about once a minute and when the game ends.
Please attach it when reporting a problem: *Report a problem* (the
launcher's Help & Info page, or the pause menu) opens the bug form on GitHub with the
version, system, renderer, game code and built game or interpreter filled in
(`src/ui/problem_report.h`), and the logs folder. `--log-level debug` (or Settings,
Advanced, Log) records more.

The launcher's *Updates* page says whether a newer release is out. When the
launcher starts, a release build (version `x.y.z-pre.N` or `x.y.z`) asks
GitHub's API for the releases with the system's curl (`src/app/update_check.h`;
the list is read and compared in `src/ui/update_check.h`, which
`bd_tests` checks); a release is newer than its pre-releases, and drafts and
tags without a version are left out. The check is asked once each time the
program starts (`App::update`, kept while the game is played), and is on by
default. curl runs as a process of its own, so the launcher shows at once and
never waits for it; without a network the check fails without a message, with
one line in the log. When one is newer, the first page's message bar says so
and leads to the page, which opens the release's page on GitHub; and a popup
on the first page, in the launcher's look (parchment in a brown frame),
shows the new version, the start of its release notes (`ui::notes_start`:
some lines, without Markdown) and three buttons: *Open the download page*,
*Later*, and *Skip this version*. Skip keeps the version in the settings
(`updates.skipped_version`), and that version, or an older one, is not shown
in the popup again; a newer one is. The popup is shown once per start of the
program (`ui::UpdateOffer`), not each time the first page is shown, and
waits until the first page is. Escape, or the controller's right button, is
Later. Nothing is downloaded or installed but the list, and nothing is sent
but the request. A build from the source tree (`-dev`) does not ask by
itself; *Check now* shows it the newest release. The switch *Check for
updates* (`updates.check`) turns the check at start off.

The sound (`src/audio`) is mixed in 32-bit floating point at 48,000 samples
a second and handed to SDL a frame at a time (`src/app/audio_out.h`). The
console's sound hardware (`src/nds/sound_hardware.h`) puts out 32,728 samples
a second; a windowed-sinc resampler (`src/audio/resampler.h`: 32 taps, a
Kaiser window, its cutoff at 95% of the lower Nyquist frequency) brings them
to 48,000. Two settings choose what is taken from the hardware.
*Sound quality* (`sound.quality`, `--sound-quality`): *Enhanced* (the
default) keeps the mix at full precision; *Original* rounds it to 10 bits,
as the DS does. *Interpolation* (`sound.interpolation`, `--interpolation`):
how the game's sampled sounds go from one sample to the next, in melonDS's
ways (`src/nds/sound_interpolation.h`, adapted from melonDS's `SPU.cpp`,
GPL-3.0-or-later): *None* holds each sample until the next, as the DS does;
*Linear*, *Cosine*, *Cubic* (the default) and *Gaussian* (the SNES sound
unit's filter) go smoothly, by where each channel's timer is between two
samples, one or two samples late. They give the same levels as melonDS from
the same samples (checked against its code on 20 million cases). Original
with None is the DS's own 10-bit output. The 10-bit output, the capture
units (which the game's echo plays back) and every register are the same
whatever the two settings are: the mix for the speakers is made beside them
(`bd_tests`: `sound_enhanced_output_leaves_what_the_ds_makes_as_it_is`). On
the opening's music Enhanced and Original are as loud (RMS 0.142 and 0.137),
with the same envelope. Mixing costs about 0.07 ms a frame; interpolation
about 0.08 ms more with all 16 channels playing. `--record-sound FILE` keeps the
mix (16-bit, 48,000 a second).

Replacement music plays Ogg Vorbis files in place of the game's music. Put
them in the `music` folder in the user data folder (made at start; *Settings*,
*Sound*, *Music folder* opens it), named after the piece
they replace: `SEQ_MAINJ2.ogg` (or `MAINJ2.ogg`, in any case). The log names
each piece of the game's music as it starts ("SEQ_MAP1 (the game's own) on
player 0"), from the names in the ROM's sound archive (`src/rom/sdat.h`); the
sequence the game asks for is told by its events, which are the same bytes as
in the archive (`src/audio/music_replacer.h`). A file loops where its tags
say (`LOOPSTART`, and `LOOPLENGTH` or `LOOPEND`, in samples, as many music
tools write them), or as `music.ini` in the folder says, or else from its end
to its start; the loop is exact to the sample and need not be where the
game's own music loops. `music.ini` can also name other files and set a
volume (`src/audio/music_pack.h` has the format):

```ini
[pack]
volume = 90            ; percent, for every track

[SEQ_MAP1]             ; or [MAP1]
file = overworld.ogg
loop_start = 1:02.5    ; minutes:seconds, 62.5s, or a sample number
loop_end = 3:10
loop = yes             ; no: once, then silence
volume = 80
```

While a file plays, the game's sequence still runs, note for note, at volume
0, so everything the game reads of it (which players play, their ticks, the
variables a sequence sets) is as before. The file starts, pauses and stops
with the sequence, and follows its player's volume and fader (the game's
fades) and the master volume; a sequence that ends by itself (a fanfare) lets
its file play to its end. After a jingle the game plays the music from before
it again and skips it forward to where it was (a command to skip ticks); the
file then goes on from where it was when the game stopped that sequence, not
from its beginning (with no such place, from its beginning). After a battle
the game starts the field music from its beginning, and so does the file.
The game's tempo changes and what it does to single tracks do not reach the
file. A file at full scale plays at its own level
under the player's volume: the game's own music reaches 0.7 to 0.9 of the
console's full scale (RMS about -15 dB, measured on the opening's music),
about what music files are made to. *Replacement music* (`sound.music_pack`,
`--no-music-pack`) switches it off; *Replacement music volume*
(`sound.music_volume`) sets its level. Files are decoded as they play by
stb_vorbis (`third_party/stb`).

The setup at the first start and the settings' Sound chapter offer the music pack: *Download*
fetches a ZIP archive of such files from Google Drive and puts
it in the music folder (`src/app/music_download.h`). At the first start, the music pack
is downloaded together with the build, where the music folder has no music
in it yet. curl downloads it into
`music.download` in the user data folder; Windows's tar, or elsewhere
Python's `zipfile` (or `unzip`), unpacks it there. The music is the folder
nearest the top of the archive with an `.ogg` file or `music.ini` in it. A
music folder with files in it already is kept as `music.before-pack`. A web
page in place of the archive (Google Drive's answer when the file is not
shared with everyone, or was downloaded too often) is reported as such. The
link is `kMusicPackLink` in `src/ui/music_download.h`: a Google Drive share
link (`https://drive.google.com/file/d/<id>/view?usp=sharing`), which is
turned into the file's direct download. It is empty until the pack is made,
and the button then says that the pack is not available yet. Set
`kMusicPackSha256` there too to have the download checked.
`--music-pack-url URL` (a Drive link, `https://` or `file://`) tries a pack
before its link is in.

### Video clips (F8, `--record`)

*Record a video* (F8; a key or controller button of Settings, Controls)
starts a clip of the window and the game's sound, and ends it; it is saved
in the user data folder's `videos` as `Silver Dawn YYYY-MM-DD HH-MM-SS.webm`,
and a toast says so, with a button that opens the folder
(`src/app/clip_recorder.h`). While it records, a red dot and the clip's time
show in the window's corner; like the toast, the speed's mark, the notes and
the debug overlay they are drawn after the picture is taken, so they are not
in the video (the Psynergy wheel and the menu are). Settings, Videos: the
quality (Normal or High: the bit rate, and the most the window's height may
be before the picture is halved, 1080 or 2160) and the longest a clip runs
(5 minutes by default; then it ends and is saved by itself), and the folder.
For tests, `SD_CLIP_AT=START,END` presses the hotkey at the game's frame
START and again at END, as a player does.

A clip is a WebM file: VP9 pictures (libvpx, in its real-time mode, a key
picture every two seconds) and Opus sound (libopus, 48,000 a second, stereo),
both free of royalties under the BSD-3-Clause licence, which browsers,
Discord and video players play (`src/media/clip_encoder.h`; the file is
written by `src/media/webm_writer.h`). It runs at real time, a picture each
slot of the game's frame rate (59.83 a second) by the clock: fast forward is
recorded as it is shown, a pause (the menu) as its picture and silence. The
game's sound of each frame, as played, is laid where it was played; pauses
are filled with silence (`src/media/clip_plan.h`). Encoding runs on a thread
of its own and the game never waits for it: where it falls behind, a picture
is left out and the clip steps down, to a faster setting of the encoder,
then to 30, 20 and 15 pictures a second, which the log says.

`--record FILE` records a clip as the key does, from the first frame (or
`--record-from N`) for `--record-seconds S` (or until the game ends), and
then ends the run; with `--unthrottled` the game's frames are the clock, so
that a test records the game at its own speed. For example, a field of 768
by 576 without a window (`SDL_VIDEODRIVER=offscreen`):

    silver-dawn --windowed --bottom-only --scale 3 --unthrottled \
      --record clip.webm --record-from 1200 --record-seconds 10 game.nds

The encoders are taken as installed: on Linux `libvpx-dev` and
`libopus-dev`; on Windows vcpkg's `libvpx` and `opus` for
`x64-windows-static`, with `-DCMAKE_PREFIX_PATH=<vcpkg>/installed/x64-windows-static`.
`-DBD_VIDEO_CLIPS=AUTO` (the default) builds with them where found and
without clips where not (the key then says so), `ON` requires them (the
release packages), `OFF` leaves clips out.

To find out what makes a frame slow, switch on the *Frame log* on the
launcher's Debug page (or start with `--frame-log`). From the next start of
the game, `silver-dawn-frames.csv` next to the program has a line for each
frame: the time of each part in microseconds (the game's code, the geometry
engine, making the scene, the 2D engines, each upload and pass for the
graphics hardware, the screen filter, present and the waits), which add up to
the frame's time; the polygons, textures and bytes sent; and what the frame
had (3D on which screen, a display capture, outlines, edge smoothing, fog,
the 3D resolution). Its first line names the graphics hardware and its
driver, the window, the 3D resolution, the screen filter and the mode; its
end, the average and the 95th percentile of each column, and the costliest
one. In the normal mode the times are the processor's own: the graphics
hardware's work is waited for where the program waits for it (mostly at
present). *Sync mode* (or `--frame-log-sync`) waits for the graphics hardware
after each of its passes, so that each has its real time, and the game runs
slower. The Debug page opens the folder the file is in
(`src/debug/frame_log.h`).

The Debug page has more tools, all off by default; each starts with the
next game. Its hotkeys are bound on the Controls page (keyboard defaults in
brackets) and work only while their setting is on.

- *Pause and step*: Pause (F5) holds the game after the frame being run;
  Step (F6) runs exactly one DS frame and holds again; Resume (F7) runs on.
  While held, nothing of the emulated machine runs (game code, timing,
  sound, input); only the window is redrawn, so the menu, the overlay and
  the capture hotkey still work (`src/debug/frame_stepper.h`).
  `--pause-at N` holds after frame N; with `--step-count M` it then takes M
  single steps by itself, each shown (and written with `--capture-every 1`),
  and runs on. Without `--step-count` the hotkeys go on from there.
- *Frame overlay*: a few lines at the window's top-left corner, drawn after
  the screens and the `--capture` pictures, never into the game's screens:
  the frame number, the host's time for the last frame, its three costliest
  frame-log parts in ms and the GPU's name (F3 shows or hides it;
  `src/app/frame_overlay.h`).
- *Capture this frame* (F2; F8 until video clips came, moved from it once
  in a settings file that still has it): writes the picture shown and that frame's
  frame-log row to `captures/frame-N.bmp` and `frame-N.csv` in the user data
  folder (never next to the program or in the repository).
- *Performance report* (or `--perf-report FILE`): at the end, one JSON file,
  `silver-dawn-performance.json` next to the program, that Claude can read
  (`src/debug/perf_report.h`). It runs the frame log's timing without
  writing the CSV; with `--frame-log-sync` (sync mode) the GPU's passes are
  timed too.
- *GPU workarounds* (on by default): see the known GPU issues below. Off,
  none is applied, to check whether one is still needed.
- *Dump assets* (`debug.dump_assets`: off, textures, sounds or both;
  `--dump-assets WHAT`): writes what the game uses, as it is first used, to
  `dumps` in the user data folder (`src/debug/asset_dump.h`; *Open the dump
  folder* opens it). The files are made from the player's ROM: they stay on
  their computer and never go in the repository or an issue.
  - `textures/<hash>_<w>x<h>.png`: each 3D texture as the polygon renderer
    decodes it for a scene, with its alpha (PNG by stb_image_write,
    `third_party/stb`). With the processor drawing 3D, a scene is made of
    each frame as well, only for its textures.
  - `sounds/<hash>_<rate>hz.ogg`: each sampled sound a sequence's note
    plays, decoded from main memory (8-bit, 16-bit or ADPCM; `src/nds/wave.h`)
    at its own rate, with its loop in `LOOPSTART` and `LOOPLENGTH`. A rate
    below 8,000 is held to a whole multiple of it, for the encoder.
  - `music/<name>.ogg`: each sequence (music, and sound effects that are
    sequences), recorded from the sound hardware's channels its notes are on
    (`SoundHardware::on_channels`), as heard (full precision, with the chosen
    interpolation), at 32,728 samples a second, from its start until it
    stops, at most 5 minutes; silence at either end is cut. It is named as
    in the sound archive, the name a replacement file takes. A sequence
    whose music is replaced plays silently and is not recorded: switch
    *Replacement music* off to dump it. Sounds the main program plays on
    channels of its own, outside sequences, are not recorded.
  Ogg Vorbis files are encoded (quality 0.6) by libogg 1.3.5 and libvorbis
  1.3.7, which the build downloads like SDL (pinned, SHA-256 checked) and
  compiles from their sources (`bd_vorbis_encoder`). A thread of its own
  writes the files, so the game does not wait for the encoders; a file that
  is there already is not written again. Off, the hooks are not set and
  nothing changes.

The overlay, the capture hotkey and the report time the frame as the frame
log does: with one of them on, the frame waits for the swapchain before it
is presented, as with the frame log. With all of them off, the game runs as
before, the same pictures and the same pacing.

The report starts with `"summary"`: a few lines of text, then the verdict.
The sections that follow are `system` (the OS and its version, the processor,
its cores and threads, the memory, the build type and commit), `gpu` (the SDL
GPU backend, the GPU's name, vendor and device IDs, integrated or discrete,
the driver's name and information, its version decoded by vendor (NVIDIA's
10.8.8.6 bits, Intel's 18.14 on Windows, else major.minor.patch, as Mesa and
AMD) and the Vulkan API version, the device-local memory, what SDL reports,
and the fallbacks taken at start with why; on Direct3D 12 and Metal, what SDL
reports only), `known_gpu_issues` (the entries matched and the workarounds
applied), `settings` (scale, 3D resolution, widescreen and its HUD, which
renderer draws the 3D and each screen's 2D, filter, textures, window size,
full screen, vsync and the present mode), then `timing`: for `total` and each
frame-log column the mean, median, 95th and 99th percentile and maximum in ms
and its share of the host's time; the 20 slowest frames with their 3D
screens, renderer path and polygon and vertex counts; the spikes (runs of
frames above 1.5 times the median) with what changed as each began (a
renderer path switch, a new scene, new textures in the atlas, new render
targets, a capture) and the column that grew most; and `gpu_problems`:
device lost, GPU failures, fallbacks and known issues matched, with their
frame. The verdict names the
column with the largest share and the one with the worst 99th percentile,
and says whether the time is the processor's or a wait on the graphics
hardware (or the display, with vsync). The report holds no ROM data, no
pictures, no game text, no user or host name and no path.

To send a report to Claude: switch on *Performance report* (and, for the
GPU's own times, *Sync mode* with the frame log), play the part that is
slow for a minute, close the game, and paste the file (or attach it to an
issue). Say what was on screen.

Known GPU issues (`src/debug/gpu_info.cpp`, `known_gpu_issues()`) is a table
of data: a vendor ID, a device ID range, a part of the driver's name, the OS,
a driver version range (compared as decoded), the problem, and the
workarounds (the processor draws the 2D, or the 3D; vsync on). At start the
running GPU and driver are matched against it; each match is written to the
log and the report, and its workarounds are applied unless *GPU workarounds*
is off. An entry is added only when a report proves the issue; the table is
empty for now.

Silver Dawn draws through Vulkan where the computer has it, and through the
system's own renderer (Direct3D on Windows, OpenGL elsewhere) where it does
not: *Drawing* (Settings, Advanced) or `--renderer system` chooses the latter.
The log says which one is used. With Vulkan, the graphics hardware also draws
the 3D scenes, at *3D resolution* (Settings, Graphics; `--3d-resolution`)
times the DS's, by default the least that fills the screen as shown; *3D
drawing* or `--3d processor` has the processor draw them as the DS does,
256 by 192, and it does where the graphics hardware cannot. The graphics
hardware then draws the two 2D engines' pictures too, as the processor would,
except in frames where a display capture needs the processor's; *2D by the
processor* (the launcher's Debug page) or `--processor-2d` leaves them to the
processor, and `--check-2d` has the processor draw them as well and logs the
frames whose pictures differ. Either way the 3D layer is moved across by
background 0's scroll (BG0HOFS, nine bits with a sign; its scroll down does
nothing), line by line, as the DS moves it (GBATEK; melonDS's
`GPU3D::GetLine`): the 3D picture is 256 pixels of a ring of 512, so a
screen pixel x shows the picture's x + scroll where that is 0 to 255, and
the 3D layer is empty elsewhere (the layers under it show), never repeated.
The processor moves its picture so (`DisplayEngine::draw_3d`, and in a
capture of the 3D, `Display::capture_line`); the graphics hardware moves its
scene so in `compose.frag` (`scrolled()`), the scroll of each line kept by
the main engine as its lines are drawn or recorded
(`DisplayEngine::scroll_3d`, `Display::ScreenFill::scroll_3d`,
`CaptureRecipe::scroll_3d`), scale times as many of its pixels above 1x. In
widescreen the wide scene moves whole (see *The 3D layer's scroll in
widescreen*, below). In the scenes looked at (the opening, the field and a
battle on the cave save; Saha Town, the world map and a battle with
Psynergy on the Saha Town save) the game never moves the 3D layer (the
register was logged on each line); the one function of its code that
writes the register by its address (0204FD7C) is called only by the event
scenes of overlays 80, 82 and 84, to set it to 0. Above 1x,
*High-resolution coordinates* (Settings, Graphics; on by default) places
vertices between the DS's pixels, as the geometry engine computes them, so
that slowly moving models do not jump from pixel to pixel; polygons drawn
without perspective (message boxes, menus) stay at whole DS pixels, so that
their parts still meet. *Outlines*
(Settings, Graphics; `--edge-marking`) sets the outlines the game asks for
around 3D models (edge marking), in the game's colours: *Original
thickness* (`original`, the default) keeps them one DS pixel wide, so N
pixels wide at N times the resolution; *1 pixel* (`pixel`) makes them one
pixel wide at any resolution; *Off* (`off`) leaves them out. Above 1x they
are drawn from the triangles' own pixels, as wide on every side and soft on
their inner side, and the game's smoothing of polygon edges (anti-aliasing:
the DS blends a polygon's edge pixels by how much of them it covers) is
left out. *Anti-aliasing* (Settings, Graphics; `--anti-aliasing`: `off`,
the default, `msaa2`, `msaa4` or `msaa8`) smooths those edges in its place
with MSAA, above 1x and in widescreen (at 1x without widescreen the DS's own
smoothing is drawn, as the game asks): the scene's colours are drawn a
second time into targets with 2, 4 or 8 points a pixel (`msaa_colour_` and
the rest in `hardware_3d.h`), and resolved (averaged) into the scene's
colour target. The depths and polygon numbers stay as one point a pixel
draws them, so fog and outlines are as without it. The numbers' alpha (1
where an opaque polygon is drawn) is resolved too, into `coverage_`: how
much of each pixel opaque polygons cover. Compose puts such a pixel over
the 2D below it by that much (`covers()` in `compose.frag`), where the DS's
rule would put a pixel of the 3D in whole, so that a model's edge is smooth
over a 2D background too. A device without the count asked for gets the
nearest it has (a software Vulkan device has 4x alone), and the log says
so. The 2D stays sharp. In battles the 3D reaches the screen through a
display capture at the DS's resolution, so MSAA changes little there.
*Widescreen (3D)* (Settings, Graphics: *Automatic*, the default, *Off*,
*16:9*, *16:10* or *21:9*; `--widescreen` for 16:9, `--widescreen 16:10`
for 16:10, `--widescreen auto` for Automatic) shows the touch screen (the bottom screen) with the 3D scene at that
aspect with the graphics hardware: the scene goes on 43 DS pixels further
on each side at 16:9 (342 across), 26 at 16:10 (308 across, for screens
of 16:10 such as the Steam Deck's), the 2D picture stays 256 by 192 in the
middle, and the top screen always stays 4:3 (also when the game puts its
3D scene there); the stylus touches the
middle (and the HUD's moved icons, below). A settings file of an older
version that has the setting `on` is read as 16:9.
*Automatic* (Silver Dawn) makes the aspect from the window: the side is
the width the arrangement leaves the touch screen at the window's height
(`gfx::fill_side`: all of it alone; beside the top screen or the side
column, the rest), in whole DS pixels rounded down, from 0 (4:3) to
21:9's 96 (`nds::kWidestSide`, as far as the sides are drawn), as the
aspect `nds::wide_aspect_with_side` (256 plus two sides to 192, so that
`side_columns` gives the side back). `GameScreen::settings_stale` makes
it anew when the window's size changes (a resize, full screen), as when a
setting does; the window itself is made as for 16:9. Filling the window,
the touch screen is stretched by what its whole DS pixels leave of the
width (`LayoutOptions::fill_width`, under a DS pixel at each side), and
the side column takes the width the touch screen leaves, down to a
quarter of the DS's width (`kSideColumnLeast`), so that the screens meet
the window's edges. Past 21:9 (a 32:9 window with the touch screen alone)
or narrower than 4:3 there are bars at the sides or above and below.
Every widened size and test comes from the one aspect value
(`nds::WideAspect`): a side is a whole number of DS pixels at every scale
(`side_columns`, the aspect's exact side rounded up: 43 at 16:9, 26 at
16:10), so the picture is 256 plus two sides across times the scale (342
and 1368 at 1x and 4x at 16:9, 308 and 1232 at 16:10), the DS's 256
columns are its middle pixel for pixel as at 4:3, and an element at the
DS screen's edge moved by a side is at the wide screen's edge exactly (an
aspect a little wider than 16:9 and 16:10, by less than one DS pixel at
each side); the views of the box test, the position test and the cut are
an eighth past the picture (1539/1024 of w at 16:9, 693/512 at 16:10; the
picture shows 171/128 and 77/64). The processor draws 44 columns at each side,
as many as the widest aspect needs; 16:10 shows the 26 nearest the screen. Where the processor draws the 2D (battles), the
2D goes on at the sides too: a battle's backdrop shows more of its picture
(the game keeps all 512 columns of it in main memory and puts 256 of them in
video memory as it scrolls; `DisplayEngine::streamed_source` finds it there),
another background goes on through its matrix or its map (a map 256 across
starts again), a bitmap that shows a display capture goes on with the
capture's own sides, a fixed one has nothing there (but see *plain*
below), sprites that reach past the screen's edge go on, and a flat 3D band
across the whole screen (the battle log) is made longer, its texture not
stretched. A background is fixed to the screen (`DisplayEngine::fixed_at_sides`)
if it is tiled, 256 across and not scrolled across (a text box), or 256
across through a matrix that neither turns it nor makes it larger across,
repeated, with its left edge at the screen's (a menu's picture, as the save
screen's parchment): past its edge it would only start again. Where, of
the backgrounds that can go on at the sides, the one nearest the top with a
pixel at the screen's edge is fixed, it covers those under it on the DS, so
none of them goes on at that side either, and the backdrop shows
(`DisplayEngine::find_side_covers`). A fixed one goes on at a side all the
same, as the DS would wrap round to it, where on that line the 44 columns
it would show there (its last 44 at the left, its first 44 at the right)
are *plain* as at the screen's edge: all see-through as the edge pixel is,
or all solid and each colour part within 4 (of 64) of the edge pixel's
(`DisplayEngine::plain_beyond`). So a plain margin, or the status screen's
blue gradient with its faint glow, goes on; a text box or a frame does
not. No layer is mirrored or stretched at the sides, and no edge pixel is
repeated.
Where the graphics hardware draws the 2D (the field, the menus), a second
pass of `engine2d.frag` draws the main engine's sides as the processor
does: every background shown, each with its own scroll, priority, windows
(as at the edge) and blending, the 3D layer's marks and the sprites that
reach past the screen's edge; a fixed background and those it covers as
above (the plain bits of each line come in its `Frame2D` word 23).
`--check-2d` compares the sides too. With *Widescreen HUD: Wide* (Settings, Graphics,
shown with widescreen; the default) the HUD goes to the wide screen's edges
(see the list below); with *Centred* (`centred`) it stays in the middle, as
the DS has it. Under a
menu the game shows a display capture of the field as a bitmap (background
2), changed in its bank (blurred and lightened); the sides show the kept
capture's own sides, changed to match (see the list below). The DS's box
test (which the field uses to leave out models out of view) finds boxes by
a view a little wider than the wide picture, so those models are drawn at
the sides, and are ready before they come in; so does the position test
when the game measures points against its view's planes (the people and
objects of a town). The title shows its 3D on both screens in turn (each
frame the main engine goes to the other screen and draws that screen's
scene); only the touch screen is wide, showing the last capture of its
scene with the capture's sides (see *Copy of a capture on the second
engine*, below), and the stylus touches the touch screen's middle. The
HUD moves only on the touch screen (with the main engine there).
Beside a picture that cannot be wider (a menu whose fixed background covers
the sides, a 4:3 picture in the wide place) a rim light shows, as a video site's
ambient light: a little of the colour near the picture's edge, blurred far
past any detail, spilt onto the black, 0.55 as light as the picture next to
it and fading as a square to nothing at the window's edge; no detail is
mirrored or copied (`gfx::rim_light` and `GameScreen::draw_rim`, from the
picture made 8 by 6, for a picture drawn at 4:3; `DisplayEngine::kMarkRim`
and `compose.frag`'s `rim_light()`, 25 points over the 80 DS pixels next
to the edge, for the sides where only the backdrop shows under a fixed
background). Its
limits: the view-plane test also moves people at the sides as if they were
on screen, so they can stand in other places than on the DS; at 1x the
polygon edges are not smoothed.

*Title logo* on the touch screen (Settings, Picture; off by default) shows
the title's logo on the touch screen too, above its own text ("Touch the
Touch Screen" and the copyright), which matters most with *Bottom screen
only*. On the DS the logo is part of the top screen's 3D scene: two flat
polygons (no perspective, numbers 61 and 62) as large as the screen, each
with a 256 by 256 texture, the logo and its dark shadow, drawn over the sky
and its clouds. The window draws them again over the touch screen's
picture (`nds/title_logo`, `GameScreen::draw_title_logo`): from the top
screen's scene as the graphics hardware has it, each texel shaded as
`scene.frag` shades it and taken at its DS pixel's top left corner, the
shadow not over the logo (the DS's depth test at one depth), with the touch
screen's master brightness. It is put together only when its polygons or
textures change (a hash of them, `TitleLogo::source`), not in each frame of
the top screen: drawn each time, it cost the window several milliseconds a
frame on the title. It is as large as on the top screen, in the
middle across, and in the middle of the lines above the touch screen's own
text (the top of the flat polygons of its scene, 123 on the title), 4 DS
pixels from it and from the top; smaller only where it would not fit. It is
drawn at the window's resolution, with the screen filter (sharp, sharp
with smooth edges or smooth), so above 1x it is as sharp as on the top
screen. The title is known by what the screens show, not by the game's
code or memory (`nds::TitleCheck`): the main engine on the other screen
than in the frame before, for 8 frames in a row, and the logo's polygons
(after a polygon with perspective as large as the screen, the sky) in the
scene whose capture the top screen shows in the next frames. Every frame
the game runs is looked at, whether its picture is shown or not
(`GameScreen::update_title`): the logo is in every other frame's scene, and
a window that looked only at the pictures it showed and showed every second
frame (a slow computer, or one whose pictures fell in step with the
game's) never saw it, so the title went half a second after it was found
and came again, and the logo on the touch screen flickered with it. The
logo is looked for whether it is shown on the touch screen or not, as the
title is known by it (the side column shows no party there). The file
select, which shows the logo too, keeps its 3D on one screen, so it is not
taken for the title. The logo needs the graphics hardware's 3D (the
default); with the processor's, it is not shown. Only drawn over the
picture: the game, its memory and its touches are not changed.

What decides what is drawn, and what the wide view does with each (found
on the Saha Town save, in the town, west of it on the field and in a
battle, from the frame log, the geometry commands and the scene):

| Check | Where | What it tests | At the wide sides |
| --- | --- | --- | --- |
| Box test (BOXTEST) | field models and map pieces (the game's draw list at 0211E588, 0211ED58, 02114580) | a box against the view | widened to 1539/1024 at 16:9, 693/512 at 16:10 (`WideAspect::box_times`) |
| Position test (POSTEST) through the view planes | town people and objects (overlay 337 at 02122930, 02122970, 0212404C, 021241C8, 02124514; 0203AFE4) | a point's distance to the four planes the game loads as its projection | the left and right planes moved out to 1539/1024 at 16:9, 693/512 at 16:10 (`widened_view_planes`) |
| The game's own projection to pixels | 0203FB38 projects a point by the clip matrix that 0203FA9C keeps | a point within the DS's 256 by 192 | not widened: in a battle's start it runs twice, to place a menu item; it does not choose backdrop pieces (the backdrop is the streamed 2D picture), and nothing comes in late at the sides |
| Clip matrix read (CLIPMTX_RESULT) at 020432E4 | skinned models | none: used to place vertices | nothing to widen |
| The polygon cut to the view | every polygon | x, y and z within w | the wide frame's polygons are cut past the picture, at 1539/1024 at 16:9, 693/512 at 16:10 (`add_wide_polygon`) |
| Far side | polygons past the far plane | z past w | the same as the DS (not a side check) |
| Polygon and vertex room | 2048 polygons, 6144 vertices | the DS's limits | the wide frame keeps twice as many of its own (`kMostWidePolygons`) |

On these walks no distance cut-off or change of detail was found that
depends on the view's width, and no map piece was missing at the sides
(the cave save's side bands were checked as well).

The layers and effects of a battle (found on the cave save, in battles with
attacks, critical hits, Growth and an enemy's Psynergy, the victory and
fleeing, from the registers of each line and frame and the pictures at 1x,
4x and 4x widescreen; djinn and summons were not seen, as the saves have
none). Frames are those of one run, to show the order and the length:

| Layer or effect | What it does to the picture | How the game makes it | At 4x and in widescreen, before | Now |
| --- | --- | --- | --- | --- |
| 3D (BG0) | the party, the enemies, the effects of attacks and Psynergy | 3D polygons, outlines | right | right |
| Backdrop (BG2) | the cave behind the 3D; follows the camera | an affine bitmap 512 across (0x6E0B), 1:1, or a little larger as the camera moves in (250/256, 253/256); the game streams its columns from main memory and moves its reference point with the camera | the sides showed its real picture at 1:1, and the 256 columns in video memory repeated (a seam) while larger | its real picture at any scale (`DisplayEngine::streamed_source`) |
| Text and HUD (BG1, sprites) | the battle log, the party's HP and PP, the menu | a tiled background (its scroll changed at line 96, to split the log from the boxes), sprites, and flat textured 3D polygons for the ring and the log's band | the fixed text box repeated its edge pixel at the sides | nothing past a fixed background; the HUD goes to the wide corners |
| Field capture | the field as it was when the battle starts | one display capture of the whole screen into bank D (DISPCAPCNT 0x80370010) | wide, full resolution (captures) | the same |
| Swirl (frames 970 to 1009) | the field turns about a third of a turn and grows about thirteen times, leaving a trail, and goes white | BG3, an affine bitmap, shows the field capture turned and made larger (its matrix from 239, 11, -12, 239 to -8, 17, -18, -8); each frame a capture blends it with the last into bank C, 3 or 4 sixteenths of the new and 13 of the old, from frame 979 16 of the old (it whitens); display mode 2 shows bank C | blocky (the 1x bitmap turned), a seam at the DS's edges, the trail's steps of five bits | the kept capture turned at its own resolution and sampled smoothly, the trail in eight bits, as wide as the picture |
| Rays of light over the swirl | a star of light from the middle | flat untextured 3D polygons (polygon number 59, alpha 8) | cut at the DS's 4:3 view in widescreen | as wide as the picture |
| Fade to black (frames 993 to 1008) | the screen goes black, then the battle cuts in | master brightness down, one sixteenth a frame | right | right |
| Motion trail (from frame 1029) | moving things leave a fading trail | every second frame a capture blends the screen with the last capture in bank D, 7 to 9 sixteenths of the new (2 to 5 in attacks and Psynergy); display mode 2 shows bank D | steps of five bits in the trail | eight bits, the DS's brightness on average |
| Menu cross-fade (frames 1198 to 1232) | after a cut of the camera the last picture fades into the new one | BG3 shows the frozen capture, blended over all (BLDCNT 0x3F48) at 15 sixteenths down to 1, a step every 2 frames | the old picture stopped at the DS's 256 columns (its share 0.19 at the sides, 0.91 in the middle) | over the whole picture (0.92 at the sides) |
| Hit flash (frames 1532 to 1544, 2133 to 2145) | the screen flashes white | master brightness up, to 4 sixteenths and back | right | right |
| Critical hits, Growth, an enemy's Psynergy | sparks, rays and a plant | 3D polygons with the trail and the flash above; no other register changes | right | right |
| Victory (frame 2399 on) | a cut of the camera and a cross-fade | as the menu cross-fade | the first two frames after the cut had wrong sides | right |
| Fleeing | the party fades out in the trail; then black, and the field again | the trail; a cut and a fade | right | right |
| Not used | | mosaic, windows, blur of a background, waves, a shake of a background's scroll or of the 3D layer's (BG0HOFS): none in these battles | | |

The rectangles of solid colour at the bottom of the battle screen at about
frame 2010 are the game's own picture: 1x shows them too.

How often the game makes each screen (measured on the cave save: walking
on the field, its menu, a battle with attacks and Psynergy, the victory;
for each DS frame the buffer swaps of the geometry engine, the reads of the
buttons, POWCNT, the main engine's DISPCNT and DISPCAPCNT):

| Where | Screen of the 3D | New 3D scene | Game logic | Display captures |
| --- | --- | --- | --- | --- |
| Field | bottom (POWCNT 0x020F: no screen swap; the main engine and the 3D are on the bottom screen) | every 2nd DS frame (78 of 79 gaps are 2 frames) | every 2nd DS frame: the buttons are read once, in the frame the new scene is swapped in | none (display mode 1) |
| Field menu | bottom | every 2nd frame; 3, 4 or 15 frames when the menu opens or loads | the same | none |
| Battle start | bottom | every 2nd frame; none for 16 frames in the fade to black | the same | every DS frame: the swirl's feedback, its weights 4 and 3 sixteenths of the new in turn |
| Battle and victory | bottom | every 2nd frame (577 of 583 gaps; a few of 3 to 8 frames at a cut) | the same | every 2nd frame, in the frame of the new scene (display mode 2 shows bank D, the trail) |

So the 30 frames a second are the game's own: its logic steps and builds a
3D scene once every two DS frames, and the DS's 3D engine shows that scene
again in the frame between. They do not come from 3D on both screens: the
top screen has no 3D (it is the second engine's 2D: the map or the party),
and the screens are never swapped.

*Frame rate* (Settings, Graphics; `--frame-rate`; *Original*, 60, 90 or
120; graphics hardware only) draws the bottom screen's 3D at more pictures
a second than the game makes (`nds/scene_blend.h`, `Display::scene_between`,
`GameScreen::draw_between`). The game's logic, its timing, the buttons and
the saves are not changed: the console still runs 59.83 frames a second and
the game still builds a scene every second frame. The method is the one of
the PC ports of console games that run faster than their game (the N64
recompilations): the game's matrices are blended, not its pictures.

- *Recording.* With a rate chosen, the geometry engine keeps, for each
  frame that swaps its buffers, a copy of itself at the frame's start and
  the commands it got, and for each group of vertices sent under one
  matrix (a model, a bone, a piece of the map) its position and projection
  matrix and its first vertex. A group's key is the display list's DMA
  source (or the call that sent it), its texture, its polygon attributes
  and its number of vertices; the n-th group with a key in one scene is
  matched to the n-th with that key in the scene before. Where a key has
  more than one group (the same model twice: a pair of mushrooms in the
  first cave), they are matched by place (`scene_blend::match_groups`): each
  with the one of the scene before whose matrices put its first vertex
  nearest on the screen, where that one is nearest to it too; the others
  are new. By order alone, when one of a pair left the view (walking east
  in the cave), the other was blended from the first one's place for a
  picture: one mushroom where two were, or one in the air. In the same
  order, as many in both scenes, each moved less than `kOrderJump` (13 DS
  pixels) on the screen, they stay matched in order: a model's bones (a
  hand, its fingers) have one key and lie close together, and while the
  camera moved one bone came nearer another's place than its own; matched
  by place they were blended from each other's, and people's hands and
  clothes broke up in the pictures between, flickering while the leader
  walked (in Patcher's Place 52 of 1,266 groups were cuts and only 790
  blended; now none and 1,264). The engine itself
  tells the groups apart: no hook in the translated code is needed. On the
  cave save about 177 groups make a field scene and 700 a battle scene; 98%
  are matched.
- *Blending.* For each picture the time `t` from the scene before to the
  newest is (frames done since the newest scene + how far real time is
  into the next frame) / (frames between the two scenes): the blend is
  over the whole time between the bottom screen's own scenes (two DS
  frames), not the frame between. Each group's position matrix is taken
  apart by the polar decomposition (a rotation, a stretch, a place); the
  rotation is blended along the shorter arc (slerp), the stretch and the
  place in a straight line. The projection (on the field it holds the
  camera) is blended part by part. The scene is then made again by the
  geometry engine's copy with the blended clip matrices and drawn by the
  graphics hardware like any other. Its textures are the newest scene's,
  by each polygon's texture and palette words
  (`PolygonRenderer::build_between`), not video memory as it is when the
  picture is made: the game changes the textures and palettes of its next
  scene (the people's steps, their faces) during the frames between, and
  pictures between made from video memory then showed the next scene's
  textures on this one's people, flickering. A matrix with shear is blended too:
  the battle's characters are made of bones, and their vertices held by
  one bone under an unevenly scaled parent have shear of up to 11°;
  without a blend for them, those parts stepped at 30 a second while the
  rest moved. Matrices with perspective in them or with two axes gone are
  not blended.
- *Cuts.* Where a group changes more than a limit between two scenes, it
  is drawn as the newer scene has it: a turn of more than `kMostTurn` (1.6
  radians), an axis grown or shrunk by more than `kMostScale` (2), a
  mirror, or its first vertex moved by more than `kMostScreenJump` (half
  the screen). Where more than `kMostCutShare` (half) of the groups that
  changed are cuts (a cut of the camera), or a group is new, or the scenes
  are more than `Display::kMostSceneGap` (4) frames apart, nothing is
  blended there. The limits come from the changes of every group in the
  field (61,000), at the start of a battle (49,000) and in a battle
  (447,000): above what 999 in 1,000 of them do (largest turn 0.90 on the
  field and 0.43 at the start of a battle, 1.62 in a battle; scale 1.35 on
  the field, 1.70 in a battle; screen move 0.18 at the start of a battle,
  0.38 in a battle) and well under a cut (the battle's three camera cuts,
  the title, whose 3D goes to each screen in turn: 80% of its groups jump
  each scene, so the title is never blended).
- *Effects made from captures.* The battle's trail and the swirl at its
  start blend each new capture with the last, `w` of the new each game
  capture. Between the game's captures the program makes captures of its
  own from the blended scenes, in a chain of its own, with the weights
  `w' = 1 - (1 - w)^(1/k)` for `k` pictures in the time of one game
  capture (and the same loss each step), so the trail is as long and as
  strong at every rate. The game's own captures, which it can read back,
  are made as before.
- *Brightness.* The bottom screen's fades and flashes (master brightness)
  are blended by time from the value before the last change to the last.
- *Pacing.* The emulation runs at 59.83 frames a second as always, and
  the buttons are read once a game frame. Between two steps the window
  draws the bottom screen at the chosen rate, but never so that the next
  step is late (a picture is left out when less than one and a half times
  its cost is left), and with vsync at most as many as the screen
  refreshes. Where the game still falls behind real time with them (a
  frame left unshown, or time dropped: the pictures' cost on the graphics
  hardware is not known when they are drawn), the pictures between are
  left out for 120 frames, twice as long each time again, and the screen
  is drawn as with *Original*. On a computer without a graphics card
  (Vulkan by Mesa's llvmpipe, 4 processors), where *Original* itself runs
  at about 55% of real time, the game took 43.6 and 45.1 s for 1,500
  frames at 120, and 42.9 and 44.7 s at *Original*.
- *Delay.* A picture is drawn between the two newest scenes, so the 3D
  is shown later than with *Original*: measured on the field at 120 (each
  picture compared with *Original*'s), the 120's picture holds the scene
  that *Original* shows 1.5 DS frames earlier, about 25 ms (at most one
  of the game's scenes, 33 ms). The help text says so.

What stays at the game's rate: the top screen (never blended, the same as
*Original* at every setting); the bottom screen's 2D layers, its text, the
HUD and menus; the parts of a capture that hold 2D; scroll positions and
the affine matrices of backgrounds and sprites (not blended: the swirl at
a battle's start is a background that turns a capture, and the game turns
it every DS frame, so it steps at 60 a second, and its 3D in between at
the chosen rate); the 3D of
groups at a cut; the title screen; and the processor's 3D (the frame rate
needs the graphics hardware). *Original* records nothing and draws
nothing between: `frame_rate_original_leaves_the_game_s_pictures_as_they_were`
checks that the screens and the scenes are the same, pixel for pixel.

What it costs (frame log, `--frame-log-sync`, 4x widescreen, unthrottled,
the cave save; mean per DS frame of the field, frames 850 to 960, and of
a battle, 1200 to 1600; on a computer without a graphics card, Vulkan by
Mesa's llvmpipe, so the graphics hardware's work is done by the
processors too and the times are far longer than with a graphics card):

| | Field: all work | Field: scenes between (processor) | Field: 3D pass | Battle: all work | Battle: scenes between (processor) | Battle: 3D pass | Battle: captures |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Original | 72.6 ms | 0.5 ms | 23.4 ms | 42.9 ms | 0.2 ms | 5.9 ms | 7.0 ms |
| 60 | 106.0 ms | 3.1 ms | 46.0 ms | 71.8 ms | 1.5 ms | 17.8 ms | 21.5 ms |
| 120 (2.01 pictures a frame) | 191.0 ms | 5.6 ms | 91.8 ms | 115.2 ms | 2.8 ms | 28.2 ms | 34.8 ms |

The processor's part of a picture between (blending the matrices, making
the scene again, turning it into triangles) is 1.4 to 3.1 ms; the rest is
the graphics hardware's: each picture draws the 3D and, in battles, the
trail's capture once more. With a graphics card that is a small part of
a frame; where it is not, the pictures between are left out as above.

Rendering functions of our own: where the DS's way cannot give a higher
resolution, the wide view or smoothing, the program has its own version.
Each is used only while the setting that needs it is on; the DS's way stays
as the reference, and at 1x with widescreen off and sharp textures the
picture is the DS's, pixel for pixel (`bd_gpu_tests` compares them).

- *Wide 2D sides* (`engine2d.frag`, side mode; `DisplayEngine::set_sides`,
  `DisplayEngine::plain_beyond`): for the DS a 2D layer ends at 256
  columns. For widescreen: every layer goes on as a wider DS would show
  it. It differs from the DS in that a background fixed to the screen (a
  text box) has nothing at the sides and covers those under it there,
  unless what the DS would wrap round to is plain as at the edge.
- *Capture sides under a menu* (`Display::capture_at_sides`,
  `Display::blur_between`, `compose.frag`): a DS capture holds 256 by 192
  pixels only. For widescreen: the kept capture is wide, and the game's
  change to it is measured from the bank (a box blur of radius 0 to 3 and
  a change of each colour part), not taken from its code. On the cave save
  the fit is within 1/64 of each part. With modern effects (above 1x or in
  widescreen) the screen's 256 columns show it too (`DisplayEngine::layers`,
  `Frame2D::kCaptureMiddle`): the field at the picture's resolution, its blur
  taken smoothly between the texels (`blurred_smooth`), not the DS's 256 by
  192 blurred bank. The blur is made once for each capture and blur, at the
  capture's resolution, across and then down (`Hardware3D::blurred`,
  `shaders/blur.frag`); each frame compose reads it with four texels a
  pixel, not up to 324. At the sides the capture stands for its bitmap: where the
  bitmap is above the 3D layer, the 3D is under it there too.
- *The 3D layer's scroll in widescreen* (`compose.frag`'s `scrolled()`):
  on the DS the 3D picture is 256 columns, and moved across by background
  0's scroll it leaves the 3D layer empty past them. For widescreen: the
  wide scene is moved as a whole, scale times the scroll in its pixels, so
  its side comes in over the DS's 256 columns, which on the DS would be
  empty there, and the layer is empty only past the wide picture's own
  edge (by as many columns as the scroll, at that side of the window,
  where the 2D under the 3D or black shows, as at the DS's edge). The
  scene is not drawn wider for it, and no edge column is repeated.
- *Box test by a wider view* (`WideAspect::box_times`,
  `GeometryEngine::set_wide`): the DS tests boxes against its 4:3 view. For
  widescreen: x within an eighth more than the wide picture shows, 1539/1024
  of w at 16:9 (the picture shows 171/128), 693/512 at 16:10 (the picture
  shows 77/64).
  The game draws more models than it would.
- *View planes by a wider view* (`GeometryEngine::widened_view_planes`):
  the game loads its view's four planes as a matrix and measures points
  against them with the position test. For widescreen: when a projection
  is such planes (left and right, top and bottom, square to each other, 4
  by 3), the position test uses one with the left and right planes moved
  out to the box test's view (1539/1024 of w at 16:9, 693/512 at 16:10), each as
  long as before; any other matrix is used as it
  is. People and objects stay at the sides; it differs from the DS in that
  the game then moves the people there as if they were on screen.
- *Wide polygons cut past the picture* (`GeometryEngine::add_wide_polygon`):
  a polygon with perspective in a wide frame is cut at the box test's view
  (1539/1024 of w at 16:9, 693/512 at 16:10), not at the wide picture's
  edge (171/128, 77/64): a cut at the edge left its last column empty at
  4x.
- *Widescreen HUD* (`nds/wide_hud`; `engine2d.frag` and
  `DisplayEngine::draw_tiles_moved` for the 2D): the game places its HUD on
  the DS's 256 columns. For *Widescreen HUD: Wide*: each frame the HUD's
  elements are found by what they are on the screen (their place, size and
  layer: the flat 3D polygons of the menus' frames, sprites, the text
  background's tiles), and drawn at the wide edges by the side's width (at
  16:9 43 DS pixels, at 16:10 26, at every scale, so an element at the
  DS screen's edge is at the wide screen's edge exactly;
  `Hardware3D::side_shift`, `WideAspect::side_columns`). Boxes and
  icons move (the coins, a shop's price and item boxes, the status
  screen's box of a character's numbers with its portrait and Djinn icons,
  the field's L, R, Y and X icons, the party's numbers and the acting
  character's face beside them in a battle (a sprite 32 by 32, the only
  one left of the numbers), the battle log's text); bars are made
  longer, their middle going on with its texture at the same rate and their
  ends moved (the help box and its B button, the ring of commands, whose
  icons past the DS's view come from the flat polygons the geometry engine
  keeps for it, `Polygon::beyond`). The text, numbers and cursor in a moved
  box move with it, and a touch on a moved element reaches the game at its
  DS place (`gfx::touch_point` with `TouchMove`; `--touch-wide X,Y@F` for
  runs). The game, its memory and its sprite attributes are not changed.
  An element not found whole in a frame (in a fade, while a box opens) is
  drawn centred that frame. A speech bubble, and its text, stays where the
  game puts it (`WideHud::bubbles`): a framed box of at least three flat
  pieces that belong to no element is a bubble; an element whose text
  area it reaches is not moved, nor the party's numbers or a field icon
  within 8 DS pixels of it, for four scenes after it was last seen (while
  it opens and closes). In a menu, pieces in the place of its ring or one
  of its boxes are that ring or box, opening or sliding in, not a bubble.
  The field's icons move only with at least three of their four corners
  there: one sprite in a corner alone is part of something else (the B
  button of the screen where the hero is named moved to the edge before).
  It differs from the DS in that the HUD is further apart; elements not in
  the list stay centred (a dialogue's speech bubble, the characters and
  names in the status screen's line-up, the status screen's 3D model of a
  character, the characters in the 3D scene). A menu's page bar
  ("L Change Page R", the items) has its plate made longer to the sides
  and its L and R buttons moved with its ends (3D pieces: a plate without
  texture at 64..192, 32..48, and two buttons 32 by 16 on it, nothing else
  in the region); the words between (sprites) stay in the middle.
- *Battle effects, modern* (`Display::set_modern_effects`, `Hardware3D::modern_effects`,
  `compose.frag`'s `modern()`): on above 1x or in widescreen, off at 1x
  without it, where the DS's way draws as before (`bd_gpu_tests` keeps that
  pixel for pixel); no setting, as the look is the DS's. What it changes:
  - A kept capture turned or made larger (the swirl) is sampled between its
    pixels at its own resolution, not as blocks; only where a line of the
    put has such a matrix (`Hardware3D::turned`), as it costs four reads a
    pixel.
  - A capture blended with an earlier one (the swirl, the motion trail)
    keeps eight bits a part, not the five of video memory, less the DS's
    average loss to rounding down (`kBlendLoss`, 15/32 of a step), so that
    it does not band and is as bright as on the DS (mean 15.756 of 31
    against the DS's 15.761 in `bd_gpu_tests`).
  - A layer blended over the 3D (the frozen picture of the cross-fade) is
    blended with its colour as put in (a kept capture at its resolution),
    not with its DS pixel.
  - A kept capture stays in use while the last capture took it in, also when
    the game has written over its bank: the picture of the cross-fade is the
    capture at its resolution until the fade ends.
  It differs from the DS in that the swirl and the trails are smooth, not in
  steps of a DS pixel or of five bits. At 4x in widescreen a battle's frame
  costs as much as before (llvmpipe, waiting for the graphics hardware:
  39.7 ms against 40.4 ms, frames 1000 to 1600 of the cave save).
- *A capture read back as a texture* (`Display::find_captured`,
  `HardwareScene::Texture::capture`, `scene.frag`'s `captured_texel`): a
  game can map a bank that a display capture wrote as texture memory and
  draw it on polygons; on the DS that texture is the capture's 256 by 192
  pixels. Above 1x: when a scene is made, a texture of direct colours
  (format 7) in banks A to D is compared, texel for texel from its first,
  with each kept capture in that bank, up to the first texel the capture
  did not write or the bank no longer holds as written (changed since by
  the program or a DMA); the texture is marked with the capture, where its
  first texel is in the bank and how many texels are the capture's. The
  scene pass then takes each of those texels' colour from the kept capture
  at its resolution: the part of the capture's pixel the point is in
  (mirrored with the texel where the texture word mirrors it, the edge's
  side where it holds), blended between four of its pixels where textures
  are smoothed; the alpha and the texels past the capture's are the DS's,
  from the atlas. At most 8 such textures a scene, from one capture (one
  more texture bound); others are drawn from the DS's pixels. A scene made
  between two of the game's (Frame rate) takes the marks of the game's
  scene by texture. At 1x it is not used (the picture is the DS's), in
  widescreen the bank's columns are the middle of the wide kept capture.
  The frame log counts the textures so read (`capture_textures`). Where the
  game does it: in none of the scenes tried (the cave save's field, menu
  and battles with attacks and Psynergy and their start; the Saha Town
  save's town, shop, world map and a battle with djinn unleashed; the title
  and the opening of a new game): no texture of direct colours larger than
  16 by 16 was used, and every capture is shown as a background (display
  mode 2 or a bitmap), which is put in at the capture's resolution already.
  `bd_gpu_tests` checks a quad textured with a capture at 4x, at 2x in
  16:9 and 16:10, mirrored and past the capture's lines.
- *The capture's mark alone in red's lowest bit*
  (`DisplayEngine::for_hardware`, `engine2d.frag`): a 2D picture handed to
  the graphics hardware with the marks carries, in red's lowest bit, whether
  a kept capture is under the pixel (`compose.frag`'s `composed_from`).
  That bit is now set or cleared, never left as the colour's own: a light
  red's own lowest bit is 1, and was taken for the mark, so a kept capture
  was put in where the pixel was (text over a story picture black or too
  pale, the sun's middle hollow), above 1x and in widescreen.
- *Capture sides on a bitmap* (`DisplayEngine::CaptureSides`,
  `Display::plan_capture_sides`, `Display::sides_as_shown`): a bitmap
  background shows 256 columns of its bank. For widescreen: where it shows a
  kept capture, it goes on past them with the capture's own sides (taken by
  each capture as its middle is, `Display::capture_sides`), by its rows or,
  for a picture shown as the screen was (the cross-fade), by the screen's
  lines. In the first frame after a cut the sides are those of the capture
  with the marks of the layer at the screen's edge.
- *Copy of a capture on the second engine* (`Display::shown_capture`,
  `Display::kKept`): a screen shows a capture at its resolution where it
  shows the capture's bank. The title shows the other screen's last
  capture through the second engine: the game copies it, a line at a time
  in the horizontal blank, into a small bitmap that the second engine shows
  (direct colours, banks H and I), and the capture's bank is written over by
  the next capture. With the modern effects (above 1x or in widescreen), a
  picture of the second engine that is a kept capture's, pixel for pixel
  where it was made (three quarters of those looked at), shows that capture
  at its resolution, with its sides, though it is no longer in its bank; one
  more capture is kept for it (four, and five by the graphics hardware). At
  1x without widescreen, as before (the DS's picture). Before, at 4x the
  title showed each screen sharp and at 1x in turn.
- *Shapes over the scene as wide as the picture*
  (`GeometryEngine::add_wide_polygon`): a flat polygon without a texture
  (the rays of light at a battle's start) is cut at the wide view, not at
  the DS's; flat textured ones (menus, boxes) stay on the DS's view, for the
  widescreen HUD. A shape wholly on or past one edge of the DS's view (a
  menu's dark box left of the screen) is out of sight on the DS and is left
  out of the wide frame (`out_of_view`).
- *Pictures across the screen not drawn out at the sides*
  (`widen_across`, `GeometryEngine::add_wide_polygon`): a flat polygon from
  one edge of the screen to the other (within a DS pixel of it: the flash
  of colour when a summon strikes is drawn from 0 to 255) is made longer in
  the wide frame, its texture going on. A texture that does not repeat and has detail across
  (half a texel a pixel or more) goes on only to its own edge: a picture as
  large as the screen (the story's parchment) stays as on the DS, and its
  edge texels are not drawn out into streaks. One stretched further (a
  band's shading) goes on. A see-through textured one (a glow or sparkle
  over a picture, as in the story) stays as on the DS: alone on the dark
  sides it showed as coloured blotches. But one the game made past both of
  the DS's sides, over a scene with perspective that goes on at the sides
  (`GeometryEngine::widen_layers`: the frame's see-through pieces of one
  texture, palette and polygon number, together past the left and the
  right edge) goes on to the wide view: its corners on the DS's sides are
  moved there, each with its texture coordinates and colour. The tinted
  lens of Reveal (Suche in German) is a fan of such pieces from the
  screen's middle out to a ring a little past its corners, the same tint
  near the ring; it stopped at the DS's edges, and the game's own ring
  ends inside the wide picture.
- *A frame around the screen* (`WideHud::plan_2d`, with either setting of
  *Widescreen HUD*: it is an effect over the whole picture, not a part of
  the HUD; with *Centred* nothing else moves, `WideHud::set_elements`): a
  background with a pixel all along the screen's four edges and
  none in its middle (the mirror's frame that a field Psynergy, the game's
  ability 220, Offenbarung in German, shows over the field, background 2
  through its matrix) has its left and right parts moved to the sides; its
  top and bottom bars go on between as the bar's column next to each part
  (`HudPlan::add_repeat`: a straight moulding, the same down each column),
  and the field shows through the middle and the sides. The field's
  shortcuts (sprites in the screen's corners) are drawn in front of it
  (`HudPlan::front`), as a corner of the frame moved to a side or a bar
  going on would cover them. The HUD's moves
  work on backgrounds through a matrix too (`DisplayEngine::matrix_step`,
  `through_matrix` in `engine2d.frag`).
- *Texels of flat polygons where the DS takes them* (`scene.frag`,
  `HardwareScene::kFlat`): the DS takes a pixel's texel at the pixel's top
  left corner; the graphics hardware above 1x at points inside it. For a
  picture that runs right to left in its texture (a menu's mirrored corner)
  that is the texel past its end, a line of another picture of the atlas.
  For polygons without perspective (HUD, menus), each texel is taken at the
  top left corner of its DS pixel, so they are the DS's texels at every
  scale; polygons with perspective are sampled inside their pixels.
- *As near, within the DS's margin* (`scene.frag`, `Hardware3D`): a polygon
  drawn where it is as near (attribute bit 14: a glow or a mark on the
  ground) passes the DS's depth test within a margin, 0x200 by z or 0xFF by
  w of 24 bits, as in the processor's renderer. The graphics hardware's
  triangle pass (above 1x, or in widescreen) tests its pixels that much
  less far. Without it, such a polygon placed by the game's own sums was
  lost where its depth differed a little from the ground's, as in a scene
  drawn between two of the game's (*Frame rate*): the cave's glow went dark
  for a picture.
- *Smooth 3D textures* (`scene.frag`, `raster.comp`,
  `PolygonRenderer::smoothed_texel`, `nds/texture_filter.h`): the DS takes
  one texel. For *Textures in 3D scenes: Smooth*, four texels mixed (bilinear);
  for *N64 (3-point)*, three: the corners of the half of the four texels'
  square the point is in, each by the point's place in that triangle (the
  N64's filter). All three ways of drawing (the processor, the compute
  rasterizer at 1x, the triangles) take the same texels with the same weights
  in 256ths, so at 1x the processor's picture and the graphics hardware's are
  the same, pixel for pixel. Each texture is read in its own place in the
  atlas, with its wrap, mirror and clamp, so no texel of a neighbour in the
  atlas is mixed in. Seams: a model's faces use pictures that lie side by
  side in one texture, and a texture set to repeat can be used once by a
  model; a mix at a polygon's side then took texels of the next picture, or
  of the far side of the texture, as a line of another colour (Karis's cape,
  in the first cave's battle). So each smoothed polygon keeps the sides no
  other polygon goes on from (`texture_filter::find_seams`: the same corners,
  texture and palette, the same texture coordinates at both ends, or a whole
  texture apart where it repeats, and on the other side on the screen), each
  as a line in the texture (`HardwareScene::Seam`, in a storage buffer the
  shaders read; a polygon's first seam and how many in its flags). A texel
  wholly past one of them is left out of the mix, and the weights of the
  others scaled up to the whole; where none is left (a polygon thinner than a
  texel), the texel the pixel falls on. Where nothing is left out, the mix is
  as before. Sharp is not changed. The cost, at 4x in a battle: see
  *Performance*.
- *Outlines above 1x* (`scene.frag`, `edges.frag`, `nearby.frag`,
  `outline.frag`; `Hardware3D::find_edges`): the DS marks outlines by its
  spans at 256 by 192 (at 1x the compute rasterizer does the same). For a
  higher resolution and widescreen: the rule is the DS's (a pixel on its
  polygon's edge, next to one of another polygon number that is further
  away), on the triangles' pixels. A pixel is on its polygon's edge where a
  side of the polygon (not a cut between the triangles of one polygon) is
  less than half a DS pixel away, across or down: the corners carry which
  sides are the polygon's (`HardwareScene::kSidesShift`). So, as on the DS,
  where two models go through each other (a foot in the floor, a house in
  the ground) there is no outline along the cut, only near their sides.
  What is further away counts only where it is at least a DS pixel wide
  across: a sliver of it between two polygons, which the higher resolution
  shows and the DS's pixels do not (the wall between the reaction icon and
  the head under it), gives no outline. The outline is one DS pixel wide on every side, soft on its inner side,
  worked out once for each new scene (`outline.frag`, into a target of its
  own) and only read when the scene is put into a screen or a capture. It
  differs from the DS in that depths nearly equal at a cut can compare the
  other way at a higher resolution (a few pixels at the feet of a model
  standing in a translucent floor patch), and that the game's
  anti-aliasing is left out (the *Anti-aliasing* setting's MSAA can take
  its place).

The shaders are kept compiled in `src/app/hardware_shaders.h`; after a
change to `src/app/shaders`, run `tools/shaders/compile.py` (needs `glslangValidator`).
`bd_gpu_tests` (ctest's `gpu`) draws test scenes with the graphics hardware
and the processor and compares them; it needs a Vulkan device, and is
skipped without one. Mesa's software device will do: on Ubuntu,
`mesa-vulkan-drivers`.

The program's icon is `src/app/icon/silver-dawn.svg`. The Windows program
carries it (`silver-dawn.ico`, put in by `silver-dawn.rc`) and the window
shows it (`src/app/window_icon.h`); after a change to the SVG, run
`tools/icon/make_icon.py` (needs `cairosvg` and Pillow) to make those again.

Where the graphics hardware draws a game's 3D differently from the
processor, `--dump-3d FILE` (with `--frames`) writes the last frame's 3D
scene as it was made: its polygons, the 3D registers, and the texture
memory. `build/tests/bd_scene_check FILE [--out DIR] [--scale N]` draws it
with both and compares them, at 1x: how many pixels of the graphics
hardware's own rasterizer (outlines, anti-aliased edges) differ from the
processor's, and the first polygon after which they do, with its corners;
and for each screen, how far the pixels put in from the triangles and from
the rasterizer are from the processor's. With `--time N` it draws the scene
N times at `--scale` and gives the frame log's mean time (sync mode) of the
scene pass and of putting it in (outlines included). `--outlines off`,
`one` or `original` draws the outlines so, not as the dump says (with the
pictures of each, the outlined pixels at 1x and at a scale can be
compared). Its text holds only numbers, and
can be shared; the dump and the pictures `--out` writes hold the game's
textures and are never to be committed (`*.scene` is ignored by git).
`bd_gpu_tests` with `BD_FAILED_SCENES=DIR` writes a dump of each test
scene that differs.

`silver-dawn --help` lists the options. Some change a setting for one run
(`--scale`, `--side-by-side`, `--textures smooth` or `n64`, ...); `--no-settings` uses
the defaults. `--hold` and `--touch` press a button or touch the screen over
given frames (`--touch-wide` also at the sides of a wide touch screen, X from
-64 to 319), and `--frames` with `--capture` write the window's last frame to
a file: together they reproduce a run without a person at the keyboard.

The game's buttons, for such runs: A accepts or interacts, B goes back, X
opens the menu outside battle, Y switches the top screen between the map and
the party's stats, and L and R are shortcuts to Psynergy that the player
chooses. Outside battle the bottom screen always shows the 3D scene. To save
in the game: X, then Left once to the Travel Log, A, a slot, A, then Left to
*Yes* and A.

The game's save is kept in `saves` in the user data directory, one file for
each release (`BO5P.sav`, `BO5E-9bcb2552.sav` or `BO5J.sav`): the chip's 256 KiB as
they are, as many emulators keep a DS save. Beside it, `.sav.backup` is the
save as it was before the last run that changed it. Each time the file is
about to be replaced, the save as it was is also copied into
`saves/backups/<name>/<name> YYYY-MM-DD HH-MM-SS.sav` (one folder for each
save, so the original and every mod keep their own; the newest ten are kept,
and one that holds the same as the newest is not copied again:
`src/nds/save_backups.h`). The launcher's *Backups...* on the Play page lists
them and restores one, after first copying the save as it is; while a game
runs with a save, `<name>.sav.in-use` (renewed every ten seconds) keeps a
launcher from restoring over it. A save file that cannot be used is said so
at the start and never written over.

## Performance: threads and where the time goes

Measured before the work on worker threads, on the computer the program is
developed on, which is like the CI machines: 4 cores of an Intel Xeon at
2.1 GHz, no graphics card, Vulkan by Mesa's llvmpipe (lavapipe 25.2), which
does the graphics hardware's work on 4 threads of its own. Its numbers are
therefore far larger than with a graphics card, and its "GPU" times are
processor time on those threads. The cave save, unthrottled, a scripted
run: the field (frames 850 to 960, walking), a battle (1200 to 1600,
attacks and Psynergy) and the field's menu (860 to 990, open, the cursor
moving). Mean per DS frame in ms, from the frame log in sync mode
(`--frame-log-sync`: each GPU pass is waited for, so each has its own
time). "1x" is 4:3; "4x" is 4x widescreen. *Original* and 120 are the
*Frame rate* setting.

| Part | 1x field | 1x battle | 1x menu | 1x 120 field | 1x 120 battle | 4x field | 4x battle | 4x menu | 4x 120 field | 4x 120 battle | 4x 120 menu |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| ARM9 game code (translated, and its bus and BIOS calls) | 3.42 | 2.84 | 2.21 | 3.70 | 3.00 | 4.74 | 2.61 | 2.11 | 3.61 | 2.98 | 1.97 |
| ARM7 and sound (IPC, sound driver, sequences, sound hardware) | 0.37 | 0.76 | 0.38 | 0.38 | 0.79 | 0.47 | 0.70 | 0.35 | 0.37 | 0.77 | 0.34 |
| DMA, timers, interrupts | 0.37 | 0.46 | 0.35 | 0.38 | 0.50 | 0.53 | 0.42 | 0.35 | 0.36 | 0.47 | 0.32 |
| Geometry engine | 1.14 | 0.52 | 0.04 | 1.41 | 0.70 | 1.74 | 0.52 | 0.05 | 1.69 | 0.72 | 0.06 |
| 3D scene for the GPU (processor; at 120 with the scenes between) | 0.31 | 0.14 | 0.03 | 4.48 | 2.94 | 0.57 | 0.17 | 0.03 | 6.02 | 3.03 | 0.30 |
| 3D by the processor (the captures in video memory) | 0.00 | 0.95 | 0.00 | 0.00 | 0.94 | 0.00 | 0.99 | 0.00 | 0.00 | 0.98 | 0.00 |
| 3D raster (GPU; at 1x the compute rasterizer) | 38.04 | 15.54 | 4.04 | 161.13 | 78.72 | 29.34 | 6.17 | 3.27 | 99.49 | 31.81 | 10.20 |
| Upload to the GPU | 0.40 | 0.90 | 0.31 | 0.91 | 2.27 | 0.47 | 0.95 | 0.30 | 0.84 | 2.65 | 0.46 |
| 2D lines (processor: battles, and the captures' frames) | 0.16 | 2.51 | 0.17 | 0.15 | 2.66 | 0.26 | 2.96 | 0.19 | 0.22 | 3.34 | 0.15 |
| 2D pictures (GPU) | 8.68 | 0.00 | 8.44 | 13.47 | 0.00 | 10.49 | 0.00 | 9.47 | 14.72 | 0.00 | 13.08 |
| Compose of 2D and 3D (GPU) | 1.82 | 0.92 | 1.50 | 3.56 | 1.75 | 26.91 | 8.39 | 15.83 | 55.41 | 17.29 | 22.06 |
| Display captures and effects (processor and GPU) | 0.01 | 1.31 | 0.01 | 0.02 | 3.83 | 0.02 | 7.78 | 0.27 | 0.02 | 39.69 | 0.23 |
| Scaling (filter, downscale) and present | 1.56 | 1.49 | 1.50 | 3.26 | 3.14 | 13.26 | 11.80 | 10.98 | 23.11 | 23.95 | 20.21 |
| Vsync and pacing wait | 0.01 | 0.01 | 0.01 | 0.02 | 0.02 | 0.01 | 0.01 | 0.01 | 0.02 | 0.02 | 0.01 |
| Host: events, input, sound mix and out, the save | 0.24 | 0.15 | 0.15 | 0.23 | 0.24 | 0.57 | 0.28 | 0.33 | 0.75 | 0.61 | 0.46 |
| **Total** | **56.5** | **28.5** | **19.1** | **193.1** | **101.5** | **89.4** | **43.8** | **43.5** | **206.6** | **128.3** | **69.8** |
| Pictures a DS frame | 1.00 | 1.00 | 1.00 | 2.01 | 2.01 | 1.00 | 1.00 | 1.00 | 2.01 | 2.01 | 2.01 |

(1x 120 menu: 35.9 ms in all, 14.6 of it the 3D raster and 12.3 the 2D
pictures.) The pictures between game frames cost the difference between a
120 column and its *Original* column: at 4x, 117 ms on the field, 85 ms in
the battle, 26 ms in the menu, nearly all of it GPU work (the 3D pass, the
compose, the trail's capture made again, present).

The main thread's own time (frame log in normal mode, 4x widescreen; the
rest of the frame it waits in present for llvmpipe):

| | Field | Battle | Menu | 120 field | 120 battle | 120 menu |
| --- | --- | --- | --- | --- | --- | --- |
| Frame | 71.4 | 42.7 | 42.7 | 204.3 | 141.4 | 80.4 |
| Waiting for the GPU (present) | 63.8 | 32.1 | 38.9 | 187.9 | 122.6 | 75.3 |
| Own work | 7.6 | 10.5 | 3.9 | 16.4 | 18.8 | 5.1 |
| of it the emulation (all above the 3D raster but the upload) | 6.3 | 9.3 | 3.3 | 6.5 | 11.8 | 3.7 |

`perf` over the battle run (4x widescreen, *Original*): the four llvmpipe
threads have 88 % of the samples, the main thread 9 %. The main thread's
hottest functions are the 2D lines (`DisplayEngine::draw_extended`,
`draw_layers`, `blend`, and `VideoMemory::peek` for every pixel read), the
processor's 3D lines for the captures (`PolygonRenderer::draw_line`,
`texel`), the bus (`Arm9Bus`, `Cpu::rd32`/`wr32`) and the sound hardware's
channels; each is under 0.3 % of all samples.

In real time (throttled, as a player runs it; 1,600 frames, 26.7 s on a
console): at 4x widescreen the game ran at 14.4 frames a second on the field
and 23.1 in the battle, and took 77.1 s (at 120, 80.8 s, with the pictures
between left out for a while once); at 1x, 19.3 and 35.7, 48.1 s. Each frame
waits for llvmpipe before the next is run: the computer cannot keep up, so
the frame clock shows every frame and the game runs slower.

Threads before this work:

- The main thread: the emulation (both processors, all the hardware), then
  the host's part of each frame (events, input, the sound's mix, the GPU's
  passes, present, the pacing).
- The processor's 3D: `PolygonRenderer::draw` hands its lines to
  `core::Workers` (one fewer than the cores, at most 7), each line written
  by one thread only; the main thread waits for all of them.
- SDL's audio thread takes the mixed sound from an `SDL_AudioStream` (SDL
  locks it).
- The hang watch reads the address the game's code last entered (an
  atomic); the asset dump has a thread that writes its files (a queue under
  a mutex).
- The graphics driver's: llvmpipe's 4 rasterizer threads, its swapchain
  threads and the shader cache's.

What depends on what, per DS frame:

- Before the next DS frame can start: the emulation of this one (game
  code, ARM7, DMA, timers, the geometry engine), the 2D lines and the
  display capture into video memory (the game reads captures back, as the
  start of a battle does; those are always drawn by the processor, never
  by the GPU), the scene for the GPU (it reads textures from video memory as
  they are at the frame's end), the input for the next frame, and the
  settings that change the console.
- What can run a frame behind, from a copy of what the frame left: the
  GPU's captures, the upload, the 2D and 3D passes, the compose, the
  scaling and present, the vsync wait and the pictures between game frames
  (they read the last two scenes, the copies of video memory they need, and
  the clock). Nothing the GPU makes goes back into the emulated machine.
- The sound: the sound hardware's samples are made during the emulation;
  the mix with the replacement music and the resampling could run anywhere
  after.

### Worker threads: before and after

The same machine, the same scripted run as above, in real time (throttled,
as a player runs it, vsync on): 1,600 frames, 26.7 s on a console; 4x
widescreen; *Frame rate* Original and 120. "Before" is the program before
this work; Off, 2 and 4 are *Worker threads* (Auto is 4 on this machine).
Frames a second are the game's (59.83 is full speed); pictures a second are
those shown. Late frames: frames that ended after the next was due (the
game behind real time). CPU time per DS frame from `/proc` (each thread's
user and system time over the whole run, divided by 1,600).

| *Original* | Before | Off | 2 | 4 | Auto |
| --- | --- | --- | --- | --- | --- |
| Time for the 1,600 frames (s) | 73.4 | 72.1 | 31.1 | 30.5 | 30.7 |
| Field: frames / pictures a second | 15.0 / 15.0 | 15.3 / 15.3 | 55.0 / 6.6 | 57.4 / 7.9 | 59.8 / 9.5 |
| Battle: frames / pictures a second | 25.5 / 25.5 | 25.9 / 25.9 | 59.6 / 1.5 | 60.0 / 3.1 | 60.6 / 2.6 |
| Frame time, field / battle (ms, wall) | 66.8 / 39.3 | 60.9 / 38.5 | 18.4 / 16.7 | 17.3 / 16.7 | 17.7 / 16.8 |
| Late frames of 1,600 | (591 drops) | 628 | 95 | 72 | 108 |
| Main thread CPU per DS frame (ms) | 8.37 | 8.74 | 1.23 | 1.21 | as 4 |
| Emulation thread and its workers (ms) | – | – | 7.96 | 8.04 | as 4 |
| llvmpipe's threads (ms) | 119.8 | 114.1 | 48.7 | 47.8 | as 4 |

| *Frame rate 120* | Before | Off | 2 | 4 | Auto |
| --- | --- | --- | --- | --- | --- |
| Time for the 1,600 frames (s) | 71.4 | 77.7 | 30.8 | 31.0 | 30.9 |
| Field: frames / pictures a second | 15.1 / 15.1 | 14.5 / 14.5 | 57.2 / 7.3 | 57.2 / 7.4 | 56.5 / 8.2 |
| Battle: frames / pictures a second | 25.6 / 25.6 | 25.2 / 25.2 | 60.2 / 1.4 | 60.3 / 0.8 | 60.0 / 1.3 |
| Frame time, field / battle (ms, wall) | 63.5 / 39.0 | 64.8 / 40.0 | 17.5 / 16.7 | 17.7 / 16.9 | 17.9 / 16.7 |
| Late frames of 1,600 | (612 drops) | 669 | 78 | 111 | 70 |
| Main thread CPU per DS frame (ms) | 8.36 | 8.97 | 1.34 | 1.38 | as 4 |
| Emulation thread and its workers (ms) | – | – | 8.30 | 8.69 | as 4 |
| llvmpipe's threads (ms) | 119.7 | 115.3 | 48.9 | 49.4 | as 4 |

(Before had no late-frame column; its log counts the times it dropped time,
about the same thing. The frame times are wall time per DS frame from the
frame log: with Off one thread does all of a frame's work and waits for
llvmpipe; pipelined, the emulation's frame, paced to the console's.)

What it means:

- **The game keeps time.** With 2 threads or more the emulation runs at
  59.8 frames a second on the field and in the battle, in the frame-rate
  path too, where before it ran at 15 to 26 and paused or dropped time:
  the "game ran behind" pause is not used when pipelined, since the
  emulation never waits for present. The run's 4 s over 26.7 are the
  loads (the battle's start, the scene changes), where most of the late
  frames are.
- **The main thread does a seventh of the work**: 1.2 to 1.4 ms of CPU a DS
  frame instead of 8.4 to 9.0. The emulation's 8 ms a frame (the game's
  code, the ARM7, the geometry engine, the 2D lines, the packet's copies)
  moved to its own thread, which has 8.7 ms of the 16.7 to spare.
- **On this machine, the pictures are the limit.** It has no graphics card:
  llvmpipe does the GPU's work on the same 4 cores as the emulation. At 4x
  widescreen a picture takes it 40 to 80 ms on its 4 threads, and a
  battle's captures about 8 ms a frame (the time split above); a battle
  makes a capture each frame, and each must be made, since the next one is
  made from it. So with the game at full speed,
  llvmpipe shows 7 to 10 pictures a second on the field and 1 to 3 in the
  battle, where Off showed every frame of a game running at a quarter to
  half speed. With 120, the pictures between are left out: there is no time
  for them. On a computer with a graphics card the same work is a small
  part of a frame, and the pictures follow the game.
- Off is as before: the same code, the same pictures (the determinism tests
  below), and the same speed within the noise of these runs.

The CI machines are like this one (no graphics card, llvmpipe): their
numbers measure the processor's share, not what a player with a graphics
card sees.

### Where the time goes now, and native code for the game's functions

Measured again on the same machine (4 cores, llvmpipe), with all the work
since, by the scripted runs above (unthrottled, sync mode, mean per DS
frame in ms; 4x is 4x widescreen):

| Run | Total | Emulation (game code, ARM7, DMA, geometry, 2D lines and captures, scene) | Largest GPU parts |
| --- | --- | --- | --- |
| Field 1x | 35.3 | 5.2 | 3D raster 16.2, 2D 7.3, scene 2.7 |
| Battle 1x | 29.1 | 6.7 | 3D raster 12.8, 2D 4.1, scene 1.8 |
| Menu 1x | 26.2 | 5.0 | 3D raster 8.8, 2D 7.4, scene 1.3 |
| Field 4x | 62.4 | 6.5 | scene 18.4, compose (bottom) 17.1, present 11.9 |
| Battle 4x | 51.3 | 7.3 | present 11.1, compose (bottom) 10.1, scene 9.7 |
| Menu 4x | 132.7, now 57.7 | 5.6 | compose (bottom) 88.8, now 14.3; present 12.0 |

The menu at 4x was the one large cost that could go: compose blurred the
field under the menu for each pixel of each frame (up to 81 places of four
texels each). It is now blurred once for each capture (above); the picture
is within 2 of 255 of what it was.

`perf` over the battle run at 1x (1,600 frames): llvmpipe's shaders have
79 % of the samples, the program 10 %, the translated game code (the
game's own functions, `bright-dawn-game.so`) 0.8 %; the hottest of the
program's functions (video memory reads, the processor's 3D lines for the
captures, the 2D lines, the bus) are each under 0.7 %. Native versions of
the game's functions in place of the translated ones would therefore save
less than 1 % of the time, and none was made: the time is in the graphics
work, which a graphics card does in a small part of a frame.

### The thread model

Settings, Graphics, *Worker threads* (Auto, Off, 2, 4, 8; `--threads` for a
run) sets how many threads the drawing may use. Auto is as many as the
computer has processors, at most 8, and Off on a computer with one. With
Off, everything runs on one thread, as before this work. With more than one,
from the start of the game:

- **The emulation thread** (`emulation`, 16 MB of stack, the crash log's
  alternate signal stack: `platform::guard_thread()`) runs the console:
  the game's code, the ARM7 and the sound, DMA, timers, the geometry
  engine, the 2D lines and the captures the game reads back, the 3D scene
  for the GPU, the sound's mix (`GameScreen::emulation_frame()`, called at
  each frame's end from `Console::on_frame`). It owns the console and
  everything in it; no other thread touches the console while it runs. It
  keeps time on a frame clock of its own (`SDL_DelayPrecise` to the next
  frame's time), so it never waits for vsync, present or the pictures
  between game frames. The save file is written by the save keeper's own
  thread from a copy of the chip (`nds::SaveKeeper`): it never waits for
  the disk either.
- **The main thread** owns the window, SDL's events, the menus, the
  settings, the GPU and everything drawn (`GameScreen::run_pipelined()`):
  each frame's GPU captures, the 2D and 3D passes, the compose, the
  scaling, present and the vsync wait, and with *Frame rate* the pictures
  between game frames, drawn with a 3D scene builder of its own from the
  copies the frame left (`nds::Display::scene_between()` is static: it
  reads only what it is given).
- **Workers** (`core::Workers`): the processor's 3D draws its lines on
  *Worker threads* minus one of them, each line written by one thread only.
- The others, as before: SDL's audio thread, the hang watch, the asset
  dump's writer, llvmpipe's threads.

**Frames handed over.** At the end of each frame, the emulation thread
copies what the drawing reads into a `FramePacket` (`app/frame_packet.h`):
the two screens' pictures and sides, the 2D lines and the video memory the
GPU's 2D reads, the 3D scene, the capture and its recipe, the 3D registers
and, with *Frame rate*, the scenes kept and a copy of video memory for the
pictures between. It hands the packet over through a `FramePipe`
(`app/frame_pipe.h`): a queue of at most 8 packets, made once and used
again, under one mutex with one condition variable. The main thread takes
them in order, makes each one's GPU capture (the next capture may be made
from it), and draws and shows the newest; the others' pictures are not
shown, as the frame clock leaves out pictures when the computer cannot keep
up. Nothing spins: the emulation thread sleeps on the condition variable
only when the queue is full (the main thread is 8 frames behind) or held;
the main thread sleeps there until a packet comes or the next picture
between is due. The rendering code reads a `FrameView`, pointers into the
console (Off) or into a packet, so the same code draws both ways.

**The main thread's hold.** Whatever changes the console (the menu, a
setting, the debug hotkeys, a GPU failure) holds the emulation between two
frames first (`FramePipe::park()`, returning once it is held), as if both
ran on one thread, and lets it go after. The emulation thread never reads
the settings or the window: the main thread publishes what it needs (an
`EmulationConfig`, the input sampled at that moment) under a mutex, and the
emulation thread takes a copy at the start of each frame.

**The GPU's backlog.** The main thread only hands work to the GPU; a slow
one (llvmpipe) does it later. Without a limit, the work handed over and what
it holds (Vulkan's descriptor sets, uniform buffers) grew until the process
had no memory mappings left. With the emulation on its own thread, the
main thread waits, before it presents a picture, until the GPU has done
the passes of all but the last 2 pictures (`Hardware3D::set_most_in_flight()`,
`picture_done()`), and each picture waits for the swapchain before present.
The limit counts pictures, not passes: a limit of 3 passes made the title
screen (4 passes a picture: its capture, both screens, the top screen made
smaller for the small top screen) wait for the GPU within its own picture,
each frame, so that the CPU's and the GPU's work no longer overlapped there.

**Determinism.** The emulation runs exactly the same code at the same
emulated times with any number of threads: only host work moved. The input
of a scripted run (`--hold`, `--stick`) is applied by frame number; a
player's is sampled by the main thread and read at the start of the next
frame, as with Off. What a packet holds is a copy, taken at the frame's end,
of what the drawing read from the console at that moment with Off; the 3D
renderer's lines are each written by one worker, so its picture does not
depend on how many there are. `--state-hash FILE` writes, at the end of each
frame, a 64-bit FNV-1a hash of main memory, video memory and its bank
control, the palettes, OAM and the ARM9's registers. Checked:

- `tests/test_frame_pipe.cpp`: packets in order, the hold, a full queue; a
  packet is a copy of what the drawing reads; the state hash is the same
  for frames run alone, again, and with packets taken; the copy of video
  memory reads as the original; the 3D registers carry over; the processor's
  3D is the same bits with 1, 2, 4 and 8 threads.
- `tools/perf/compare_threads.sh BRIGHT_DAWN ROM --data DIR -- inputs`: runs
  the game (a scripted battle, the field, a menu) with Off and with 2, 4 and
  8, and compares every picture captured and the state hash of every frame.
- CI's *threads* job runs the unit tests under ThreadSanitizer
  (`-DBD_SANITIZE_THREAD=ON`).

Run with the cave save (every picture captured from frame 790 or 800 on,
and the state hash of every frame), each the same as Off:

| Run | Threads | Pictures the same | Frames with the same state |
| --- | --- | --- | --- |
| Field and battle, 4x widescreen, 120 | 4 | 161 of 161 | 1,600 of 1,600 |
| The field's menu opened and used, 4x widescreen, Original | 2 | 43 of 43 | 1,000 of 1,000 |
| Field and battle, 1x, 4:3, Original | 2 and 8 | 81 of 81 each | 1,600 of 1,600 each |
| Bottom screen only, field and battle, 4x widescreen, 60 | 4 | 51 of 51 | 1,300 of 1,300 |
| Field and battle, 1x, 4:3: the program before this work against Off | – | 81 of 81 | (no hash before) |

Pipelining is left off (with a line in the log saying why) where a run
needs the console and the drawing in step: Off, one processor, the debug
pause and step, `--dump-3d`, `--check-2d`, the frame log's sync mode and the
performance report. The thread count is read at the start of the game; a
change to or from Off takes effect at the next start.

### SIMD paths

`core/pixel_kernels.h` holds the pixel loops that are a loop over plain
pixels with no table and no branch per pixel, each in a plain C++ version
(the definition) and in SSE2 and AVX2 (x86-64) and NEON (arm64) versions:

- `six_to_rgba`: pictures of six bits a part into the bytes a texture
  takes (`gfx::to_rgba_bytes`: each screen the processor draws, uploaded
  every frame).
- `blend_555`: a display capture's blend of two sources, a line at a time
  (`Display::capture_line`, source 2 and 3).

The version is chosen once, by what the processor has (`cpuid` on MSVC,
`__builtin_cpu_supports` elsewhere; the AVX2 functions are compiled with a
target attribute, so the rest of the program needs no AVX2); SSE2 is in
every x86-64 processor and NEON in every arm64 one. `BD_SIMD=plain`, `sse2`,
`avx2` or `neon` chooses one (no better than the processor has) to compare
them. `tests/test_pixel_kernels.cpp` checks that every version available
gives the same bits as the plain one: every value of the 18 bits of a pixel,
every pair of parts at every pair of weights, and lengths that leave a
plain tail.

The 2D lines (`DisplayEngine::draw_extended`, `draw_layers`, `blend`), the
processor's 3D texels and the texture decoding are not loops of this kind:
each pixel reads video memory through the banks' mapping and a palette, with
a branch on the layer, the mode or the format. On this machine they are
each under 0.3 % of the samples, and the decoded textures are cached.

### SIMD gains

`BD_SIMD` and a benchmark of the two kernels (best of 200 runs, this
machine):

| Kernel | Plain | SSE2 | AVX2 |
| --- | --- | --- | --- |
| `six_to_rgba`, 1366 x 768 pixels (µs) | 1,300 | 554 | 315 |
| `blend_555`, a 256 x 192 capture (µs) | 192 | 38 | 36 |

In a frame: two processor-drawn screens are 98,304 pixels (0.12 ms plain,
0.03 AVX2), and a blended capture 0.19 ms plain, 0.04 SSE2. A quarter of a
millisecond at most, on the emulation thread.

### What else was measured, and left as it is

- **The 2D lines in bands of scanlines.** The 2D pictures are drawn by the
  GPU; the processor draws 2D lines only for battles and the captures the
  game reads back: 2.5 to 3.3 ms a frame, on the emulation thread, which
  has 8 ms of each 16.7 to spare. Bands would need each line's register
  writes recorded and replayed per band; for at most 3 ms on a thread that
  is not the limit, it was not done.
- **The processor's 3D** already draws its lines on the workers (one line,
  one thread), now as many as *Worker threads* says; its decoded textures
  are cached. Its share of the battle: 1 ms a frame.
- **Upscaling and the GPU's passes** are llvmpipe's, on its own 4 threads
  already; with a graphics card, the GPU's.
- **The sound.** Pipelined, the mix, the replacement music and the
  resampling run on the emulation thread, off the main thread. In the
  battle's profile they are 0.02 % of the samples (under 0.05 ms a frame):
  a thread of their own would cost more in hand-over than it saves. The
  samples are the same as before.
- **Background work.** The save file is written on a thread of its own
  (above). The GPU's pipelines are made when the game opens, before its
  first frame; replacement music is read from disk a little at a time as
  it plays (`audio::VorbisFile`); nothing else is loaded while the game
  runs.
- **LTO** (`-DCMAKE_INTERPROCEDURAL_OPTIMIZATION=ON`, GCC 13): the same
  unthrottled run (1x, Off, 1,600 frames), twice each: 47.0 and 49.0 s
  without, 48.3 and 52.4 s with. No gain to measure: the program's own code
  is a small part of a frame, and the game's code is in the game library,
  which the game builder compiles on the player's computer. Not used.
- **PGO** needs a profile of the program running the game, and so the
  game's ROM: CI has none, and a profile made from a run of the game is not
  kept in this repository. The code it would speed up is the same small
  part as LTO's. Not used.
- **The ARM7 or the game's code on threads of their own** would change
  when each processor sees the other's writes, and so the game's timing;
  not done (it would need the owner's go-ahead first).

## Building the game from your ROM

`silver-dawn` interprets every instruction of the game. The game builder makes
the game library instead (`silver-dawn-game.dll` on Windows,
`silver-dawn-game.so` on Linux): the game's code translated to C++ and
compiled for your computer, which `silver-dawn` loads when it plays, with the
interpreter behind it for whatever was not translated. The translation is
made from your ROM, on your computer; it is the game's own code, so it is
never in this repository or in a package.

In the launcher, *Build the game* does it, and shows its steps, its progress
and its output, with a button to stop it. Nothing needs installing first:

- **The compiler** is Zig 0.16.0 (its Clang), downloaded from the Python
  Package Index, its checksum checked, once: the launcher gives the builder
  `--tools-dir` (`tools` in the user data folder), where it is unpacked into
  `zig-<version>/` with a mark of its archive's SHA-256 and used again while
  the mark is the pinned one, with Zig's global cache beside it. A new pinned
  version is downloaded and the older folders removed. Without `--tools-dir`
  (from the command line) it goes into the temporary folder and is deleted
  with it; `--only-compiler` gets it and stops (CI checks that a second run
  downloads nothing). *Compiler*
  (Settings, Advanced, Setup) names one of your own instead, such as `clang++` or
  `g++`.
- **Python**, which runs the builder and the translator: on Windows, if none
  is installed, Python 3.13 is downloaded from NuGet once (checked and
  unpacked with Windows's own `curl` and `tar`) and kept in
  `tools/python-<version>/` for the next builds (app/fetch.h).
  Elsewhere the system's Python 3.10+ is used.

The build needs about 2 GB of free space while it runs, and a few minutes on
four cores. Only the library stays, in `game` in the user data folder, with
`build.log`, everything the build printed, beside it. A library is used only
by a `silver-dawn` with the same game key (`silver-dawn --game-key`): a key
of what the library is made from: the translator's files (`tools/translator`,
but its README and `check_runtime_header.py`), the runtime files compiled into
it (`ds_cpu.h`, `translated_table.h`, `game_library.h`,
`game_library_glue.cpp` under `builder/src/runtime`), and the builder's
`LIBRARY_REVISION` (`tools/gamebuilder/build_game.py`), each with its lines
ended in LF. The rest of the builder's script (its steps, messages and jobs)
is not part of it: raise `LIBRARY_REVISION` by one when a change to it makes
a library other than before (the compiler's flags, how the files are put
together). An update that changes none of them needs no new build; one that
changes any of them does, and the launcher sets the game up again.
`tools/ci/game_key.py` makes the same key (CI compares it with the
program's), and the keys of earlier releases, which were made from every
builder file byte for byte (so that a Windows checkout had a key of its own):
`src/runtime/earlier_game_keys.h` lists them with the key of now their files
make, and a library built for one of them is used while that is this
program's key (`tools/ci/test_game_key.py` checks the table against the
releases). Until v0.1.0-pre.469 the library was called `bright-dawn-game.dll`
(`.so`): the program renames it at its start
(`app::rename_old_game_libraries`) and uses it as it is. Settings, Advanced, *Play the built game* turns it off; `--interpret-only`
does the same for one run.

### When the game is set up again

A game library is set up again only when one of two things changed:

- **The program's code in the ROM**: `program_code_id` (`src/app/build_tools.h`),
  a CRC-32 over the main program and every overlay (number, load address and
  bytes). Each code has its own library (`game/<id>/`) and save. A ROM whose
  data alone changed (texts, maps, graphics, the header) keeps its code, its
  library and its save: no setup. A mod whose code changed and that has no
  library of its own plays with the release's library, what it changed
  interpreted (the release's code is kept for it in `release-code.bin`), so a
  mod built again in Silver Dusk needs no setup either while the release's
  library is usable.
- **The game key** (`BD_GAME_KEY`, above): the translator, the runtime files
  compiled into the library and the builder's `LIBRARY_REVISION`. A new
  version of the program that changes none of them keeps every library, and
  so does one that changes only the builder's steps or messages.

When a setup is needed (`app::launcher_opening`), the launcher decides where:

| Before on this computer | The launcher opens |
| --- | --- |
| nothing (no game known, no ROM remembered, no game library in `game/`) | with no settings file yet, first the first start's card (a window or full screen, and the quality, preselected for this computer); then the Play page, which asks for the ROM; the setup starts on its card once one is chosen, with the music pack |
| a game known, a ROM remembered, or a game library of any version | the Play page, the setup started by itself on its card (bar, step, time, Stop, log behind Details) |

Either way Play waits until the game is set up: while it runs, and after it
failed or was stopped (the card then has *Set it up again* and what went
wrong). Only *Play the built game* switched off in the settings lets the game
be played interpreted. A newer version found meanwhile is offered on the card
with *Update now*.

For a mod without a library of its own whose release's library is of an
older game key, the release's library is set up again from the player's
unchanged ROM (from the games known), not the mod's: the mod borrows it as
before. *Translate the mod fully* sets up the mod's own. The launcher's look
is drawn by the program itself and needs nothing of the ROM, so it is the
same before and after a setup, with the European and the American ROM.

### The launcher's look (a rule)

Players only ever get the dressed launcher: wooden planks, the pages on
ribbons, and cards of parchment. The first start, a setup needed again
(after an update, for a mod built again with changed code, for a game
library that is missing, of another game key or damaged), an update found
and every page are drawn in that look; the plain full-window pages of
before (the old setup page) never come back, not for a test build either.
Something new on the way into the game is a card or a page of the dressed
launcher. Two checks hold this, and no release is made while either fails:

- `tools/ci/check_dressed_launcher.py` (CI, with its tests in
  `tools/ci/test_check_dressed_launcher.py`) refuses a `look()` that can be
  null, a `Launcher::draw` that draws anything but `draw_dressed`, a window
  of its own (`ImGui::Begin`) in `launcher.cpp` outside `draw_dressed`, a
  plain setup page (`draw_setup`, `setup_`) or its heading, and a way to
  open the launcher (`app::LauncherOpening`) other than the three known ones.
- `build_tools_always_opens_the_dressed_launcher` (`tests/test_build_tools.cpp`)
  goes through every combination of a first start, no ROM, a missing
  library, another game key, a damaged library, a mod with new code and an
  update found, and checks that each opens one of those three ways.

From a source tree or a package, the same builder runs from the command line:

```bash
python3 tools/gamebuilder/build_game.py path/to/your-rom.nds --program build/silver-dawn
```

`--program` is the `silver-dawn` the library is for: it reads the game's code
out of the ROM (`silver-dawn --extract-code ROM FOLDER`) and names the version.
`--out` chooses where the library goes, `--compiler` a compiler of your own,
`--keep-temp` keeps the temporary folder for a look inside.

The built game gets as far as the interpreted one, to the name entry, and
runs about twice as fast (a release build on four cores: 600 frames in 11
seconds instead of 24, unthrottled). See [docs/BOOT.md](BOOT.md).

## Building

Requirements: CMake 3.20+ and a C++20 compiler. The window, `silver-dawn`,
uses SDL 3: the build downloads release 3.4.12 from the SDL project, checks it
against its SHA-256 and builds it in (`-DBD_SYSTEM_SDL=ON` uses an installed
SDL 3 instead; `-DBD_BUILD_APP=OFF` leaves the window out). On Linux, SDL
needs the development headers of the window systems it should support, for
example on Ubuntu `libx11-dev libxext-dev libxrandr-dev libxcursor-dev
libxi-dev libxfixes-dev libxss-dev libwayland-dev libxkbcommon-dev
wayland-protocols libegl-dev libudev-dev`; without them it builds for none
(`silver-dawn --video-drivers` lists what a build has). The tests that execute DS code
also need Python 3.10+ and Clang with its ARM backend, LLD and llvm-objcopy;
without them those tests are listed as disabled and everything else builds. Verified with GCC 13 and Clang 18
on Linux and with MSVC 2022 on Windows (CI). macOS should work but is
unverified: the CI job for it was never given a runner, so it was removed from
the matrix.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
```

```bash
cmake --build build
```

```bash
ctest --test-dir build --output-on-failure
```

Developer options: `-DBD_SANITIZE=ON` (AddressSanitizer + UBSan on GCC/Clang),
`-DBD_WERROR=ON` (warnings as errors), `-DBD_BUILD_TESTS=OFF`,
`-DBD_STATIC_RUNTIME=ON` (self-contained binaries, as used for releases).
Video clips need libvpx and libopus (Ubuntu: `libvpx-dev libopus-dev`;
Windows: vcpkg, see "Video clips" above); without them the build leaves
clips out.

## Using bdtool

```bash
build/bdtool validate path/to/your-rom.nds
```

```bash
build/bdtool survey path/to/your-rom.nds
```

| Command | Purpose |
| --- | --- |
| `validate <rom>` | Exit status 0 only for an intact, recognised copy of the game |
| `info <rom>` | Header, program sizes, SDK version, and how the overlays are stored and whether they decode to the expected size |
| `list <rom>` | Every file in the ROM file system |
| `survey <rom>` | Classifies the contents by format, including archive members and compressed data, and summarises the overlays |
| `extract <rom> [--out DIR] [--code] [PATH...]` | Writes files to the per-user data directory; with `--code`, also the decompressed program code and a manifest of where each part loads |
| `boot <rom or code directory> [--instructions N]` | Runs the game's start-up code in the interpreter and reports what it asked of the machine. A development diagnostic; it does not run the game |

### How you can help

Build the repository, run `bdtool validate`, `bdtool info`, `bdtool survey` and
`bdtool boot` on your ROM and share the output, including its first line, which names the build. It
contains file names, sizes, addresses and statistics only, no game content. [docs/ROM_SURVEY.md](ROM_SURVEY.md) lists the questions that
are still open.

## No game data in the repository

Players bring their own ROM. Nothing taken or made from it belongs in the
repository: no ROM or save, no extracted or translated code, no game
library, no patch (.xdelta), no dumped textures, sounds or models, and no
packs painted or built on them. `.gitignore` keeps these out by accident;
CI also runs `tools/ci/check_no_game_data.py`, which refuses any tracked file
that has a DS cartridge header (whatever its name), a game-data ending, the
name of a file extracted from a ROM, a dump folder, or more than 3 MB. No
release is made while it fails.

To have the same check before every commit:

```sh
printf '#!/bin/sh\nexec python3 tools/ci/check_no_game_data.py $(git diff --cached --name-only --diff-filter=AM)\n' > .git/hooks/pre-commit
chmod +x .git/hooks/pre-commit
```

## Both releases

Every feature, fix and build step works with the European release (game
code BO5P) and the American one (BO5E, "USA, Australia"), version 0 of
each. Their programs are the same code at slightly other addresses (the
American ARM9 program 0xC0 bytes shorter, overlay 0 0xC0 to 0x1A0), so a
feature never writes a game address into its code: it puts each in
`src/game/release.h` (the game's state and the field, which several features
share) or in its own `kEurope` and `kUsa` tables, the American one found by
matching the code around the European address in both programs (never
guessed). The language the game shows differs too: the American release
has its texts in English and Spanish only, and shows English for a console
set to another language (`assets/game_text.h`).

Two checks keep it so:

- In CI, without a ROM, `tools/ci/check_both_releases.py` refuses a table
  of one release only (or of other lengths, or with an address 0), an
  American address that is not the European one moved by one of the known
  amounts, a game address written into a feature outside such a table, and
  a line that asks for the European release alone (unless it says why with
  a `both-releases:` comment, or is listed in the script). No release is made
  while it fails.
- Before every release, on both ROMs, the headless check
  `tools/check_both_releases.sh` (`tools/release_smoke.py`). It runs the
  program without a window from the same save in each release and prints a
  table of PASS and FAIL: the title, the save, the field with the party
  following, the quick heal, the Psynergy wheel, the game's menu opened and
  closed, the R shortcut's texts, the sound, and with `--battle-save` a
  battle. **It must pass on both releases before a release is made.**
  First it runs `tools/gamebuilder/compare_releases.py` (a few minutes):
  the translator finds the functions of both releases' code as it does for
  a game library, and each is looked for in the other release's code; it
  fails when more than a few are translated in one release only, when more
  than a few of the places inside functions where translated code is
  entered too (where a thread can be resumed) are entered in one release
  only, or when a line of `tools/translator/known_entries.txt` does not hold
  the same code's place in both.

The translator's known entries (`tools/translator/known_entries.txt`,
places the game was seen to enter that the analysis does not find) hold
each place in both releases, the European first: the translator takes the
release's own column, from the game code `--extract-code` writes into the
code's `manifest.txt`. New ones come from not-native logs of either release
with `tools/gamebuilder/harvest_entries.py --eu-code DIR --us-code DIR
--release BO5P|BO5E LOG...`, which finds each place in the other release's
code (`tools/gamebuilder/release_match.py`). The places inside a function
where a thread can be resumed (the head of a loop, the instruction after a
BIOS call) need no entry: the translator lets a function be entered there.
They are part of the game key:
a change makes every player build the game library once more.

```sh
tools/check_both_releases.sh --binary build/silver-dawn \
    --eu ~/roms/BO5P.nds --us ~/roms/BO5E.nds --save ~/saves/patchers-place.sav \
    --battle-save ~/saves/world-map.sav --out release-check
```

With `--full --stations LIST` (a station and its save a line, your own
file: `tools/playthrough/README.md`) it then plays the stations of a run
through the whole game with both ROMs (`tools/playthrough/stations.py`,
into `release-check/stations/`, about an hour and a quarter with the
processor's 3D): every step must pass in both releases, with the same
results. Run it so before every release.

The save is one on the field in Patcher's Place with a member hurt and one
who knows a healing Psynergy (one save serves both releases); the game
libraries are taken from the user data folder's `game/` (the launcher builds
them, the American one in `game/9bcb2552/`). `release-check/` holds the
pictures, logs and sound of the run: never commit it.

## Code map (graphify)

[graphify](https://github.com/Graphify-Labs/graphify) maps the repository's
code and docs into a graph that can be asked questions, which is quicker than
searching the files. Claude Code uses it on this project (see
[CLAUDE.md](../CLAUDE.md)); anyone can.

```bash
uv tool install graphifyy==0.9.112
```

```bash
graphify update .
```

The map is made on your computer, without a model, in about 20 seconds, in
`graphify-out/` (not committed). It holds only files git would keep:
graphify follows `.gitignore`, so your ROM and anything made from it are never
read. `.graphifyignore` leaves out Dear ImGui. Then, for example:

```bash
graphify query "how does translated code fall back to the interpreter"
```

```bash
graphify explain "TranslatedEntry"
```

`graphify-out/graph.html` shows the map in a browser.

## Repository layout

```
src/core       Error handling, bounds-checked byte access, checksums, the log
src/platform   Operating-system services: per-user data directory, frame pacing,
               the settings file, crashes noted in the log
src/rom        ROM validation, file system, archives, decompression, format detection
src/runtime    Runs translated code, with the interpreter behind it
src/nds        The console around the processor: memory, registers, interrupts, timing, BIOS calls
src/gfx        Where the screens go in a window; their pixels for the window system
src/input      Bindings of keys and controller buttons, scripted input
src/ui         Silver Dawn's settings, described; following the game builder
src/debug      The frame log, the frame stepper, the performance report, the known GPU issues and the asset dump
src/media      Video clips: the WebM file, the VP9 and Opus encoders, timing and step-downs
src/app        silver-dawn: the window (SDL 3), launcher, settings book, game screen
tools/gamebuilder  Builds bright-dawn-game from the user's ROM
tools/translator   Machine code to C++
tools/release      Writes the description of each pre-release
tools/status       The project map: its data, and what makes the README's part and the page
third_party    SkyEmu's ARM core (the interpreter) and Dear ImGui, MIT licence; the licences
               of libvpx and Opus, which are linked in
tools/bdtool   Command-line inspection tool
tests          Unit and end-to-end tests, with a synthetic ROM generator
tests/guest    Guest test corpus: reference results for executors of DS code
docs           Assessment, roadmap, architecture, and what has been learned about the game
```
