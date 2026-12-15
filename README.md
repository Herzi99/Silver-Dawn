<h1 align="center">Silver Dawn</h1>

<p align="center"><i>Golden Sun: Dark Dawn</i> as a native PC game, with its mod builder built in.<br>
A fork of <a href="https://github.com/BoneyKK/Bright-Dawn">Bright Dawn</a>, with
<a href="https://github.com/Herzi99/SilverDusk">Silver Dusk</a> inside.<br>
<a href="#deutsch">Deutsch weiter unten</a></p>

Silver Dawn is a native PC version of *Golden Sun: Dark Dawn* (Nintendo DS,
2010), made by static recompilation: the game's own code, read from a ROM you
supply, is translated to C++ and compiled for your computer, with an
interpreter behind it for whatever is not translated. It is built on Bright
Dawn and adds a way to play and make mods, more of the game running natively,
and new ways to see the game on a wide screen. It runs on Windows and Linux.

## Download and start

1. Download `bright-dawn-windows-x86_64.zip` (or the Linux package) from the
   [Releases page](https://github.com/Herzi99/Silver-Dawn/releases) and unpack it.
2. Start **`bright-dawn.exe`** (on Linux `bright-dawn`). Only this one: Silver
   Dusk's town builder (`SilverDusk.exe`, next to it) is started from inside.
3. Drop your own ROM of *Golden Sun: Dark Dawn* (Europe, BO5P) on the window.
   The first time, the game is built from it for your computer (some minutes;
   Python and the compiler are fetched by themselves), then **Play**.

- **Playing a mod:** drop the mod's patch (`.xdelta`) on the window after your
  ROM. Silver Dawn applies it itself (no patching tool needed), writes the
  patched ROM next to yours, builds it and plays it.
- **Making a mod:** the **Silver Dusk** page in the menu, next to Play, opens
  your ROM in Silver Dusk's town builder. The ROM it writes is taken over by
  itself, built for your computer and played.

## What Silver Dawn adds to Bright Dawn

| | Bright Dawn | Silver Dawn |
| --- | --- | --- |
| **Mods** | Not part of it: a patched ROM is played like any other | Silver Dusk's town builder and editors come with it and open from the menu; a mod's `.xdelta` dropped on the window is applied, built and played |
| **Saves and built games** | One of each | One of each per game: the original and every mod keep their own save and their own built game, so they never mix |
| **Native code** | The translator finds what it can by itself | It also knows the places the game was seen to jump to through tables and pointers, and the game's own patched branches are taken natively: in a test in the Goma cave, the instructions left to the interpreter fell from 2.5 million to 1.1 million, nearly all of them the copy protection's, which decrypts itself as it runs |
| **Wide screens** | The two screens side by side or stacked | Also a side column: the field large, beside it the party as the game's menus show it (faces, HP and PP) and the field seen from above; one screen above the other with the touch screen larger; the 2D sides filled at 21:9 |
| **Camera** | The game's own | Turned by you as well: the right mouse button and the wheel, the middle button sets it back |
| **Texture packs** | Pictures of a texture's size | Also pictures 2, 4 or 8 times its size, drawn in its place |
| **Beside Bright Dawn** | | Its own folder for settings, saves and logs (`SilverDawn`), so both can be installed at once |

Everything else is Bright Dawn's, and Silver Dawn follows it.

## Deutsch

**Silver Dawn** ist *Golden Sun: Dark Dawn* (Nintendo DS, 2010) als natives
PC-Spiel, gemacht durch statische Rekompilierung: Der Code des Spiels wird aus
deiner eigenen ROM gelesen, nach C++ übersetzt und für deinen Computer
kompiliert; was nicht übersetzt ist, übernimmt ein Interpreter. Silver Dawn
baut auf [Bright Dawn](https://github.com/BoneyKK/Bright-Dawn) auf und bringt
den Mod-Baukasten [Silver Dusk](https://github.com/Herzi99/SilverDusk) gleich
mit. Es läuft unter Windows und Linux.

### Herunterladen und starten

1. `bright-dawn-windows-x86_64.zip` (oder das Linux-Paket) von der
   [Release-Seite](https://github.com/Herzi99/Silver-Dawn/releases) laden und
   entpacken.
2. **`bright-dawn.exe`** starten (unter Linux `bright-dawn`), nur diese:
   Silver Dusk (`SilverDusk.exe`, liegt daneben) wird von innen geöffnet.
3. Die eigene ROM von *Golden Sun: Dark Dawn* (Europa, BO5P) ins Fenster
   ziehen. Beim ersten Mal wird das Spiel daraus für deinen PC gebaut (ein paar
   Minuten; Python und den Compiler lädt Silver Dawn selbst), dann **Play**.

- **Einen Mod spielen:** Nach der ROM die `.xdelta` des Mods ins Fenster
  ziehen. Silver Dawn wendet den Patch selbst an (kein Patch-Programm nötig),
  legt die gepatchte ROM neben deine, baut sie und startet sie.
- **Einen Mod bauen:** Der Reiter **Silver Dusk** im Menü, neben Play, öffnet
  deine ROM im Baukasten. Die ROM, die er ausgibt, wird von selbst übernommen,
  gebaut und gestartet.

### Was Silver Dawn gegenüber Bright Dawn mitbringt

| | Bright Dawn | Silver Dawn |
| --- | --- | --- |
| **Mods** | Nicht dabei: eine gepatchte ROM wird wie jede andere gespielt | Silver Dusks Baukasten und Editoren sind dabei und öffnen sich aus dem Menü; eine `.xdelta` ins Fenster gezogen wird angewendet, gebaut und gestartet |
| **Spielstände und gebaute Spiele** | Je eins | Je eins pro Spiel: Original und jeder Mod haben ihren eigenen Spielstand und ihr eigenes gebautes Spiel, nichts vermischt sich |
| **Nativer Code** | Der Übersetzer findet, was er selbst findet | Er kennt zusätzlich die Stellen, die das Spiel über Tabellen und Zeiger anspringt, und vom Spiel umgeschriebene Sprünge laufen nativ: In einem Test in der Goma-Höhle fielen die interpretierten Befehle von 2,5 auf 1,1 Millionen, fast nur noch der Kopierschutz, der sich erst beim Laufen entschlüsselt |
| **Breitbild** | Die beiden Bildschirme neben- oder übereinander | Dazu eine Seitenspalte: das Feld groß, daneben die Gruppe wie in den Menüs des Spiels (Gesichter, KP und PP) und das Feld von oben; übereinander mit größerem Touchscreen; die 2D-Seiten bei 21:9 gefüllt |
| **Kamera** | Die des Spiels | Auch von dir drehbar: rechte Maustaste und Mausrad, die mittlere Taste stellt sie zurück |
| **Texturpakete** | Bilder in Texturgröße | Auch Bilder in doppelter, vierfacher oder achtfacher Größe |
| **Neben Bright Dawn** | | Eigener Ordner für Einstellungen, Spielstände und Logs (`SilverDawn`), beide lassen sich gleichzeitig installieren |

Alles andere ist Bright Dawn, und Silver Dawn folgt ihm. Die ROM und alle
Spieldaten sind nicht enthalten: Du brauchst deine eigene Kopie des Spiels.

## ROM and asset disclaimer

**Silver Dawn, like Bright Dawn, contains no part of the game.** This repository and its
packages hold no ROM, no game code, no pictures, no sound and no other game
data, and they never will. To play, you need a ROM image dumped from a
cartridge of the game that you own. Please do not ask for ROMs, or post
links to them or any game data, in issues.

Found a problem? *Report a problem*, in the launcher (Log) or the pause menu
(Escape), opens the [report form](https://github.com/BoneyKK/Bright-Dawn/issues/new/choose)
filled in with your version and system, and the folder of the logs: attach
the log, never the ROM, saves or other game files.

Everything Bright Dawn takes from the game is read from your own ROM on your
own computer, while it runs: the launcher's pictures and font, and the game's
code that the game builder translates and compiles. What it makes from your
ROM stays in your per-user data directory. 

Recognised releases, by cartridge game code: `BO5E` (USA), `BO5P` (Europe),
`BO5J` (Japan).

*Golden Sun* is a trademark of Nintendo. Bright Dawn is a fan project, not
affiliated with or endorsed by Nintendo or Camelot Software Planning.

## Roadmap and current state

In short: **playable through the early game.** From its opening, Saha Town,
the first cave, battles and saving in the game have been tried; later parts
have not been tried yet. Music and sound effects play. The game's save is
kept between runs. Every part in detail:
[docs/STATUS.md](docs/STATUS.md). 

The project map below shows each part of Bright Dawn, how the parts connect,
the state of each, and what comes next. 

<!-- project-map:start: made by tools/status/render_map.py from tools/status/project_map.json; change that file, not this part -->
**Last change** (11 December 2026): Widescreen sides on the field and in menus: every background goes on at the sides with its own scroll, priority, windows and blending, and sprites that reach past the screen's edge, by the graphics hardware as by the processor (--check-2d compares the sides too); a background fixed to the screen goes on where what the DS would wrap round to is plain (the status screen's gradient), else the backdrop shows. The status screen's box of a character's numbers moves to the left edge with its portrait and Djinn icons.

![Bright Dawn project map: each part and its status](docs/status/project-map.svg)

| Part | Status | Now |
| --- | --- | --- |
| `rom` | 🟢 Works | Checks the ROM, reads its file system, archives and every kind of compression the game uses. |
| `assets` | 🟡 Partly works | Decodes the menus' pictures and the game's font (NFTR) for the launcher. Textures, models and sounds: not yet. |
| `mods` | ⚪ Not started | Planned: replace game files without changing the ROM. |
| `translator` | 🟢 Works | Translates 18,271 functions of the game's code, and the interrupt entry of Bright Dawn's own BIOS, to C++, on your computer, with interrupt polls and instruction counts. Where code puts its own return address in lr before a jump, that address is translated too, and so is the place a saved thread context is resumed at, and code whose address the program loads as a constant (its interrupt handler, for example). |
| `game builder` | 🟢 Works | Downloads its compiler (and Python on Windows) for the build and deletes it after. The downloaded compiler is not yet tried on a real build. |
| `game library` | 🟢 Works | Builds, loads and runs: reaches the name entry like the interpreted game, about twice as fast (600 frames in 11 s instead of 24). |
| `runtime` | 🟢 Works | Runs translated code with the interpreter behind it. Interrupts are taken where translated code polls for them. Calls that never return no longer pile up until the program crashes (the Windows crash after about 7 minutes). Each run writes a log of the places run in the interpreter, with why. |
| `nds` | 🟡 Partly works | The console model runs the game from the title screen to battles, with a save from about two thirds through the game. The game's save is kept between runs, also one made in the game; the console's language is a setting. The second processor's music player is written natively. |
| `gfx` | 🟢 Works | Both screens in one window, any size, stacked, side by side or the touch screen alone, sharp pixels with smooth edges. Drawn through Vulkan, or the system's renderer where there is none. 3D scenes by the graphics hardware at up to 8 times the DS's resolution, battles too, with vertices between the DS's pixels so that models move smoothly, on one screen or both, or by the processor. The 2D engines' pictures by the graphics hardware too, pixel for pixel as the processor draws them, except where a display capture needs the processor's. The 3D layer moved across by its scroll (BG0HOFS), line by line, as on the DS, by both. Outlines (original thickness, 1 pixel or off), shadows and fog as on the DS; at 1x the processor's picture, pixel for pixel, with the smoothing of polygon edges; above 1x outlines that meet the models' edges, as wide on every side and smooth, without the costly drawing by the DS's rules; above 1x and in widescreen, MSAA (2x, 4x or 8x, a setting) can smooth the models' edges, the 2D staying sharp. The 2D stays at the DS's resolution: the game does not turn or scale it, so it would look the same drawn larger. Display captures at the same resolution, also where a background shows one turned or made larger (the start of a battle), and above 1x where the game reads one back as a 3D texture. Battle effects above 1x and in widescreen: the swirl at a battle's start sampled smoothly and as wide as the picture, with its rays of light; the motion trail and the swirl in eight bits at the DS's brightness; the menu's and the victory's cross-fade over the whole wide picture; fades and flashes as on the DS. Widescreen (3D), a first version, 16:9 or 16:10 (as the Steam Deck's screen; an older settings file's on is 16:9): only the touch screen is wide (the top screen stays 4:3): its 3D scene goes on further at each side (43 DS pixels at 16:9, 26 at 16:10, at every scale), battles too; in battles the 2D goes on to the edges too (the backdrop's whole picture, other backgrounds by their matrix or map, a bitmap that shows a capture with the capture's sides, the battle log made longer, a text box or a picture fixed to the screen not at all, nor what it covers: never mirrored, stretched or by its edge pixel; a picture across the screen in 3D only as far as its texture goes), on the field and in menus every layer goes on at the sides as in battles, by the graphics hardware as by the processor (tiled ones at the same scroll, sprites that reach past the edge, a background fixed to the screen only where what the DS would wrap round to is plain, as the status screen's gradient; the field under a menu blurred as the game blurs it, at the picture's resolution and smoothly, also in the middle), the HUD goes to the wide edges (Widescreen HUD: icons and boxes move to the corners, the status screen's box of numbers too, the help box and the ring of commands made longer, with their text; a touch on a moved icon reaches the game; a speech bubble and its text stay where the game puts them; the acting character's face in a battle with the party's numbers; an element at the DS screen's edge exactly at the wide edge; a menu's L and R page bar spread to the sides), or stays in the middle if chosen; beside a picture that cannot be wider (a menu fixed to the screen), a soft ambient light of its edge colours (as a video site's) instead of black; the box test the field culls models with, and the position test a town measures people and objects against its view planes with, look a little past the wide view, so models, people and objects at the sides are drawn (people there then move as if on screen); the scene goes past the picture's edges at every scale; on the title, whose 3D goes to each screen in turn, the touch screen is wide, with its scene's capture at its resolution and with its sides. The title's logo on the touch screen too, above its text (a setting, on by default; most of use with Bottom screen only), drawn again from the top screen's 3D at the window's resolution. A picture made larger than the window is made smaller by averaging, without stairs on its edges. Textures in 3D scenes sharp as on the DS, or smoothed if chosen (bilinear, or the N64's three-point filter), by the processor and the graphics hardware, the same picture at 1x, never mixed across a polygon's seam with another picture of the texture (no lines on faces). Frame rate (Original, 60, 90 or 120): the bottom screen's 3D drawn between the game's scenes, each model's matrices and the camera blended by time (slerp for the turn), the same model twice matched by place, not across a cut; the trail and the swirl as long and as strong at every rate; the game, the top screen and the 2D at the game's own rate. Worker threads: the drawing on a thread of its own, the processor's 3D split between threads, and SSE2, AVX2 and NEON versions of the pixel loops, each picture the same as with one thread. |
| `audio` | 🟢 Works | Music and sound effects play through your audio device (SDL 3), mixed at 48,000 samples a second in floating point and kept in step with the frames. Sound quality: Enhanced (the mix at full precision) or Original (10 bits, as the DS); Interpolation of the game's sampled sounds between their samples, in melonDS's ways: None (as the DS), Linear, Cosine, Cubic or Gaussian. Replacement music: Ogg Vorbis files in the music folder play in place of the game's music, by the names in the ROM's sound archive (SEQ_MAP1.ogg), each with a loop of its own (from its tags or music.ini), following the game's fades, pauses and stops, and going on where it was after a jingle. Settings, Sound: on or off, the volume, the quality, the interpolation, the replacement music and its volume, and a button that opens the music folder (made at start). The setup page and the Build page download the music pack into it (from a Google Drive link still to come); the setup downloads it together with the build unless its box is unticked. |
| `input` | 🟢 Works | Keyboard, any number of controllers, the mouse as the stylus. Keys and buttons can be bound in Settings, Controls. On the field the left stick walks in any direction, at any pace from a walk to a run, and climbs ladders up and down (a stick near straight up or down climbs, and does not slide past). |
| `ui, app` | 🟢 Works | The launcher looks like the game's settings menu on every page, all from your ROM, with its pages listed on the left: the first, Play, is your save, your ROM and the Play button; mouse, keys or a controller. The setup before the first build is in the program's own look. Settings book, pause menu. Settings, Quality of life: Start skips the opening of a new game. Report a problem opens a filled-in bug form on GitHub. An Updates page says when a newer release is out on GitHub (asked once at each start, without waiting for it; the first page's message bar says so too, and a popup once per start shows the version and the start of its notes: Open the download page, Later, or Skip this version). A Debug page switches on the frame log (what each frame costs, part by part), pause and step by frame, a frame overlay, a capture hotkey, a performance report to paste to Claude, the known GPU issues' workarounds, and Dump assets: the game's 3D textures (PNG), its sampled sounds and its music, each sequence recorded as heard (Ogg Vorbis, by libvorbis), written to the user data folder's dumps folder as they are first used. |
| `platform, core` | 🟢 Works | Window, files, settings, frame timing, log, checksums. A crash is noted with where it happened; a game that stops finishing frames too. The save file is written on a thread of its own, finished before the program ends. |
| `CI and releases` | 🟢 Works | Every change is built and tested on Linux and Windows; a pre-release is made from main only when the owner asks for one (Actions, CI, Run workflow), after all checks pass. Its description gives the state first, then the big changes since the last one. Issue forms for bugs, a stuck game or wrong graphics, and wishes. A ThreadSanitizer job checks the threads for data races. |

**Next:**

1. Then mods.

The same, as a page of its own: [the project map](https://claude.ai/artifact/Gt9rSTaUus5uaPnmhWNwN8).
<!-- project-map:end -->

## Credits and thanks

Bright Dawn stands on the work of these projects and people. Thank you.

| Who | What Bright Dawn takes from it | Licence |
| --- | --- | --- |
| [SkyEmu](https://github.com/skylersaleh/SkyEmu), by Skyler "Sky" Saleh | Its ARM core (`third_party/skyemu`), the interpreter behind the translated code | MIT |
| [Dear ImGui](https://github.com/ocornut/imgui), by Omar Cornut | Draws the launcher, the settings book and the pause menu (`third_party/imgui`) | MIT |
| [SDL 3](https://libsdl.org), by Sam Lantinga and the SDL contributors | The window, drawing (Vulkan and the system's renderers), input, controllers; downloaded and built in by the build | zlib |
| [stb_vorbis and stb_image_write](https://github.com/nothings/stb), by Sean Barrett and the stb contributors | Reads the Ogg Vorbis files of a music pack; writes the PNG files of the asset dump (`third_party/stb`) | MIT or public domain |
| [libogg and libvorbis](https://xiph.org/vorbis/), by the Xiph.Org Foundation | Write the Ogg Vorbis files of the asset dump; downloaded and built in by the build | BSD-3-Clause |
| [Zig](https://ziglang.org), by the Zig Software Foundation | The compiler the game builder downloads to build the game from your ROM (from the [`ziglang`](https://pypi.org/project/ziglang/) package) | MIT |
| [LLVM and Clang](https://llvm.org), by the LLVM project | The C++ compiler inside Zig; also used by the tests to build ARM test programs | Apache-2.0 with LLVM exceptions |
| [Python](https://www.python.org), by the Python Software Foundation | Runs the game builder and the translator; downloaded for the build on Windows if not installed | PSF License |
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

Bright Dawn is under the GPL-3.0; see [LICENSE](LICENSE). `third_party/skyemu`
and `third_party/imgui` are under the MIT licence, each with its licence
alongside; `third_party/stb` is under the MIT licence or in the public
domain. libogg and libvorbis, which the build downloads, are under the
BSD-3-Clause licence. `src/nds/sound_interpolation.cpp` is adapted from melonDS
(Copyright 2016-2025 melonDS team, GPL-3.0-or-later), as its header says.
