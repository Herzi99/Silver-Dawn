<h1 align="center">Silver Dawn</h1>

<p align="center"><i>Golden Sun: Dark Dawn</i> as a native PC game, with its mod builder built in.<br>
Its own project, built on <a href="https://github.com/BoneyKK/Bright-Dawn">Bright Dawn</a> by BoneyKK, with
<a href="https://github.com/Herzi99/SilverDusk">Silver Dusk</a> inside.</p>

<p align="center"><i>Die deutsche Übersetzung steht <a href="#deutsch">weiter unten</a>.</i></p>

Silver Dawn is a native PC version of *Golden Sun: Dark Dawn* (Nintendo DS,
2010), made by static recompilation: the game's own code, read from a ROM you
supply, is translated to C++ and compiled for your computer, with an
interpreter behind it for whatever is not translated. It is built on Bright
Dawn and adds a way to play and make mods, more of the game running natively,
and new ways to see the game on a wide screen. It runs on Windows and Linux.

## Download and start

1. Download `silver-dawn-windows-x86_64.zip` (or the Linux package) from the
   [Releases page](https://github.com/Herzi99/Silver-Dawn/releases) and unpack it.
2. Start **`silver-dawn.exe`** (on Linux `silver-dawn`). Only this one: Silver
   Dusk's town builder (`SilverDusk.exe`, next to it) is started from inside.
3. Drop your own ROM of *Golden Sun: Dark Dawn* (Europe, BO5P, or USA, BO5E)
   on the window. The first time, the game is built from it for your computer
   (some minutes; Python and the compiler are fetched by themselves, once, and
   kept for later builds), then
   **Play**.

- **Playing a mod:** drop the mod's patch (`.xdelta`) on the window after your
  ROM. Silver Dawn applies it itself (no patching tool needed), writes the
  patched ROM next to yours, builds it and plays it. A **mod package**
  (`.sdmod` from Silver Dusk, or a folder or zip with its `.sdmod.json` and
  patches) holds a patch for each release: Silver Dawn takes the one for your
  ROM (Europe BO5P or USA BO5E), checks it and your unchanged ROM by their
  SHA-1, and says so plainly when the mod has no patch for your release.
- **Mod updates:** a mod installed from a package with an update source (a
  GitHub repository or a manifest's address) is checked with the program's
  own update check; the Mods page then shows "Update for <Mod>: x.y to x.z",
  and one click downloads the new patch for the same release as before
  (https only, its SHA-1 checked), backs up the mod's save, applies it to your
  unchanged ROM and sets the mod up again; the save goes on with it.
- **Making a mod:** the **Silver Dusk** page in the menu, next to Play, opens
  your ROM in Silver Dusk's town builder. The ROM it writes is taken over by
  itself, built for your computer and played.

Questions (which ROM, phones and handhelds, screen layouts, saves, updates,
reporting a problem)? See the [FAQ](docs/FAQ.md).

## What Silver Dawn adds to Bright Dawn

| | Bright Dawn | Silver Dawn |
| --- | --- | --- |
| **Mods** | Not part of it: a patched ROM is played like any other | Silver Dusk's town builder and editors come with it and open from the menu; a mod's `.xdelta` or `.sdmod` package dropped on the window is applied, built and played; mods with an update source are updated with one click |
| **Saves and built games** | One of each | One of each per game: the original and every mod keep their own save, so they never mix; a mod that changes only data plays with the original's built game |
| **Native code** | The translator finds what it can by itself | It also knows the places the game was seen to jump to through tables and pointers, and the game's own patched branches are taken natively: in a test in the Goma cave, the instructions left to the interpreter fell from 2.5 million to 1.1 million, nearly all of them the copy protection's, which decrypts itself as it runs |
| **Wide screens** | The two screens side by side or stacked | Also a side column: the field large, beside it the party as the game's menus show it (faces, HP and PP) and the field seen from above; one screen above the other with the touch screen larger; the 2D sides filled at 21:9 |
| **Mouse wheel** | | Opens the game's own menu on the field and turns its pages; there, and in battles, a left click beside the game's icons confirms (A), on one it is a touch, and a right click goes back (B) |
| **Screen filter** | Sharp pixels with smooth edges | Also smooth (bilinear) or sharp (nearest) |
| **Recommended settings** | The same defaults on every computer | At the first start, the picture and graphics settings that suit the display and the graphics card: the top screen in a column beside the touch screen on a wide display, widescreen as wide as there is room, the window as large as fits, MSAA 4x (2x on integrated graphics); a setting you changed stays. Settings, Picture, Recommended settings sets them again |
| **Quick heal** | | On the field, a click or touch on the heal icon at the top right of the touch screen (the R slot), or R, heals the whole party with the healing Psynergy its members know, paying their PP as if each spell were cast from the menu; if one of them knows a reviving Psynergy, those who are down come back too. The slot shows the game's own Cure icon, greyed when no one can heal, and the game's healing sound plays. Settings, Game, Quick heal switches it off (R is then the game's Psynergy shortcut again) |
| **Psynergy wheel** | | On the field, hold the right mouse button: the party's field Psynergy are shown around the mouse; point at one and let go to cast it. The member who casts it pays the PP |
| **Party walks behind** | | On the field, up to three members of the party walk behind the leader, as in the earlier Golden Sun games, and hide where the game has the leader climb, ride or jump |
| **Trackers and training grounds** | | Every Djinn by element with where to find it, and every chest by place in story order. At the training grounds the keeper sets up practice battles: the enemies (bosses you have beaten too), their strength and your party |
| **More for the game** | | Enemy HP bars in battles, battle and walking speed, fewer or more random battles, skipping the opening, a question before quitting without saving (Settings, Game) |
| **HD text** | | The text of speech bubbles, menus, shops and battles drawn sharp at the window's size, in place of the DS's small letters (Settings, Picture) |
| **Texture packs** | Pictures of a texture's size | Also pictures 2, 4 or 8 times its size, drawn in its place |
| **Updates** | | The launcher shows a new version, and Update now downloads it, puts it in place and starts it; saves are backed up first. After an update a What's new page lists the changes since the version you had |
| **Languages** | | The launcher, the settings and the menus in English, German, French, Italian and Spanish, as your computer is set |
| **Beside Bright Dawn** | | Its own folder for settings, saves and logs (`SilverDawn`), so both can be installed at once |

Silver Dawn began as a fork of Bright Dawn and is now developed as a project of its own: it no longer follows Bright Dawn's changes. Its core, the translator, the console model and much more, is Bright Dawn's work by BoneyKK, kept under its licence (see [Credits and thanks](#credits-and-thanks) and [Licence](#licence)).

## ROM and asset disclaimer

**Silver Dawn, like Bright Dawn, contains no part of the game.** This repository and its
packages hold no ROM, no game code, no pictures, no sound and no other game
data, and they never will (the quick heal's icon, `assets/quick_heal.png`, is
Silver Dawn's own picture, not the game's). To play, you need a ROM image dumped from a
cartridge of the game that you own. Please do not ask for ROMs, or post
links to them or any game data, in issues.

Found a problem? *Report a problem*, in the launcher (Log) or the pause menu
(Escape), opens the [report form](https://github.com/Herzi99/Silver-Dawn/issues/new/choose)
filled in with your version and system, and the folder of the logs: attach
the log, never the ROM, saves or other game files.

Everything Silver Dawn takes from the game is read from your own ROM on your
own computer, while it runs: the launcher's pictures and font, and the game's
code that the game builder translates and compiles. What it makes from your
ROM stays in your per-user data directory. 

Recognised releases, by cartridge game code: `BO5E` (USA), `BO5P` (Europe),
`BO5J` (Japan). Silver Dawn's own features (quick heal, Psynergy wheel,
party walking behind, trackers and the others) work with the European and
the American release.

*Golden Sun* is a trademark of Nintendo. Bright Dawn is a fan project, not
affiliated with or endorsed by Nintendo or Camelot Software Planning.

## Roadmap and current state

In short: **playable into the late game.** With the European release the
game has been played without problems from its opening to the first arrival
in Belinsk (mid to late game); the parts after that have not been tried yet.
The American release runs the same build with every feature. Music and sound
effects play, and the game's save is kept between runs. Every part in detail:
[docs/STATUS.md](docs/STATUS.md).

The project map below shows each part of Silver Dawn, how the parts connect,
the state of each, and what comes next.

<!-- project-map:start: made by tools/status/render_map.py from tools/status/project_map.json; change that file, not this part -->
**Last change** (27 December 2026): The party no longer floats in the air behind the leader in the clouds above the mountain path: there the companions are not shown, and where the leader jumps from platform to platform they wait until it walks on the ground again. The same with the European and the American release.

![Silver Dawn project map: each part and its status](docs/status/project-map.svg)

| Part | Status | Now |
| --- | --- | --- |
| `rom` | 🟢 Works | Checks the ROM, reads its file system, archives and every kind of compression the game uses. |
| `assets` | 🟡 Partly works | Decodes the menus' pictures and the game's font (NFTR) for the launcher. Texture packs replace the game's textures, also with pictures 2, 4 or 8 times their size. The Debug page dumps the game's 3D textures, sampled sounds and music. Models: not yet. |
| `mods` | 🟢 Works | Silver Dusk, the mod builder, comes with the package and opens from the launcher; the ROM it writes is built and played. A mod's patch (.xdelta) or package (.sdmod) dropped on the window is applied to your unchanged ROM (found among your ROMs if another is set up), checked by its SHA-1, built and played, with a save of its own. A package holds a patch for each release, European and American. A mod with an update source is updated with one click, its save backed up first. Silver Dawn always runs a mod's changed code. |
| `translator` | 🟢 Works | Translates 18,271 functions of the game's code, and the interrupt entry of Bright Dawn's own BIOS, to C++, on your computer, with interrupt polls and instruction counts. Where code puts its own return address in lr before a jump, that address is translated too, and so is the place a saved thread context is resumed at, and code whose address the program loads as a constant (its interrupt handler, for example). |
| `game builder` | 🟢 Works | Downloads its compiler (and Python on Windows) once and keeps it in the user data folder (`tools`) for the next builds. Players build the game and their mods with it; on a computer with many processor threads it runs at most 32 jobs at once. |
| `game library` | 🟢 Works | Builds, loads and runs the whole game, about twice as fast as interpreted. Played without problems from the opening to the first arrival in Belinsk (mid to late game) with the European release; later parts have not been tried yet. |
| `runtime` | 🟢 Works | Runs translated code with the interpreter behind it. Interrupts are taken where translated code polls for them. Calls that never return no longer pile up until the program crashes (the Windows crash after about 7 minutes). Each run writes a log of the places run in the interpreter, with why. |
| `nds` | 🟡 Partly works | The console model runs the game from its opening to the first arrival in Belinsk, with the European and the American release. The game's save is kept between runs, with a copy before each run that changed it; the console's language is a setting. The second processor's music player is written natively. Its clock and power services: not yet. |
| `gfx` | 🟢 Works | Both screens in one window, any size, stacked, side by side or the touch screen alone, sharp pixels with smooth edges. Drawn through Vulkan, or the system's renderer where there is none. 3D scenes by the graphics hardware at up to 8 times the DS's resolution, battles too, with vertices between the DS's pixels so that models move smoothly, on one screen or both, or by the processor. The 2D engines' pictures by the graphics hardware too, pixel for pixel as the processor draws them, except where a display capture needs the processor's. The 3D layer moved across by its scroll (BG0HOFS), line by line, as on the DS, by both. Outlines (original thickness, 1 pixel or off), shadows and fog as on the DS; at 1x the processor's picture, pixel for pixel, with the smoothing of polygon edges; above 1x outlines that meet the models' edges, as wide on every side and smooth, without the costly drawing by the DS's rules; above 1x and in widescreen, MSAA (2x, 4x or 8x, a setting) can smooth the models' edges, the 2D staying sharp. The 2D stays at the DS's resolution: the game does not turn or scale it, so it would look the same drawn larger. Display captures at the same resolution, also where a background shows one turned or made larger (the start of a battle), and above 1x where the game reads one back as a 3D texture. Battle effects above 1x and in widescreen: the swirl at a battle's start sampled smoothly and as wide as the picture, with its rays of light; the motion trail and the swirl in eight bits at the DS's brightness; the menu's and the victory's cross-fade over the whole wide picture; fades and flashes as on the DS. Widescreen (3D) Automatic, the default: the touch screen as wide as the window and the screens' arrangement let it be (up to 21:9), made anew as the window changes, so that the screens fill it without black bars; filling the window, the side column takes the width the touch screen leaves, wider or narrower. Widescreen (3D), a first version, 16:9 or 16:10 (as the Steam Deck's screen; an older settings file's on is 16:9): only the touch screen is wide (the top screen stays 4:3): its 3D scene goes on further at each side (43 DS pixels at 16:9, 26 at 16:10, at every scale), battles too; in battles the 2D goes on to the edges too (the backdrop's whole picture, other backgrounds by their matrix or map, a bitmap that shows a capture with the capture's sides, the battle log made longer, a text box or a picture fixed to the screen not at all, nor what it covers: never mirrored, stretched or by its edge pixel; a picture across the screen in 3D only as far as its texture goes), on the field and in menus every layer goes on at the sides as in battles, by the graphics hardware as by the processor (tiled ones at the same scroll, sprites that reach past the edge, a background fixed to the screen only where what the DS would wrap round to is plain, as the status screen's gradient; the field under a menu blurred as the game blurs it, at the picture's resolution and smoothly, also in the middle), the HUD goes to the wide edges (Widescreen HUD: icons and boxes move to the corners, the status screen's box of numbers too, the help box and the ring of commands made longer, with their text; a touch on a moved icon reaches the game; a speech bubble and its text stay where the game puts them; the acting character's face in a battle with the party's numbers; an element at the DS screen's edge exactly at the wide edge; a menu's L and R page bar spread to the sides), or stays in the middle if chosen; beside a picture that cannot be wider (a menu fixed to the screen), a soft ambient light of its edge colours (as a video site's) instead of black; the box test the field culls models with, and the position test a town measures people and objects against its view planes with, look a little past the wide view, so models, people and objects at the sides are drawn (people there then move as if on screen); the scene goes past the picture's edges at every scale; on the title, whose 3D goes to each screen in turn, the touch screen is wide, with its scene's capture at its resolution and with its sides. The title's logo on the touch screen too, above its text (a setting, off by default; most of use with Bottom screen only), drawn again from the top screen's 3D at the window's resolution. A picture made larger than the window is made smaller by averaging, without stairs on its edges. Textures in 3D scenes sharp as on the DS, or smoothed if chosen (bilinear, or the N64's three-point filter), by the processor and the graphics hardware, the same picture at 1x, never mixed across a polygon's seam with another picture of the texture (no lines on faces). Frame rate (Original, 60, 90 or 120): the bottom screen's 3D drawn between the game's scenes, each model's matrices and the camera blended by time (slerp for the turn), the same model twice matched by place, not across a cut; the trail and the swirl as long and as strong at every rate; the game, the top screen and the 2D at the game's own rate. Worker threads: the drawing on a thread of its own, the processor's 3D split between threads, and SSE2, AVX2 and NEON versions of the pixel loops, each picture the same as with one thread. |
| `audio` | 🟢 Works | Music and sound effects play through your audio device (SDL 3), mixed at 48,000 samples a second in floating point and kept in step with the frames; where the game runs slower than the console for a while, its sound is made longer at its own pitch, not played lower. Sound quality: Enhanced (the mix at full precision) or Original (10 bits, as the DS); Interpolation of the game's sampled sounds between their samples, in melonDS's ways: None (as the DS), Linear, Cosine, Cubic or Gaussian. Replacement music: Ogg Vorbis files in the music folder play in place of the game's music, by the names in the ROM's sound archive (SEQ_MAP1.ogg), each with a loop of its own (from its tags or music.ini), following the game's fades, pauses and stops, and going on where it was after a jingle. Settings, Sound: on or off, the volume, the quality, the interpolation, the replacement music and its volume, the music pack's download (from a Google Drive link still to come) and a button that opens the music folder (made at start). The first setup downloads the music pack together with the game's setup unless its box is unticked. |
| `input` | 🟢 Works | Keyboard, any number of controllers, the mouse as the stylus. Keys and buttons can be bound in Settings, Controls, also those of full screen (F11), the top screen's picture (F10), scaling (F12) and screenshots (F4, as PNG files in the user data folder's `screenshots`). The mouse wheel opens the game's own menu on the field and turns its pages. On the field the left stick walks in any direction, at any pace from a walk to a run, and climbs ladders up and down (a stick near straight up or down climbs, and does not slide past). |
| `ui, app` | 🟢 Works | The launcher has the look of Silver Dusk's mod kit: wooden planks, the four pages on ribbons in a column on the left, under them the card of updates (a newer version with Update now, which downloads it, puts it in place and starts it, saves and mods staying; or up to date, with Check for updates) and the version at its foot, and the pages' cards of parchment; mouse, keys or a controller. Play: your save, the game chosen (the original or a mod) with Choose another game and Add a mod (patch), a bar while the game is set up or a mod is adapted to a newer Silver Dusk, and the Play button. Mods: play a mod from its patch (chosen or dropped on the window), make one in Silver Dusk's mod kit, and My games, each with a save of its own (a save can be taken over from another). Settings: the settings book, in chapters Picture, Graphics, Sound, Game, Controls, Program and Advanced. Help & Info: the version and whether a newer release is out on GitHub (asked once at each start, without waiting for it; the first page's message bar says so too, and a popup once per start shows the version and the start of its notes: Open the download page, Later, or Skip this version), Report a problem (a filled-in bug form on GitHub) and the log folder; Changes in this version; under Advanced, the game's setup and the Debug page. After an update, for the first run only, the launcher opens a page of its own, What's new, listed above the others until Got it clicks it away: the changes since the version the player had before (every version skipped), grouped into new, better and fixed, built into the program from notes written for players in the player's language (else in English) or from the release notes. The very first start's setup is in the launcher's look too, and a setup needed again later (after an update, for a changed mod) runs on the Play page's card. Pause menu. The Debug page switches on the frame log (what each frame costs, part by part), pause and step by frame, a frame overlay, a capture hotkey, a performance report to paste to Claude, the known GPU issues' workarounds, and Dump assets: the game's 3D textures (PNG), its sampled sounds and its music, each sequence recorded as heard (Ogg Vorbis, by libvorbis), written to the user data folder's dumps folder as they are first used. |
| `game` | 🟢 Works | Silver Dawn's own features, each with a table of addresses for the European and the American release: quick heal (R or the heal icon), the Psynergy wheel (hold the right mouse button), the party walking behind the leader, the Djinn and chest trackers, practice battles at the training grounds, enemy HP bars in battles, clicks and the mouse wheel in the game's menus, walking with the stick, battle and walking speed, encounter rate, skipping the opening and a question before quitting without saving. Each is set in Settings, Game (the stick in Settings, Controls). |
| `platform, core` | 🟢 Works | Window, files, settings, frame timing, log, checksums. A crash is noted with where it happened; a game that stops finishing frames too. The save file is written on a thread of its own, finished before the program ends. |
| `CI and releases` | 🟢 Works | Every change is built and tested on Linux and Windows; a pre-release is made from main only when the owner asks for one (Actions, CI, Run workflow), after all checks pass. Its description gives the state first, then the big changes since the last one. Issue forms for bugs, a stuck game or wrong graphics, and wishes. A ThreadSanitizer job checks the threads for data races. |

**Next:**

1. Play on from Belinsk to the end of the game, with the European and the American release, and fix what comes up.
2. Models and sounds among the assets: texture packs already replace textures.

The same, as a page of its own: [the project map](https://claude.ai/artifact/Gt9rSTaUus5uaPnmhWNwN8).
<!-- project-map:end -->

## How this is made

Silver Dawn and Silver Dusk are developed by Herzi99 with the help of an AI
coding assistant (Claude by Anthropic), which writes much of the program code
under his direction. Herzi99 decides what is built, tests everything in the
game and is responsible for the project.

The story of the story patch, its characters and its scenes are written and
built by Herzi99 alone (and the helpers named in its credits). No AI wrote or
writes any of the story.

## Credits and thanks

Silver Dawn is built on **[Bright Dawn](https://github.com/BoneyKK/Bright-Dawn) by BoneyKK**: the translator, the game builder, the console model, the launcher's first form and most of what makes the game run come from it. Thank you.

Bright Dawn, and with it Silver Dawn, stands on the work of these projects and people. Thank you.

| Who | What Bright Dawn takes from it | Licence |
| --- | --- | --- |
| [SkyEmu](https://github.com/skylersaleh/SkyEmu), by Skyler "Sky" Saleh | Its ARM core (`third_party/skyemu`), the interpreter behind the translated code | MIT |
| [Dear ImGui](https://github.com/ocornut/imgui), by Omar Cornut | Draws the launcher, the settings book and the pause menu (`third_party/imgui`) | MIT |
| [SDL 3](https://libsdl.org), by Sam Lantinga and the SDL contributors | The window, drawing (Vulkan and the system's renderers), input, controllers; downloaded and built in by the build | zlib |
| [stb_vorbis and stb_image_write](https://github.com/nothings/stb), by Sean Barrett and the stb contributors | Reads the Ogg Vorbis files of a music pack; writes the PNG files of the asset dump (`third_party/stb`) | MIT or public domain |
| [libogg and libvorbis](https://xiph.org/vorbis/), by the Xiph.Org Foundation | Write the Ogg Vorbis files of the asset dump; downloaded and built in by the build | BSD-3-Clause |
| [libvpx](https://www.webmproject.org/code/), by the WebM Project, and [Opus](https://opus-codec.org), by the Xiph.Org Foundation and its contributors | Encode the video clips (F8): VP9 pictures and Opus sound in a WebM file; linked in from the system's or vcpkg's libraries | BSD-3-Clause (libvpx with Google's patent grant) |
| [Zig](https://ziglang.org), by the Zig Software Foundation | The compiler the game builder downloads to build the game from your ROM (from the [`ziglang`](https://pypi.org/project/ziglang/) package) | MIT |
| [LLVM and Clang](https://llvm.org), by the LLVM project | The C++ compiler inside Zig; also used by the tests to build ARM test programs | Apache-2.0 with LLVM exceptions |
| [Python](https://www.python.org), by the Python Software Foundation | Runs the game builder and the translator; downloaded once on Windows if not installed, and kept | PSF License |
| [NooDS](https://github.com/Hydr8gon/NooDS), by Hydr8gon | A reference for the console's behaviour, such as the second processor's start-up handshake; no code taken | GPL-3.0-or-later |
| [melonDS](https://melonds.kuribo64.net), by Arisotura and the melonDS team | The sound interpolation (None, Linear, Cosine, Cubic and Gaussian), adapted from its sound unit, `src/SPU.cpp` (`src/nds/sound_interpolation.cpp`); and the model for the default screen filter, sharp pixels with smooth edges | GPL-3.0-or-later |
| [GBATEK](https://problemkaputt.de/gbatek.htm), by Martin Korth | The documentation of the DS hardware that much of the console model is written from | No licence stated; used as documentation only |
| [DSDecmp](https://github.com/barubary/dsdecmp), by barubary | Its Golden Sun plugin, the only public description of the LZ40 compression, which the first decoder was written from; no code taken | MIT |
| [graphify](https://github.com/Graphify-Labs/graphify), by Safi Shamsi and the Graphify contributors | Maps the repository's code into a graph for development; not part of the packages | Apache-2.0 |
| [Silver Dusk](https://github.com/Herzi99/SilverDusk), by Herzi99, built on DawnLab by Neoma | The town builder and editors that come with the package (`SilverDusk.exe`, from its own release) | MIT |
| DS Asset Lab, by BoneyKK | The parts of the translator from this earlier project (`tools/translator/dslab`), placed by its author under this project's licence | GPL-3.0 |
| *Golden Sun: Dark Dawn*, by Camelot Software Planning, published by Nintendo | The game itself, which you supply | Not included |

The packages carry the licences of the code built into them, in `licenses/`.

## Licence

Silver Dawn, like Bright Dawn, is under the GPL-3.0; see [LICENSE](LICENSE). Bright Dawn's copyright and licence notices stay with the parts that come from it. `third_party/skyemu`
and `third_party/imgui` are under the MIT licence, each with its licence
alongside; `third_party/stb` is under the MIT licence or in the public
domain. libogg and libvorbis, which the build downloads, are under the
BSD-3-Clause licence, as are libvpx (with Google's patent grant, in
`third_party/libvpx`) and Opus (`third_party/opus`), which encode the video
clips. `src/nds/sound_interpolation.cpp` is adapted from melonDS
(Copyright 2016-2025 melonDS team, GPL-3.0-or-later), as its header says.

## Deutsch

**Silver Dawn** ist *Golden Sun: Dark Dawn* (Nintendo DS, 2010) als natives
PC-Spiel, gemacht durch statische Rekompilierung: Der Code des Spiels wird aus
einer ROM gelesen, die du selbst mitbringst, nach C++ übersetzt und für deinen
Computer kompiliert; was nicht übersetzt ist, übernimmt ein Interpreter.
Silver Dawn baut auf [Bright Dawn](https://github.com/BoneyKK/Bright-Dawn) auf
und bringt eine Möglichkeit mit, Mods zu spielen und zu bauen, mehr nativ
laufenden Code und neue Arten, das Spiel auf einem breiten Bildschirm zu sehen.
Es läuft unter Windows und Linux.

### Herunterladen und starten

1. `silver-dawn-windows-x86_64.zip` (oder das Linux-Paket) von der
   [Release-Seite](https://github.com/Herzi99/Silver-Dawn/releases) laden und
   entpacken.
2. **`silver-dawn.exe`** starten (unter Linux `silver-dawn`), nur diese:
   Silver Dusk (`SilverDusk.exe`, liegt daneben) wird von innen geöffnet.
3. Die eigene ROM von *Golden Sun: Dark Dawn* (Europa, BO5P, oder USA, BO5E)
   ins Fenster ziehen. Beim ersten Mal wird das Spiel daraus für deinen PC gebaut (ein paar
   Minuten; Python und den Compiler lädt Silver Dawn selbst, einmal, und behält
   sie für spätere Bauten), dann **Play**.

- **Einen Mod spielen:** Nach der ROM die `.xdelta` des Mods ins Fenster
  ziehen. Silver Dawn wendet den Patch selbst an (kein Patch-Programm nötig),
  legt die gepatchte ROM neben deine, baut sie und startet sie. Ein
  **Mod-Paket** (`.sdmod` aus Silver Dusk) enthält einen Patch für jede
  Fassung: Silver Dawn nimmt den für deine ROM (Europa BO5P oder USA BO5E).
- **Mod-Updates:** Hat eine installierte Mod eine neuere Version, zeigt die
  Seite Mods sie an; ein Klick holt sie, der Spielstand der Mod wird vorher
  gesichert.
- **Einen Mod bauen:** Der Reiter **Silver Dusk** im Menü, neben Play, öffnet
  deine ROM im Baukasten. Die ROM, die er ausgibt, wird von selbst übernommen,
  gebaut und gestartet.

Fragen (welche ROM, Handy und Handhelds, Bildschirme, Spielstände, Updates,
Probleme melden)? Siehe die [FAQ](docs/FAQ.md#deutsch).

### Was Silver Dawn gegenüber Bright Dawn mitbringt

| | Bright Dawn | Silver Dawn |
| --- | --- | --- |
| **Mods** | Nicht dabei: eine gepatchte ROM wird wie jede andere gespielt | Silver Dusks Baukasten und Editoren sind dabei und öffnen sich aus dem Menü; eine `.xdelta` oder ein `.sdmod`-Paket ins Fenster gezogen wird angewendet, gebaut und gestartet; Mods mit Update-Quelle werden mit einem Klick aktualisiert |
| **Spielstände und gebaute Spiele** | Je eins | Je eins pro Spiel: Original und jeder Mod haben ihren eigenen Spielstand, nichts vermischt sich; ein Mod, der nur Daten ändert, spielt mit dem gebauten Spiel des Originals |
| **Nativer Code** | Der Übersetzer findet, was er selbst findet | Er kennt zusätzlich die Stellen, die das Spiel über Tabellen und Zeiger anspringt, und vom Spiel umgeschriebene Sprünge laufen nativ: In einem Test in der Goma-Höhle fielen die interpretierten Befehle von 2,5 auf 1,1 Millionen, fast nur noch der Kopierschutz, der sich erst beim Laufen entschlüsselt |
| **Breitbild** | Die beiden Bildschirme neben- oder übereinander | Dazu eine Seitenspalte: das Feld groß, daneben die Gruppe wie in den Menüs des Spiels (Gesichter, KP und PP) und das Feld von oben; übereinander mit größerem Touchscreen; die 2D-Seiten bei 21:9 gefüllt |
| **Mausrad** | | Öffnet auf dem Feld das Menü des Spiels und blättert seine Seiten um; dort und in Kämpfen bestätigt ein Linksklick neben den Symbolen des Spiels (A), auf einem ist er eine Berührung, und ein Rechtsklick geht zurück (B) |
| **Bildschirmfilter** | Scharfe Pixel, weiche Kanten | Dazu weich (bilinear) oder scharf (nächster) |
| **Empfohlene Einstellungen** | Auf jedem Computer dieselben Standards | Beim ersten Start die Bild- und Grafikeinstellungen, die zu Bildschirm und Grafikkarte passen: auf einem breiten Bildschirm der obere Bildschirm in einer Spalte neben dem Touchscreen, Breitbild so breit wie Platz ist, das Fenster so groß wie es passt, MSAA 4x (2x bei integrierter Grafik); was du selbst geändert hast, bleibt. Einstellungen, Bild, Empfohlene Einstellungen stellt sie erneut ein |
| **Schnellheilung** | | Auf dem Feld heilt ein Klick oder eine Berührung auf das Heilsymbol oben rechts auf dem Touchscreen (das R-Feld), oder R, die ganze Gruppe mit der Heil-Psynergie, die ihre Mitglieder kennen, und zahlt deren PP, als würde jeder Zauber aus dem Menü gewirkt; kennt einer eine Psynergie zum Wiederbeleben, kommen auch Besiegte zurück. Das Feld zeigt das Heilung-Symbol des Spiels, ausgegraut, wenn niemand heilen kann, und der Heilklang des Spiels ertönt. Einstellungen, Spiel, Schnellheilung schaltet sie aus (R ist dann wieder der Psynergie-Kurzbefehl des Spiels) |
| **Psynergy-Rad** | | Auf dem Feld die rechte Maustaste halten: Die Feld-Psynergie der Gruppe erscheint um die Maus; auf eine zeigen und loslassen wirkt sie. Die PP zahlt, wer sie wirkt |
| **Gruppe läuft mit** | | Auf dem Feld laufen bis zu drei Mitglieder der Gruppe hinter dem Anführer, wie in den früheren Golden-Sun-Spielen, und verschwinden, wo das Spiel den Anführer klettern, reiten oder springen lässt |
| **Tracker und Trainingsplatz** | | Jeder Dschinn nach Element mit seinem Fundort und jede Truhe nach Ort in der Reihenfolge der Geschichte. Beim Trainingsplatz stellt der Wärter Übungskämpfe zusammen: die Gegner (auch besiegte Bosse), ihre Stärke und deine Gruppe |
| **Mehr fürs Spiel** | | KP-Balken der Gegner im Kampf, Kampf- und Laufgeschwindigkeit, weniger oder mehr Zufallskämpfe, Vorspann überspringen, eine Frage vor dem Beenden ohne Speichern (Einstellungen, Spiel) |
| **HD-Text** | | Der Text von Sprechblasen, Menüs, Läden und Kämpfen scharf in der Größe des Fensters statt in den kleinen Buchstaben des DS (Einstellungen, Bild) |
| **Texturpakete** | Bilder in Texturgröße | Auch Bilder in doppelter, vierfacher oder achtfacher Größe |
| **Updates** | | Der Launcher zeigt eine neue Version, und Jetzt aktualisieren lädt sie, setzt sie ein und startet sie; Spielstände werden vorher gesichert. Nach einem Update listet die Seite Neu in dieser Version die Änderungen seit deiner Version |
| **Sprachen** | | Launcher, Einstellungen und Menüs auf Deutsch, Englisch, Französisch, Italienisch und Spanisch, wie dein Computer eingestellt ist |
| **Neben Bright Dawn** | | Eigener Ordner für Einstellungen, Spielstände und Logs (`SilverDawn`), beide lassen sich gleichzeitig installieren |

Silver Dawn begann als Fork von Bright Dawn und wird jetzt als eigenes Projekt weiterentwickelt: Es folgt den Änderungen von Bright Dawn nicht mehr. Sein Kern, der Übersetzer, das Konsolenmodell und vieles mehr, ist die Arbeit von BoneyKK an Bright Dawn und steht weiter unter dessen Lizenz (siehe [Danksagung](#danksagung) und [Lizenz](#lizenz)).

### ROM- und Datenhinweis

**Silver Dawn enthält wie Bright Dawn keinen Teil des Spiels.** Dieses
Repository und seine Pakete enthalten keine ROM, keinen Spielcode, keine
Bilder, keinen Ton und keine anderen Spieldaten, und das wird auch so bleiben
(das Symbol der Schnellheilung, `assets/quick_heal.png`, ist Silver Dawns eigenes
Bild, nicht das des Spiels).
Zum Spielen brauchst du ein ROM-Abbild, das von einem Modul des Spiels
stammt, das dir gehört. Bitte frag nicht nach ROMs und poste in Issues keine
Links zu ROMs oder Spieldaten.

Ein Problem gefunden? *Report a problem* im Launcher (Log) oder im Pausenmenü
(Escape) öffnet das [Meldeformular](https://github.com/Herzi99/Silver-Dawn/issues/new/choose),
ausgefüllt mit deiner Version und deinem System, und den Ordner mit den Logs:
Häng das Log an, nie die ROM, Spielstände oder andere Spieldateien.

Alles, was Silver Dawn vom Spiel nimmt, wird während des Laufs auf deinem
eigenen Computer aus deiner eigenen ROM gelesen: die Bilder und die Schrift
des Launchers und der Code des Spiels, den der Spiel-Builder übersetzt und
kompiliert. Was aus deiner ROM entsteht, bleibt in deinem Benutzerdatenordner.

Erkannte Fassungen, nach Spielcode des Moduls: `BO5E` (USA), `BO5P`
(Europa), `BO5J` (Japan). Die eigenen Funktionen von Silver Dawn
(Schnellheilung, Psynergy-Rad, Gruppe läuft mit, Tracker und die anderen)
laufen mit der europäischen und der amerikanischen Fassung.

*Golden Sun* ist eine Marke von Nintendo. Silver Dawn und Bright Dawn sind
Fanprojekte, nicht verbunden mit Nintendo oder Camelot Software Planning und
nicht von ihnen unterstützt.

### Fahrplan und aktueller Stand

Kurz gesagt: **spielbar bis ins späte Spiel.** Mit der europäischen Fassung
ist das Spiel ohne Probleme vom Vorspann bis zur ersten Ankunft in Belinsk
gespielt (mittleres bis spätes Spiel); die Teile danach sind noch nicht
erprobt. Die amerikanische Fassung läuft mit demselben Stand und allen
Funktionen. Musik und Soundeffekte spielen, und der Spielstand bleibt zwischen
den Läufen erhalten. Jeder Teil im Einzelnen (englisch):
[docs/STATUS.md](docs/STATUS.md).

Die Projektkarte unten zeigt jeden Teil von Silver Dawn, wie die Teile
zusammenhängen, wie weit jeder ist und was als Nächstes kommt.

<!-- project-map-de:start: made by tools/status/render_map.py from tools/status/project_map.de.json; change that file, not this part -->
**Letzte Änderung** (27. Dezember 2026): Die Gruppe schwebt auf dem Wolkenpfad nicht mehr hinter dem Anführer in der Luft: Dort werden die Begleiter nicht gezeigt, und wo der Anführer von Plattform zu Plattform springt, warten sie, bis er wieder auf dem Boden läuft. Gleich mit der europäischen und der amerikanischen Fassung.

![Projektkarte von Silver Dawn: jeder Teil und sein Stand](docs/status/project-map.de.svg)

| Teil | Stand | Jetzt |
| --- | --- | --- |
| `rom` | 🟢 Funktioniert | Prüft die ROM, liest ihr Dateisystem, die Archive und jede Art von Kompression, die das Spiel benutzt. |
| `Assets` | 🟡 Teilweise | Entschlüsselt die Menübilder und die Schrift des Spiels (NFTR) für den Launcher. Texturpakete ersetzen die Texturen des Spiels, auch mit Bildern in doppelter, vierfacher oder achtfacher Größe. Die Seite Fehlersuche speichert die 3D-Texturen, gesampelten Klänge und die Musik des Spiels. Modelle: noch nicht. |
| `Mods` | 🟢 Funktioniert | Silver Dusk, der Mod-Baukasten, ist im Paket und öffnet sich aus dem Launcher; die ROM, die er schreibt, wird gebaut und gestartet. Der Patch (.xdelta) oder das Paket (.sdmod) einer Mod, aufs Fenster gezogen, wird auf deine unveränderte ROM angewendet (unter deinen ROMs gesucht, wenn eine andere eingerichtet ist), über seine SHA-1 geprüft, gebaut und gestartet, mit eigenem Spielstand. Ein Paket enthält einen Patch für jede Fassung, die europäische und die amerikanische. Eine Mod mit Update-Quelle wird mit einem Klick aktualisiert, ihr Spielstand vorher gesichert. Silver Dawn führt immer den geänderten Code einer Mod aus. |
| `Übersetzer` | 🟢 Funktioniert | Übersetzt 18.271 Funktionen des Spielcodes und den Interrupt-Einsprung von Bright Dawns eigenem BIOS nach C++, auf deinem Computer, mit Interrupt-Abfragen und Befehlszählern. Wo Code vor einem Sprung seine eigene Rücksprungadresse in lr legt, wird diese Adresse ebenfalls übersetzt, ebenso die Stelle, an der ein gesicherter Thread-Zustand fortgesetzt wird, und Code, dessen Adresse das Programm als Konstante lädt (zum Beispiel sein Interrupt-Handler). |
| `Spiel-Builder` | 🟢 Funktioniert | Lädt seinen Compiler (und unter Windows Python) einmal herunter und behält ihn im Benutzerdatenordner (`tools`) für die nächsten Bauten. Spieler bauen damit das Spiel und ihre Mods; auf einem Computer mit vielen Prozessor-Threads laufen höchstens 32 Aufträge gleichzeitig. |
| `Spielbibliothek` | 🟢 Funktioniert | Wird gebaut, geladen und lässt das ganze Spiel laufen, etwa doppelt so schnell wie interpretiert. Mit der europäischen Fassung ohne Probleme gespielt vom Vorspann bis zur ersten Ankunft in Belinsk (mittleres bis spätes Spiel); spätere Teile sind noch nicht erprobt. |
| `Laufzeit` | 🟢 Funktioniert | Führt übersetzten Code aus, mit dem Interpreter dahinter. Interrupts werden dort angenommen, wo übersetzter Code sie abfragt. Aufrufe, die nie zurückkehren, stapeln sich nicht mehr, bis das Programm abstürzt (der Windows-Absturz nach etwa 7 Minuten). Jeder Lauf schreibt ein Log der Stellen, die im Interpreter liefen, mit Grund. |
| `nds` | 🟡 Teilweise | Das Konsolenmodell lässt das Spiel vom Vorspann bis zur ersten Ankunft in Belinsk laufen, mit der europäischen und der amerikanischen Fassung. Der Spielstand bleibt zwischen den Läufen erhalten, mit einer Kopie vor jedem Lauf, der ihn geändert hat; die Sprache der Konsole ist eine Einstellung. Der Musikspieler des zweiten Prozessors ist nativ geschrieben. Seine Dienste für Uhr und Stromversorgung: noch nicht. |
| `gfx` | 🟢 Funktioniert | Beide Bildschirme in einem Fenster, in jeder Größe, übereinander, nebeneinander oder nur der Touchscreen, scharfe Pixel mit glatten Kanten. Gezeichnet über Vulkan oder, wo es das nicht gibt, mit dem Renderer des Systems. 3D-Szenen von der Grafikkarte in bis zu 8-facher DS-Auflösung, auch Kämpfe, mit Eckpunkten zwischen den DS-Pixeln, damit Modelle sich flüssig bewegen, auf einem oder beiden Bildschirmen, oder vom Prozessor. Die Bilder der 2D-Engines ebenfalls von der Grafikkarte, Pixel für Pixel wie der Prozessor sie zeichnet, außer wo eine Bildaufnahme die des Prozessors braucht. Die 3D-Ebene wird über ihr Scrollen (BG0HOFS) Zeile für Zeile verschoben, wie auf dem DS, von beiden. Umrisse (Originalstärke, 1 Pixel oder aus), Schatten und Nebel wie auf dem DS; bei 1x das Bild des Prozessors, Pixel für Pixel, mit der Glättung der Polygonkanten; über 1x Umrisse, die die Kanten der Modelle treffen, auf jeder Seite gleich breit und glatt, ohne das aufwendige Zeichnen nach den Regeln des DS; über 1x und im Breitbild kann MSAA (2x, 4x oder 8x, eine Einstellung) die Kanten der Modelle glätten, während das 2D scharf bleibt. Das 2D bleibt in DS-Auflösung: Das Spiel dreht und skaliert es nicht, größer gezeichnet sähe es gleich aus. Bildaufnahmen in derselben Auflösung, auch wo ein Hintergrund eine gedreht oder vergrößert zeigt (der Beginn eines Kampfes), und über 1x, wo das Spiel eine als 3D-Textur zurückliest. Kampfeffekte über 1x und im Breitbild: der Wirbel zu Kampfbeginn weich abgetastet und so breit wie das Bild, mit seinen Lichtstrahlen; die Bewegungsspur und der Wirbel in acht Bit bei der Helligkeit des DS; die Überblendung von Menü und Sieg über das ganze breite Bild; Ein- und Ausblenden sowie Blitze wie auf dem DS. Breitbild (3D) Automatisch, die Voreinstellung: der Touchscreen so breit, wie das Fenster und die Anordnung der Bildschirme es zulassen (bis 21:9), neu bestimmt, wenn sich das Fenster ändert, so dass die Bildschirme es ohne schwarze Balken füllen; füllen sie das Fenster, nimmt die Seitenspalte die Breite, die der Touchscreen lässt, breiter oder schmaler. Breitbild (3D), eine erste Fassung, 16:9 oder 16:10 (wie der Bildschirm des Steam Deck; das „an“ einer älteren Einstellungsdatei ist 16:9): Nur der Touchscreen ist breit (der obere Bildschirm bleibt 4:3): Seine 3D-Szene geht an jeder Seite weiter (43 DS-Pixel bei 16:9, 26 bei 16:10, bei jeder Skalierung), auch in Kämpfen; in Kämpfen geht auch das 2D bis an die Ränder (das ganze Bild des Hintergrunds, andere Hintergründe über ihre Matrix oder Karte, eine Bitmap, die eine Aufnahme zeigt, mit den Seiten der Aufnahme, das Kampflog verlängert, ein Textkasten oder ein am Bildschirm festgemachtes Bild gar nicht, auch nicht, was es verdeckt: nie gespiegelt, gestreckt oder über sein Randpixel; ein Bild quer über den Bildschirm in 3D nur so weit, wie seine Textur reicht), auf dem Feld und in Menüs geht jede Ebene an den Seiten weiter wie in Kämpfen, von der Grafikkarte wie vom Prozessor (gekachelte Ebenen mit demselben Scrollen, Sprites, die über den Rand reichen, ein am Bildschirm festgemachter Hintergrund nur dort, wo das, was der DS herumwickeln würde, einfarbig ist, wie der Verlauf des Statusbildschirms; das Feld unter einem Menü weichgezeichnet, wie das Spiel es weichzeichnet, in der Auflösung des Bildes und glatt, auch in der Mitte), die Bedienelemente rücken an die breiten Ränder (Breitbild-HUD: Symbole und Kästen rücken in die Ecken, auch der Wertekasten des Statusbildschirms, der Hilfekasten und der Befehlsring werden verlängert, mit ihrem Text; eine Berührung auf einem verschobenen Symbol erreicht das Spiel; eine Sprechblase und ihr Text bleiben, wo das Spiel sie hinsetzt; das Gesicht der handelnden Figur in einem Kampf mit den Werten der Gruppe; ein Element am Rand des DS-Bildschirms genau am breiten Rand; die L- und R-Leiste eines Menüs an die Seiten verteilt) oder bleiben auf Wunsch in der Mitte; neben einem Bild, das nicht breiter sein kann (ein am Bildschirm festgemachtes Menü), ein weiches Umgebungslicht aus seinen Randfarben (wie bei einer Videoseite) statt Schwarz; der Kastentest, mit dem das Feld Modelle aussortiert, und der Positionstest, mit dem eine Stadt Personen und Objekte gegen ihre Sichtebenen misst, schauen ein Stück über die breite Sicht hinaus, damit Modelle, Personen und Objekte an den Seiten gezeichnet werden (Personen dort bewegen sich dann, als wären sie im Bild); die Szene reicht bei jeder Skalierung über die Ränder des Bildes; auf dem Titel, dessen 3D abwechselnd auf jeden Bildschirm geht, ist der Touchscreen breit, mit der Aufnahme seiner Szene in ihrer Auflösung und mit ihren Seiten. Das Titellogo auch auf dem Touchscreen, über seinem Text (eine Einstellung, standardmäßig aus; am nützlichsten mit „nur unterer Bildschirm“), neu gezeichnet aus dem 3D des oberen Bildschirms in der Auflösung des Fensters. Ein Bild, das größer als das Fenster ist, wird durch Mitteln verkleinert, ohne Treppen an den Kanten. Texturen in 3D-Szenen scharf wie auf dem DS oder auf Wunsch geglättet (bilinear oder der Dreipunktfilter des N64), vom Prozessor und von der Grafikkarte, bei 1x dasselbe Bild, nie über die Naht eines Polygons mit einem anderen Bild der Textur vermischt (keine Linien auf Flächen). Bildrate (Original, 60, 90 oder 120): das 3D des unteren Bildschirms wird zwischen den Szenen des Spiels gezeichnet, die Matrizen jedes Modells und die Kamera zeitlich überblendet (Slerp für die Drehung), dasselbe Modell zweimal über den Ort zugeordnet, nicht über einen Schnitt hinweg; Spur und Wirbel bei jeder Rate gleich lang und stark; das Spiel, der obere Bildschirm und das 2D in der eigenen Rate des Spiels. Arbeits-Threads: das Zeichnen in einem eigenen Thread, das 3D des Prozessors auf mehrere Threads verteilt, und SSE2-, AVX2- und NEON-Fassungen der Pixelschleifen, jedes Bild gleich wie mit einem Thread. |
| `audio` | 🟢 Funktioniert | Musik und Soundeffekte spielen über dein Audiogerät (SDL 3), gemischt mit 48.000 Abtastwerten pro Sekunde in Gleitkomma und im Takt der Bilder gehalten; läuft das Spiel eine Weile langsamer als die Konsole, wird sein Ton in seiner eigenen Tonhöhe länger gemacht, nicht tiefer abgespielt. Klangqualität: Verbessert (die Mischung in voller Genauigkeit) oder Original (10 Bit, wie der DS); Interpolation der gesampelten Klänge des Spiels zwischen ihren Abtastwerten, auf die Arten von melonDS: Keine (wie der DS), Linear, Kosinus, Kubisch oder Gauß. Ersatzmusik: Ogg-Vorbis-Dateien im Musikordner spielen statt der Musik des Spiels, nach den Namen im Soundarchiv der ROM (SEQ_MAP1.ogg), jede mit eigener Schleife (aus ihren Tags oder music.ini), folgen dem Ein- und Ausblenden, den Pausen und dem Anhalten des Spiels und machen nach einem Jingle dort weiter, wo sie waren. Einstellungen, Ton: an oder aus, die Lautstärke, die Qualität, die Interpolation, die Ersatzmusik und ihre Lautstärke, das Herunterladen des Musikpakets (von einem Google-Drive-Link, der noch kommt) und ein Knopf, der den Musikordner öffnet (wird beim Start angelegt). Die erste Einrichtung lädt das Musikpaket zusammen mit der Einrichtung des Spiels herunter, außer sein Häkchen ist entfernt. |
| `Eingabe` | 🟢 Funktioniert | Tastatur, beliebig viele Controller, die Maus als Stift. Tasten und Knöpfe lassen sich unter Einstellungen, Steuerung belegen, auch die für Vollbild (F11), das Bild des oberen Bildschirms (F10), die Skalierung (F12) und Bildschirmfotos (F4, als PNG-Dateien im Ordner `screenshots` der Benutzerdaten). Das Mausrad öffnet auf dem Feld das Menü des Spiels und blättert seine Seiten um. Auf dem Feld läuft der linke Stick in jede Richtung, in jedem Tempo vom Gehen bis zum Rennen, und klettert Leitern hinauf und hinab (ein Stick fast gerade nach oben oder unten klettert und rutscht nicht vorbei). |
| `ui, app` | 🟢 Funktioniert | Der Launcher sieht aus wie der Baukasten Silver Dusk: Holzbretter, die vier Seiten auf Bändern in einer Spalte links, darunter die Karte der Updates (eine neuere Version mit Jetzt aktualisieren, das sie lädt, einsetzt und startet, Spielstände und Mods bleiben; oder auf dem neuesten Stand, mit Nach Updates suchen) und die Version an ihrem Fuß, und die Karten aus Pergament der Seiten; Maus, Tasten oder Controller. Spielen: dein Spielstand, das gewählte Spiel (das Original oder eine Mod) mit Anderes Spiel wählen und Mod (Patch) hinzufügen, ein Balken, während das Spiel eingerichtet oder eine Mod an ein neueres Silver Dusk angepasst wird, und der Knopf Spielen. Mods: eine Mod aus ihrem Patch spielen (gewählt oder aufs Fenster gezogen), eine im Baukasten Silver Dusk machen, und Meine Spiele, jedes mit eigenem Spielstand (ein Spielstand lässt sich von einem anderen übernehmen). Einstellungen: das Einstellungsbuch, in den Kapiteln Bild, Grafik, Ton, Spiel, Steuerung, Programm und Erweitert. Hilfe & Info: die Version und ob auf GitHub ein neueres Release da ist (einmal bei jedem Start gefragt, ohne darauf zu warten; die Meldungsleiste der ersten Seite sagt es auch, und ein Fenster einmal pro Start zeigt die Version und den Anfang ihrer Notizen: Download-Seite öffnen, Später oder Diese Version überspringen), Problem melden (ein ausgefülltes Fehlerformular auf GitHub) und der Protokollordner; Änderungen dieser Version; unter Erweitert die Einrichtung des Spiels und die Seite Fehlersuche. Nach einem Update öffnet der Launcher beim ersten Start eine eigene Seite, Neu in dieser Version, über den anderen gelistet, bis Weiter sie wegklickt: die Änderungen seit der Version, die der Spieler vorher hatte (alle übersprungenen Versionen), nach neu, besser und behoben geordnet, ins Programm gebaut aus Notizen für Spieler in ihrer Sprache (sonst auf Englisch) oder aus den Versionshinweisen. Auch die Einrichtung beim allerersten Start hat das Aussehen des Launchers, und eine spätere neue Einrichtung (nach einem Update, für eine geänderte Mod) läuft auf der Karte der Spielen-Seite. Pausenmenü. Die Seite Fehlersuche schaltet das Bild-Log ein (was jedes Bild kostet, Teil für Teil), Pause und Einzelbild, eine Bild-Einblendung, eine Aufnahmetaste, einen Leistungsbericht zum Einfügen bei Claude, die Umgehungen bekannter GPU-Probleme und Assets dumpen: die 3D-Texturen des Spiels (PNG), seine gesampelten Klänge und seine Musik, jede Sequenz so aufgenommen, wie sie zu hören ist (Ogg Vorbis, mit libvorbis), in den Ordner dumps im Benutzerdatenordner geschrieben, sobald sie zum ersten Mal benutzt werden. |
| `Spiel` | 🟢 Funktioniert | Die eigenen Funktionen von Silver Dawn, jede mit einer Tabelle von Adressen für die europäische und die amerikanische Fassung: Schnellheilung (R oder das Heilsymbol), das Psynergy-Rad (rechte Maustaste halten), die Gruppe, die hinter dem Anführer läuft, die Dschinn- und Truhen-Tracker, Übungskämpfe beim Trainingsplatz, KP-Balken der Gegner im Kampf, Klicks und das Mausrad in den Menüs des Spiels, Laufen mit dem Stick, Kampf- und Laufgeschwindigkeit, Begegnungsrate, Überspringen des Vorspanns und eine Frage vor dem Beenden ohne Speichern. Jede wird unter Einstellungen, Spiel eingestellt (der Stick unter Einstellungen, Steuerung). |
| `platform, core` | 🟢 Funktioniert | Fenster, Dateien, Einstellungen, Bildtakt, Log, Prüfsummen. Ein Absturz wird mit seinem Ort notiert, ein Spiel, das keine Bilder mehr fertigstellt, ebenfalls. Die Spielstanddatei wird in einem eigenen Thread geschrieben und vor dem Programmende fertig. |
| `CI und Releases` | 🟢 Funktioniert | Jede Änderung wird unter Linux und Windows gebaut und getestet; ein Vorab-Release entsteht aus main nur, wenn der Besitzer eins anfordert (Actions, CI, Run workflow), nachdem alle Prüfungen bestanden sind. Seine Beschreibung nennt zuerst den Stand, dann die großen Änderungen seit dem letzten. Issue-Formulare für Fehler, ein hängendes Spiel oder falsche Grafik und Wünsche. Ein ThreadSanitizer-Job prüft die Threads auf Datenrennen. |

**Als Nächstes:**

1. Von Belinsk bis zum Ende des Spiels weiterspielen, mit der europäischen und der amerikanischen Fassung, und beheben, was dabei auffällt.
2. Modelle und Klänge bei den Assets: Texturen ersetzen Texturpakete schon.

Dasselbe als eigene Seite (englisch): [die Projektkarte](https://claude.ai/artifact/Gt9rSTaUus5uaPnmhWNwN8).
<!-- project-map-de:end -->

### Wie das gemacht wird

Silver Dawn und Silver Dusk entwickelt Herzi99 mit Hilfe eines KI-
Programmierassistenten (Claude von Anthropic), der einen großen Teil des
Programmcodes nach seinen Vorgaben schreibt. Herzi99 entscheidet, was gebaut
wird, testet alles im Spiel und ist für das Projekt verantwortlich.

Die Story des Story-Patches, ihre Figuren und ihre Szenen schreibt und baut
Herzi99 allein (und die in ihren Credits genannten Helfer). Keine KI hat an der
Story geschrieben oder schreibt daran.

### Danksagung

Silver Dawn baut auf **[Bright Dawn](https://github.com/BoneyKK/Bright-Dawn) von BoneyKK** auf: Der Übersetzer, der Spiel-Builder, das Konsolenmodell, die erste Form des Launchers und das meiste, was das Spiel laufen lässt, stammen von dort. Danke.

Bright Dawn und damit Silver Dawn stehen auf der Arbeit dieser Projekte und
Menschen. Danke.

| Wer | Was davon genutzt wird | Lizenz |
| --- | --- | --- |
| [SkyEmu](https://github.com/skylersaleh/SkyEmu), von Skyler „Sky“ Saleh | Sein ARM-Kern (`third_party/skyemu`), der Interpreter hinter dem übersetzten Code | MIT |
| [Dear ImGui](https://github.com/ocornut/imgui), von Omar Cornut | Zeichnet den Launcher, das Einstellungsbuch und das Pausenmenü (`third_party/imgui`) | MIT |
| [SDL 3](https://libsdl.org), von Sam Lantinga und den SDL-Mitwirkenden | Fenster, Zeichnen (Vulkan und die Renderer des Systems), Eingabe, Controller; beim Bauen heruntergeladen und eingebaut | zlib |
| [stb_vorbis und stb_image_write](https://github.com/nothings/stb), von Sean Barrett und den stb-Mitwirkenden | Liest die Ogg-Vorbis-Dateien eines Musikpakets; schreibt die PNG-Dateien des Asset-Dumps (`third_party/stb`) | MIT oder gemeinfrei |
| [libogg und libvorbis](https://xiph.org/vorbis/), von der Xiph.Org Foundation | Schreiben die Ogg-Vorbis-Dateien des Asset-Dumps; beim Bauen heruntergeladen und eingebaut | BSD-3-Clause |
| [libvpx](https://www.webmproject.org/code/), vom WebM-Projekt, und [Opus](https://opus-codec.org), von der Xiph.Org Foundation und ihren Mitwirkenden | Kodieren die Videoclips (F8): VP9-Bilder und Opus-Ton in einer WebM-Datei; aus den Bibliotheken des Systems oder von vcpkg eingebaut | BSD-3-Clause (libvpx mit Googles Patentgewährung) |
| [Zig](https://ziglang.org), von der Zig Software Foundation | Der Compiler, den der Spiel-Builder herunterlädt, um das Spiel aus deiner ROM zu bauen (aus dem Paket [`ziglang`](https://pypi.org/project/ziglang/)) | MIT |
| [LLVM und Clang](https://llvm.org), vom LLVM-Projekt | Der C++-Compiler in Zig; außerdem von den Tests benutzt, um ARM-Testprogramme zu bauen | Apache-2.0 mit LLVM-Ausnahmen |
| [Python](https://www.python.org), von der Python Software Foundation | Führt den Spiel-Builder und den Übersetzer aus; unter Windows einmal heruntergeladen, falls nicht installiert, und behalten | PSF-Lizenz |
| [NooDS](https://github.com/Hydr8gon/NooDS), von Hydr8gon | Eine Referenz für das Verhalten der Konsole, etwa den Start-Handshake des zweiten Prozessors; kein Code übernommen | GPL-3.0-or-later |
| [melonDS](https://melonds.kuribo64.net), von Arisotura und dem melonDS-Team | Die Klanginterpolation (Keine, Linear, Kosinus, Kubisch und Gauß), angepasst aus seiner Soundeinheit `src/SPU.cpp` (`src/nds/sound_interpolation.cpp`); und das Vorbild für den Standard-Bildfilter, scharfe Pixel mit glatten Kanten | GPL-3.0-or-later |
| [GBATEK](https://problemkaputt.de/gbatek.htm), von Martin Korth | Die Dokumentation der DS-Hardware, nach der ein großer Teil des Konsolenmodells geschrieben ist | Keine Lizenz angegeben; nur als Dokumentation genutzt |
| [DSDecmp](https://github.com/barubary/dsdecmp), von barubary | Sein Golden-Sun-Plugin, die einzige öffentliche Beschreibung der LZ40-Kompression, nach der der erste Decoder geschrieben wurde; kein Code übernommen | MIT |
| [graphify](https://github.com/Graphify-Labs/graphify), von Safi Shamsi und den Graphify-Mitwirkenden | Bildet den Code des Repositorys für die Entwicklung als Graph ab; nicht Teil der Pakete | Apache-2.0 |
| [Silver Dusk](https://github.com/Herzi99/SilverDusk), von Herzi99, aufgebaut auf DawnLab von Neoma | Der Baukasten und die Editoren, die mit dem Paket kommen (`SilverDusk.exe`, aus seinem eigenen Release) | MIT |
| DS Asset Lab, von BoneyKK | Die Teile des Übersetzers aus diesem früheren Projekt (`tools/translator/dslab`), von ihrem Autor unter die Lizenz dieses Projekts gestellt | GPL-3.0 |
| *Golden Sun: Dark Dawn*, von Camelot Software Planning, veröffentlicht von Nintendo | Das Spiel selbst, das du mitbringst | Nicht enthalten |

Die Pakete enthalten im Ordner `licenses/` die Lizenzen des darin eingebauten Codes.

### Lizenz

Silver Dawn steht wie Bright Dawn unter der GPL-3.0; siehe [LICENSE](LICENSE).
`third_party/skyemu` und `third_party/imgui` stehen unter der MIT-Lizenz, jeweils
mit ihrer Lizenz daneben; `third_party/stb` steht unter der MIT-Lizenz oder ist
gemeinfrei. libogg und libvorbis, die beim Bauen heruntergeladen werden, stehen
unter der BSD-3-Clause-Lizenz, ebenso libvpx (mit Googles Patentgewährung, in
`third_party/libvpx`) und Opus (`third_party/opus`), die die Videoclips
kodieren. `src/nds/sound_interpolation.cpp` ist aus melonDS
angepasst (Copyright 2016-2025 melonDS team, GPL-3.0-or-later), wie sein Kopf
sagt.
