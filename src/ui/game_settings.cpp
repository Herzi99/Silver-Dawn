#include "ui/game_settings.h"

#include <cstdio>
#include <algorithm>
#include <string>

namespace bd::ui {

using platform::SettingDef;
using platform::SettingKind;

std::vector<SettingDef> game_setting_definitions(bool on_steam_deck) {
  const auto toggle = [](std::string_view k, const char* chapter, const char* label, const char* help, bool on) {
    SettingDef d;
    d.key = std::string(k);
    d.chapter = chapter;
    d.label = label;
    d.help = help;
    d.kind = SettingKind::Toggle;
    d.default_value = on ? "on" : "off";
    return d;
  };
  const auto number = [](std::string_view k, const char* chapter, const char* label, const char* help, long long low,
                         long long high, long long value) {
    SettingDef d;
    d.key = std::string(k);
    d.chapter = chapter;
    d.label = label;
    d.help = help;
    d.kind = SettingKind::Number;
    d.low = low;
    d.high = high;
    d.default_value = std::to_string(value);
    return d;
  };
  const auto choice = [](std::string_view k, const char* chapter, const char* label, const char* help,
                         std::vector<platform::SettingChoice> choices, const char* value) {
    SettingDef d;
    d.key = std::string(k);
    d.chapter = chapter;
    d.label = label;
    d.help = help;
    d.kind = SettingKind::Choice;
    d.choices = std::move(choices);
    d.default_value = value;
    return d;
  };

  std::vector<SettingDef> defs;
  defs.push_back(number(key::kScale, "Picture", "Window size",
                        "Sets the window's size, in times the DS's size.", 1, 8, 2));
  defs.push_back(toggle(key::kFullscreen, "Picture", "Full screen",
                        "Shows the game on the whole screen; F11 switches it.", true));
  defs.push_back(choice(key::kArrangement, "Picture", "The two screens",
                        "Sets where the DS's two screens are placed.",
                        {{"main_screen", "Large touch screen, top screen small"},
                         {"side_column", "Large touch screen, top screen in a column at the left"},
                         {"stacked_main", "One above the other, touch screen larger"},
                         {"stacked", "One above the other"}, {"side_by_side", "Side by side"},
                         {"bottom_only", "Bottom screen only"}},
                        "side_column"));  // Silver Dawn: main_screen before (a display narrower than 1.5 to 1 still gets it).
  // The arrangement to go back to from the touch screen alone (Controls,
  // Bottom screen only).
  SettingDef previous;
  previous.key = std::string(key::kPreviousArrangement);
  previous.label = "Screens before the bottom screen only";
  previous.help = "Sets where the Bottom screen only hotkey goes back to.";
  previous.kind = SettingKind::Choice;
  previous.choices = {{"main_screen", "Large touch screen, top screen small"},
                      {"side_column", "Large touch screen, top screen in a column at the left"},
                      {"stacked_main", "One above the other, touch screen larger"},
                      {"stacked", "One above the other"}, {"side_by_side", "Side by side"}};
  previous.default_value = "main_screen";
  defs.push_back(previous);
  defs.push_back(toggle(key::kTopOverlay, "Picture", "Top screen picture",
                        "With the large touch screen, shows the top screen (map, status) small in the corner. "
                        "F10 switches it.",
                        true));
  defs.push_back(choice(key::kTopOverlayAt, "Picture", "Top screen picture's place",
                        "With the large touch screen, where the top screen's small picture goes along the top.",
                        {{"middle", "Top, middle"}, {"left", "Top left"}, {"right", "Top right"}}, "middle"));
  defs.push_back(toggle(key::kTouchScreenFirst, "Picture", "Touch screen first",
                        "Puts the touch screen above or left of the other.", false));
  defs.push_back(number(key::kGap, "Picture", "Gap",
                        "Sets the space between the screens, in DS pixels.", 0, 96, 0));
  defs.back().note = "between the screens";
  defs.push_back(choice(key::kScaling, "Picture", "Scaling",
                        "Scales the screens by whole numbers, or to fill the window.",
                        {{"whole", "Whole numbers"}, {"fill", "Fill the window"}}, "fill"));
  defs.push_back(choice(key::kScreenFilter, "Picture", "Screen filtering",
                        "Sets how the screens' pixels are smoothed when scaled.",
                        {{"sharp_smooth_edges", "Sharp pixels, smooth edges"},
                         {"smooth", "Smooth (bilinear)"},
                         {"sharp", "Sharp (nearest)"}},
                        "sharp_smooth_edges"));
  defs.push_back(toggle(key::kHdText, "Picture", "HD text",
                        "Draws the text of the speech bubbles again at the window's resolution, in a font made for "
                        "the screen (M PLUS 1p), in place of the DS's small letters.",
                        true));
  defs.push_back(choice(key::kScreenEffect, "Picture", "Screen effect",
                        "Draws over the screens the dark lines of an old television's picture, or the fine grid "
                        "between the pixels of the DS's own screens. Only where the screens are shown at twice "
                        "the DS's size or more.",
                        {{"off", "Off"}, {"scanlines", "Television lines"}, {"grid", "Pixel grid"}}, "off"));
  defs.push_back(toggle(key::kStretch2D, "Picture", "Stretch 2D screens",
                        "In widescreen, stretches screens that are 2D only (menus, name entry) across the wide "
                        "screen, in place of the rim light at their sides.",
                        true));
  defs.push_back(toggle(key::kTitleLogo, "Picture", "Title logo",
                        "On the game's title, shows its logo from the top screen on the touch screen too, above "
                        "its text: most of use with Bottom screen only. With the graphics hardware.",
                        false));
  defs.back().note = "on the touch screen";
  defs.push_back(choice(key::k3DDrawing, "Graphics", "3D drawing",
                        "Sets what draws 3D scenes: the graphics hardware (fast, sharper) or the processor (exact).",
                        {{"hardware", "Graphics hardware"}, {"processor", "Processor"}}, "hardware"));
  defs.push_back(choice(key::k3DResolution, "Graphics", "3D resolution",
                        "Sets how many times the DS's resolution the graphics hardware draws 3D scenes at. To fit the window,"
                        " the default, follows the window's size. Where the game runs too slowly, Silver Dawn may lower it a "
                        "step; a step that does not make the game faster is taken back. A value you choose is never changed.",
                        {{"auto", "To fit the window"},
                         {"1", "1x (256 by 192)"},
                         {"2", "2x"},
                         {"3", "3x"},
                         {"4", "4x"},
                         {"5", "5x"},
                         {"6", "6x"},
                         {"7", "7x"},
                         {"8", "8x (2048 by 1536)"},
                         {"10", "10x (2560 by 1920)"},
                         {"12", "12x (3072 by 2304, for 4K)"}},
                        "auto"));
  defs.push_back(choice(key::kFrameRate, "Graphics", "Frame rate",
                        "Draws the bottom screen's 3D at this many pictures a second, with the graphics hardware: "
                        "between two of the game's pictures, each model is drawn where it is at that time. The "
                        "game still runs at its own speed, and the top screen, the text and the menus stay as it "
                        "draws them. With vsync, a screen that refreshes fewer times a second shows as many as it "
                        "refreshes; Screen draws as many as it refreshes (144 on a 144 Hz screen), the smoothest. "
                        "The 3D is shown about 25 ms later than with Original.",
                        {{"original", "Original"}, {"60", "60"}, {"90", "90"}, {"120", "120"}, {"screen", "Screen"}},
                        kScreenFrameRateByDefault ? "screen" : "original"));
  defs.push_back(toggle(key::kVsync, "Graphics", "Wait for the screen's refresh",
                        "Shows each picture when the screen refreshes, without tearing.", true));
  defs.push_back(toggle(key::kSlowHint, "Graphics", "Hint when the game runs slowly",
                        "Tells once a game, after half a minute below full speed, that this computer cannot quite "
                        "keep the game at full speed (its music is then stretched), and offers lighter settings.",
                        true));
  // Once a toggle: an older file's "on" is 16:9.
  // Silver Dawn: Automatic by default, as wide as the window lets it be.
  SettingDef wide = choice(key::kWidescreen, "Graphics", "Widescreen (3D)",
                           "With the graphics hardware, shows the 3D scene on the main screen wider: Automatic "
                           "(as wide as the window and the screens' arrangement let it be, up to 21:9, with no "
                           "black bars), 16:9 (a third wider), 16:10 (a fifth wider, as the Steam Deck's screen) "
                           "or 21:9. The 2D pictures stay 4:3, but for the HUD (Widescreen HUD).",
                           {{"auto", "Automatic (fill the window)"},
                            {"off", "Off"},
                            {"16:9", "16:9"},
                            {"16:10", "16:10"},
                            {"21:9", "21:9 (ultrawide)"}},
                           "auto");
  wide.aliases = {{"on", "16:9"}, {"yes", "16:9"}, {"true", "16:9"}, {"1", "16:9"},
                  {"no", "off"},  {"false", "off"}, {"0", "off"}};
  defs.push_back(wide);
  SettingDef hud = choice(key::kWidescreenHud, "Graphics", "Widescreen HUD",
                          "In widescreen, draws the boxes, icons and bars of the menus and the field at the wide "
                          "screen's edges (Wide), or where the game puts them, in the middle (Centred).",
                          {{"wide", "Wide"}, {"centred", "Centred"}}, "wide");
  hud.shown_with = std::string(key::kWidescreen);
  defs.push_back(hud);
  defs.push_back(choice(key::kAntiAliasing, "Graphics", "Anti-aliasing",
                        "Smooths the edges of 3D models drawn by the graphics hardware above 1x and in "
                        "widescreen, where the DS's own smoothing is not drawn. MSAA draws each edge pixel from "
                        "several points of it: more points give smoother edges and cost more. The 2D stays sharp.",
                        {{"off", "Off"}, {"msaa2", "MSAA 2x"}, {"msaa4", "MSAA 4x"}, {"msaa8", "MSAA 8x"}},
                        "msaa4"));
  defs.push_back(choice(key::kEdgeMarking, "Graphics", "Outlines",
                        "Sets the outlines the game draws around 3D models (edge marking): none, as wide as a DS "
                        "pixel at any resolution, or one pixel wide.",
                        {{"off", "Off"}, {"original", "Original thickness"}, {"pixel", "1 pixel"}}, "off"));
  defs.push_back(choice(key::kTextures, "Graphics", "Textures in 3D scenes",
                        "Sets whether 3D textures are drawn sharp, as on the DS, or smoothed: from the four "
                        "nearest texels, or from three of them, as the N64 does.",
                        {{"sharp", "Sharp (nearest)"}, {"smooth", "Smooth (bilinear)"}, {"n64", "N64 (3-point)"}},
                        "sharp"));
  defs.push_back(toggle(key::kSmoothBackdrops, "Graphics", "Smooth backgrounds",
                        "Above 1x, draws the game's skies, far landscapes, ground and battle backgrounds smoothly "
                        "instead of as large squares: they are made four times as large while the game runs, from "
                        "your own ROM, keeping their edges. Characters, text and menus stay as they are.",
                        true));
  defs.push_back(toggle(key::kFineCoordinates, "Graphics", "High-resolution coordinates",
                        "Above 1x, places 3D models between the DS's pixels, so that they move smoothly.", true));
  defs.push_back(choice(key::kPolygonRoom, "Graphics", "Polygons in a picture",
                        "How many polygons a 3D picture may have: the DS's 2048, or two or four times as many, so that "
                        "full places and large built towns are drawn whole instead of losing parts.",
                        {{"1", "As on the DS"}, {"2", "Twice as many"}, {"4", "Four times as many"}}, "4"));
  defs.push_back(choice(key::kSmoothModels, "Graphics", "Rounder models (experiment)",
                        "Draws the game's 3D models rounder: each triangle is cut into smaller ones that follow the "
                        "model's curves. Sharp edges, such as the corners of houses, stay sharp. An experiment: some "
                        "models can look puffed up.",
                        {{"0", "Off"}, {"1", "A little"}, {"2", "More"}}, "0"));
  defs.push_back(toggle(key::kSound, "Sound", "Sound", "Plays the game's sound and music.", true));
  defs.push_back(number(key::kVolume, "Sound", "Volume", "Sets how loud the game's sound is, in percent.", 0, 100, 100));
  defs.push_back(choice(key::kSoundQuality, "Sound", "Sound quality",
                        "Enhanced plays the mix of the game's sound at full precision. Original rounds it to 10 "
                        "bits, as the DS does.",
                        {{"enhanced", "Enhanced"}, {"original", "Original (as the DS)"}}, "enhanced"));
  defs.push_back(choice(key::kInterpolation, "Sound", "Interpolation",
                        "Makes the game's sampled sounds go smoothly from one sample to the next, in one of "
                        "melonDS's ways, for less hiss. None holds each sample until the next, as the DS does.",
                        {{"none", "None (as the DS)"},
                         {"linear", "Linear"},
                         {"cosine", "Cosine"},
                         {"cubic", "Cubic"},
                         {"gaussian", "Gaussian (as the SNES)"}},
                        "cubic"));
  defs.push_back(toggle(key::kReplaceMusic, "Sound", "Replacement music",
                        "Plays Ogg Vorbis files from the \"music\" folder in the user data folder in place of the "
                        "game's music: a file named after a piece of the game's music (SEQ_MAP1.ogg), or as "
                        "music.ini there says, with a loop of its own. From the next piece of music.",
                        true));
  SettingDef music_volume = number(key::kMusicVolume, "Sound", "Replacement music volume",
                                   "Sets how loud the replacement music is, in percent of its usual level.", 0, 200, 100);
  music_volume.shown_with = std::string(key::kReplaceMusic);
  defs.push_back(music_volume);
  defs.push_back(choice(key::kClipQuality, "Videos", "Video quality",
                        "F8 records a video of the window with the game's sound, and F8 again saves it in the "
                        "videos folder. Normal makes smaller files, easy to share (about 10 MB a minute in a "
                        "window of the usual size); High keeps more detail in larger files. The videos are WebM "
                        "files, which browsers, Discord and video players play.",
                        {{"normal", "Normal"}, {"high", "High"}}, "normal"));
  defs.push_back(choice(key::kClipLongest, "Videos", "Longest video",
                        "A video ends and is saved by itself after this long, so that a recording left running "
                        "does not fill the disk.",
                        {{"1", "1 minute"}, {"2", "2 minutes"}, {"5", "5 minutes"}, {"10", "10 minutes"},
                         {"30", "30 minutes"}},
                        "5"));
  defs.push_back(choice(key::kLanguage, "Game", "Game text language",
                        "Sets the language of the game's own text: its story, menus and names. Automatic: as the "
                        "computer is set, if the game has that language (otherwise English).",
                        {{"auto", "Automatic"},
                         {"english", "English"},
                         {"french", "French (Fran\u00e7ais)"},
                         {"german", "German (Deutsch)"},
                         {"italian", "Italian (Italiano)"},
                         {"spanish", "Spanish (Espa\u00f1ol)"},
                         {"japanese", "Japanese"}},
                        "auto"));
  defs.back().note = "Text in the game";
  defs.back().after_restart = true;
  defs.push_back(toggle(key::kSkipOpening, "Game", "Skip the opening",
                        "In a new game, Start skips the long story at the start, up to the game's title.",
                        true));
  defs.back().note = "with Start";
  defs.push_back(choice(key::kPartyFollow, "Game", "Party walks behind",
                        "On the field, the front row of the party walks behind the leader, as in the earlier "
                        "Golden Sun games: up to this many. They follow the leader's way, walk and stand, and "
                        "are made again in each area, the world map too; on the ship they are hidden.",
                        {{"off", "Off"}, {"1", "1"}, {"2", "2"}, {"3", "3"}}, "3"));
  defs.back().note = "Companions on the field";
  defs.push_back(choice(key::kBattleSpeed, "Game", "Battle speed",
                        "Runs battles this many times as fast, from the battle's music until the field is back; then "
                        "the speed chosen with 1, 2 and 3 again. The game itself stays as it is.",
                        {{"off", "Normal"}, {"2", "2x"}, {"4", "4x"}}, "off"));
  defs.push_back(choice(key::kWalkSpeed, "Game", "Walking speed",
                        "On the field, the leader walks and runs this many times as fast as the game's run, with the "
                        "d-pad and the stick alike; the rest of the game stays as it is. Climbing is not faster.",
                        {{"off", "Normal"}, {"1.5", "1.5x"}, {"2", "2x"}, {"3", "3x"}}, "off"));
  defs.push_back(toggle(key::kEnemyHp, "Game", "Enemy HP bars",
                        "In a battle, shows each enemy's HP, as a number and a bar, at the right of the battle "
                        "screen.",
                        false));
  defs.push_back(toggle(key::kQuickHeal, "Game", "Quick heal",
                        "On the field, a click or touch on the heal icon at the top right of the touch screen, or R, "
                        "heals the whole party with the healing Psynergy its members know, as if each spell were cast "
                        "from the menu: it costs their PP. Those who are down are not revived. The icon takes the "
                        "place of a Psynergy put on R.",
                        true));
  defs.back().note = "the icon at the top right, or R";
  defs.push_back(toggle(key::kPsynergyWheel, "Game", "Psynergy wheel",
                        "On the field, hold the right mouse button: the party's Psynergy for the field (not the "
                        "healing ones) are shown around the mouse, by element. Point at an element, then further out "
                        "at a Psynergy, and let go to cast it; the mouse wheel steps through them one by one. Grey ones "
                        "cannot be cast now. What is cast is put on L.",
                        true));
  defs.back().note = "the right mouse button, held";
  defs.push_back(toggle(key::kMenuClicks, "Game", "Clicks confirm in menus",
                        "In the game's menu and in battles, a click of the left mouse button on one of the game's icons "
                        "or buttons is a touch there, and a drag is the stylus's; a click beside them confirms what is "
                        "chosen (as A). On screens of text rows (the save files, the encyclopedia) the whole touch "
                        "screen is touched, and a click beside it confirms. The right button goes back (as B). Choose "
                        "with the mouse wheel. On the field, on the world map and in the name entry the left button "
                        "stays the stylus.",
                        true));
  defs.back().note = "left: A, right: B";
  defs.push_back(choice(key::kEncounterRate, "Game", "Random battles",
                        "How often battles come while walking: as the game has them, half as often, twice as often "
                        "or never. Battles of the story, and those you start yourself, stay as they are.",
                        {{"normal", "Normal"}, {"half", "Half as often"}, {"double", "Twice as often"}, {"off", "Off"}},
                        "normal"));
  defs.push_back(toggle(key::kUnsavedWarning, "Game", "Ask before quitting",
                        "Quitting, or going back to the launcher, asks first when the game was not saved in the "
                        "last two minutes of play.",
                        true));
  defs.back().note = "when not saved";
  defs.push_back(toggle(key::kAnalogWalking, "Controls", "Left stick: analog walking",
                        "On the field, a controller's left stick walks in any direction, from a walk to a run "
                        "by how far it is pushed. Off: the stick is the d-pad, as everywhere else.",
                        true));
  defs.push_back(choice(key::kProgramLanguage, "Program", "Program language",
                        "The language of the launcher, the settings and the menus. Automatic: as the computer is set.",
                        {{"auto", "Automatic"},
                         {"german", "German (Deutsch)"},
                         {"english", "English"},
                         {"italian", "Italian (Italiano)"},
                         {"french", "French (Fran\u00e7ais)"},
                         {"spanish", "Spanish (Espa\u00f1ol)"}},
                        "auto"));
  defs.back().note = "Menus of this program";
  defs.push_back(toggle(key::kCheckUpdates, "Program", "Check for updates",
                        "When the launcher starts, asks GitHub whether a newer version of Silver Dawn is out. "
                        "Only the list of releases is fetched; nothing about you or your game is sent.",
                        true));
  defs.push_back(toggle(key::kAutoUpdate, "Program", "Update automatically",
                        "When a newer version is out, the launcher downloads it from GitHub, puts it in place and "
                        "starts it, while you are on its first page; your saves and settings stay. Off: it is "
                        "offered, and Update now does the same.",
                        false));
  defs.back().note = "when a newer version is out";
  defs.push_back(choice(key::kReduceAnimations, "Program", "Reduce animations",
                        "Shows the launcher and the menus without movement: switches, pages and menus change at "
                        "once, or fade, instead of sliding and growing. Automatic: as Windows is set (Animation "
                        "effects); elsewhere off.",
                        {{"off", "Off"}, {"on", "On"}, {"auto", "Automatic"}}, "off"));
  defs.push_back(choice(key::kRenderer, "Advanced", "Drawing",
                        "Sets what draws the window.",
                        {{"vulkan", "Vulkan"}, {"system", "The system's own"}}, "vulkan"));
  defs.back().after_restart = true;
  defs.push_back(choice(key::kWorkerThreads, "Advanced", "Worker threads",
                        "Runs the game on one thread and draws and shows its pictures on another, and splits "
                        "the drawing of a picture between this many threads in all. The game, its timing and "
                        "its pictures stay the same; with Off, everything runs on one thread. Auto uses as "
                        "many as this computer has processors, at most 8 (Off with one).",
                        {{"auto", "Auto"}, {"off", "Off"}, {"2", "2"}, {"4", "4"}, {"8", "8"}}, "auto"));
  defs.back().after_restart = true;
  defs.push_back(toggle(key::kMoreMemory, "Advanced", "More memory for the game",
                        "Gives the game 6 MB more memory than the DS has, for when much is shown at once (the party "
                        "walking behind, crowded places). The game uses it only when its own memory is full.",
                        true));
  defs.back().after_restart = true;
  defs.push_back(toggle(key::kMoreTextureMemory, "Advanced", "More texture memory",
                        "Gives the game's textures a fourth block of 128 KB besides the DS's three, for places with "
                        "many different textures (towns, many figures). The game uses it only when its three blocks "
                        "are full.",
                        true));
  defs.back().after_restart = true;
  defs.push_back(toggle(key::kPlayBuilt, "Advanced", "Play the built game",
                        "Plays the game built from your ROM, when there is one.",
                        true));
  defs.push_back(number(key::kBuildJobs, "Advanced", "Parallel jobs",
                        "Sets how many files the builder compiles at once; 0 for one for each processor.",
                        0, 256, 0));
  defs.back().group = "Setup";
  SettingDef compiler;
  compiler.key = std::string(key::kBuildCompiler);
  compiler.chapter = "Advanced";
  compiler.label = "Compiler";
  compiler.help = "Names a C++ compiler for the builder to use, such as g++ or clang++; empty for Zig.";
  compiler.kind = SettingKind::Text;
  compiler.group = "Setup";
  defs.push_back(compiler);
  defs.push_back(choice(key::kLogLevel, "Advanced", "Detail",
                        "Sets how much the log records.",
                        {{"error", "Errors"}, {"warning", "Warnings"}, {"info", "What happens (normal)"},
                         {"debug", "In detail"}},
                        "info"));
  defs.back().group = "Log";
  defs.push_back(number(key::kLogsKept, "Advanced", "Logs kept", "Sets how many runs' logs are kept.", 1, 100, 10));
  defs.back().group = "Log";
  // Not in a chapter: kept for the launcher, or shown on its Debug page.
  SettingDef rom;
  rom.key = std::string(key::kRom);
  rom.label = "ROM";
  rom.help = "Holds the ROM last chosen.";
  rom.kind = SettingKind::Text;
  defs.push_back(rom);
  SettingDef skipped;
  skipped.key = std::string(key::kSkippedVersion);
  skipped.label = "Skipped version";
  skipped.help = "Holds the version that the launcher does not offer again (Skip this version); empty for none.";
  skipped.kind = SettingKind::Text;
  defs.push_back(skipped);
  SettingDef recommended;
  recommended.key = std::string(key::kRecommended);
  recommended.label = "Recommended settings applied";
  recommended.help = "Holds which version of the recommended settings was applied at a start; 0 for none yet.";
  recommended.kind = SettingKind::Number;
  recommended.low = 0;
  recommended.high = 1000;
  recommended.default_value = "0";
  defs.push_back(recommended);
  SettingDef by_program;
  by_program.key = std::string(key::kSetByProgram);
  by_program.label = "Set by the program";
  by_program.help = "Holds the settings the program set itself, which it may set again until you change them.";
  by_program.kind = SettingKind::Text;
  defs.push_back(by_program);
  SettingDef noted;
  noted.key = std::string(key::kLoweredNoted);
  noted.label = "Lowered graphics noted";
  noted.help = "Holds whether the note that the graphics were lowered for a smooth game was shown.";
  noted.kind = SettingKind::Toggle;
  noted.default_value = "off";
  defs.push_back(noted);
  SettingDef first;
  first.key = std::string(key::kFirstChoices);
  first.label = "First choices";
  first.help = "Holds whether the first start's choices (a window or full screen, the quality) are still to be made.";
  first.kind = SettingKind::Text;
  first.default_value = "";
  defs.push_back(first);
  SettingDef seen;
  seen.key = std::string(key::kSeenVersion);
  seen.label = "Version seen";
  seen.help = "Holds the version the last run was, for the list of what is new after an update.";
  seen.kind = SettingKind::Text;
  defs.push_back(seen);
  // Shown on the launcher's Debug page, not in a chapter.
  defs.push_back(toggle(key::kFrameLog, "", "Frame log",
                        "Writes what each frame costs to silver-dawn-frames.csv, next to the program, from the "
                        "next start of the game.",
                        false));
  defs.push_back(toggle(key::kFrameLogSync, "", "Sync mode",
                        "With the frame log: waits for the graphics hardware after each of its passes, so that "
                        "the log has each pass's real time. The game runs slower.",
                        false));
  defs.push_back(toggle(key::kProcessor2D, "", "2D by the processor",
                        "Draws the 2D pictures (backgrounds, sprites, text) with the processor, in place of the "
                        "graphics hardware, to compare the two. The game runs slower.",
                        false));
  defs.push_back(toggle(key::kPauseStep, "", "Pause and step",
                        "Hotkeys hold the game after the current frame (F5), run exactly one frame (F6) and "
                        "run on (F7). While held, nothing of the game runs; only the window is drawn.",
                        false));
  defs.push_back(toggle(key::kFrameOverlay, "", "Frame overlay",
                        "Shows the frame number, the frame's time, its three costliest parts and the graphics "
                        "card in a corner of the window, over the game's screens. F3 shows or hides it.",
                        false));
  defs.push_back(toggle(key::kCaptureHotkey, "", "Capture this frame",
                        "F2 writes the picture shown and the frame's row of the frame log to the captures "
                        "folder in the user data folder.",
                        false));
  defs.push_back(toggle(key::kPerfReport, "", "Performance report",
                        "At the end of each game, writes silver-dawn-performance.json next to the program: the "
                        "system, the graphics card and its driver, the settings and what each frame cost. "
                        "No pictures, game text, names or paths.",
                        false));
  defs.push_back(toggle(key::kGpuWorkarounds, "", "Known GPU issue workarounds",
                        "Applies the workarounds for the graphics card and driver in use where they are known "
                        "to have a problem. Switch off to check whether they are still needed.",
                        true));
  defs.push_back(choice(key::kDumpAssets, "", "Dump assets",
                        "Writes the game's 3D textures (PNG), sounds and music (Ogg Vorbis) to the dumps folder "
                        "as they are first used, from the next start of the game. For you only.",
                        {{"off", "Off"}, {"textures", "Textures"}, {"sounds", "Sounds"}, {"both", "Both"}},
                        "off"));
  // The bindings: not in a chapter of their own, as the Controls page draws
  // them; their defaults are input's.
  const auto bound_by_default = [on_steam_deck](const Control& c, bool keyboard) {
    // Hotkeys: F4, F8 to F12, and the right stick's button, which the DS has
    // no use for; the debug ones on keys only. Silver Dawn's menu needs no
    // key of its own (Escape and Guide open it), but on a Steam Deck L4.
    switch (c.hotkey) {
      case Hotkey::OpenMenu: return std::string(!keyboard && on_steam_deck ? kDeckMenuButton : "");
      case Hotkey::BottomScreenOnly: return std::string(keyboard ? "F9" : "rightstick");
      case Hotkey::RecordClip: return std::string(keyboard ? "F8" : "");
      case Hotkey::TopScreenPicture: return std::string(keyboard ? "F10" : "");
      case Hotkey::FullScreen: return std::string(keyboard ? "F11" : "");
      case Hotkey::Scaling: return std::string(keyboard ? "F12" : "");
      case Hotkey::Screenshot: return std::string(keyboard ? "F4" : "");
      case Hotkey::SpeedNormal: return std::string(keyboard ? "1" : "");
      case Hotkey::SpeedTwice: return std::string(keyboard ? "2" : "");
      case Hotkey::SpeedThrice: return std::string(keyboard ? "3" : "");
      case Hotkey::PauseFrame: return std::string(keyboard ? "F5" : "");
      case Hotkey::StepFrame: return std::string(keyboard ? "F6" : "");
      case Hotkey::ResumeFrame: return std::string(keyboard ? "F7" : "");
      case Hotkey::FrameOverlay: return std::string(keyboard ? "F3" : "");
      case Hotkey::CaptureFrame: return std::string(keyboard ? "F2" : "");
      case Hotkey::None: break;
    }
    for (const input::Binding& b :
         keyboard ? input::default_keyboard_bindings() : input::default_controller_bindings())
      if (b.button == c.button) return b.control;
    return std::string();
  };
  for (const Control& c : controls()) {
    for (const bool keyboard : {true, false}) {
      SettingDef d;
      d.key = keyboard ? c.keyboard_key : c.controller_key;
      d.label = (keyboard ? "Key for " : "Controller button for ") + c.label;
      d.help = "Binds a control to it; empty for none.";
      d.kind = SettingKind::Text;
      d.default_value = bound_by_default(c, keyboard);
      defs.push_back(d);
    }
  }
  return defs;
}

const std::vector<Control>& controls() {
  static const std::vector<Control> kControls = [] {
    using input::DsButton;
    std::vector<Control> list;
    for (const DsButton button : {DsButton::A, DsButton::B, DsButton::X, DsButton::Y, DsButton::L, DsButton::R,
                                  DsButton::Start, DsButton::Select, DsButton::Up, DsButton::Down, DsButton::Left,
                                  DsButton::Right}) {
      std::string id = input::name(button);
      std::transform(id.begin(), id.end(), id.begin(),
                     [](char ch) { return ch >= 'A' && ch <= 'Z' ? static_cast<char>(ch - 'A' + 'a') : ch; });
      list.push_back({input::name(button), "controls.keyboard." + id, "controls.controller." + id, button});
    }
    list.push_back({"Open Silver Dawn menu", "controls.keyboard.open_menu", "controls.controller.open_menu",
                    input::DsButton::A, Hotkey::OpenMenu});
    list.push_back({"Bottom screen only", "controls.keyboard.bottom_screen_only",
                    "controls.controller.bottom_screen_only", input::DsButton::A, Hotkey::BottomScreenOnly});
    list.push_back({"Top screen picture", "controls.keyboard.top_screen_picture", "controls.controller.top_screen_picture",
                    input::DsButton::A, Hotkey::TopScreenPicture});
    list.push_back({"Full screen", "controls.keyboard.full_screen", "controls.controller.full_screen", input::DsButton::A,
                    Hotkey::FullScreen});
    list.push_back({"Scaling", "controls.keyboard.scaling", "controls.controller.scaling", input::DsButton::A,
                    Hotkey::Scaling});
    list.push_back({"Screenshot", "controls.keyboard.screenshot", "controls.controller.screenshot", input::DsButton::A,
                    Hotkey::Screenshot});
    list.push_back({"Speed: normal", "controls.keyboard.speed_normal", "controls.controller.speed_normal",
                    input::DsButton::A, Hotkey::SpeedNormal});
    list.push_back({"Speed: twice as fast", "controls.keyboard.speed_twice", "controls.controller.speed_twice",
                    input::DsButton::A, Hotkey::SpeedTwice});
    list.push_back({"Speed: three times as fast", "controls.keyboard.speed_thrice", "controls.controller.speed_thrice",
                    input::DsButton::A, Hotkey::SpeedThrice});
    list.push_back({"Record a video", "controls.keyboard.record_clip", "controls.controller.record_clip",
                    input::DsButton::A, Hotkey::RecordClip});
    // Debug (launcher, Debug page).
    list.push_back({"Debug: pause", "controls.keyboard.debug_pause", "controls.controller.debug_pause",
                    input::DsButton::A, Hotkey::PauseFrame});
    list.push_back({"Debug: step one frame", "controls.keyboard.debug_step", "controls.controller.debug_step",
                    input::DsButton::A, Hotkey::StepFrame});
    list.push_back({"Debug: resume", "controls.keyboard.debug_resume", "controls.controller.debug_resume",
                    input::DsButton::A, Hotkey::ResumeFrame});
    list.push_back({"Debug: frame overlay", "controls.keyboard.debug_overlay", "controls.controller.debug_overlay",
                    input::DsButton::A, Hotkey::FrameOverlay});
    list.push_back({"Debug: capture this frame", "controls.keyboard.debug_capture", "controls.controller.debug_capture",
                    input::DsButton::A, Hotkey::CaptureFrame});
    return list;
  }();
  return kControls;
}

namespace {

std::vector<input::Binding> bindings(const platform::Settings& settings, bool keyboard) {
  std::vector<input::Binding> list;
  for (const Control& c : controls()) {
    if (c.hotkey != Hotkey::None) continue;
    const std::string control = settings.value(keyboard ? c.keyboard_key : c.controller_key);
    if (!control.empty()) list.push_back({control, c.button});
  }
  return list;
}

bool same_name(const std::string& a, const std::string& b) {
  const auto lower = [](char ch) { return ch >= 'A' && ch <= 'Z' ? static_cast<char>(ch - 'A' + 'a') : ch; };
  return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [&](char x, char y) {
           return lower(x) == lower(y);
         });
}

}  // namespace

std::vector<input::Binding> keyboard_bindings(const platform::Settings& settings) { return bindings(settings, true); }
std::vector<input::Binding> controller_bindings(const platform::Settings& settings) {
  return bindings(settings, false);
}

std::vector<std::string> bound_twice(const platform::Settings& settings, bool keyboard) {
  std::vector<std::string> keys;
  const std::vector<Control>& list = controls();
  const auto key_of = [&](const Control& c) { return keyboard ? c.keyboard_key : c.controller_key; };
  for (std::size_t i = 0; i < list.size(); ++i) {
    const std::string mine = settings.value(key_of(list[i]));
    if (mine.empty()) continue;
    for (std::size_t j = 0; j < list.size(); ++j) {
      if (j != i && same_name(mine, settings.value(key_of(list[j])))) {
        keys.push_back(key_of(list[i]));
        break;
      }
    }
  }
  return keys;
}

std::string screenshot_file_name(int year, int month, int day, int hour, int minute, int second, int number) {
  char when[40];
  std::snprintf(when, sizeof when, "%04d-%02d-%02d %02d-%02d-%02d", year, month, day, hour, minute, second);
  return std::string("Silver Dawn ") + when + (number > 1 ? " (" + std::to_string(number) + ")" : std::string()) + ".png";
}

std::string hotkey_binding(const platform::Settings& settings, Hotkey hotkey, bool keyboard) {
  for (const Control& c : controls())
    if (c.hotkey == hotkey && hotkey != Hotkey::None) return settings.value(keyboard ? c.keyboard_key : c.controller_key);
  return {};
}

bool opens_menu(const platform::Settings& settings, std::string_view control, bool keyboard) {
  if (control.empty()) return false;
  const std::string name(control);
  if (same_name(name, keyboard ? "Escape" : "guide")) return true;
  const std::string bound = hotkey_binding(settings, Hotkey::OpenMenu, keyboard);
  return !bound.empty() && same_name(name, bound);
}

std::vector<std::pair<std::string, std::string>> bottom_screen_switch(const platform::Settings& settings) {
  const std::string current = settings.choice(key::kArrangement);
  if (current == "bottom_only") return {{std::string(key::kArrangement), settings.choice(key::kPreviousArrangement)}};
  return {{std::string(key::kPreviousArrangement), current}, {std::string(key::kArrangement), "bottom_only"}};
}

bool move_capture_frame_key(platform::Settings& settings) {
  const std::string clip_key = "controls.keyboard.record_clip";
  const std::string capture_key = "controls.keyboard.debug_capture";
  if (settings.has_value(clip_key) || !same_name(settings.value(capture_key), "F8")) return false;
  const platform::SettingDef* def = settings.find(capture_key);
  if (def == nullptr) return false;
  // Where F2 is the key of something else already, none.
  bool taken = false;
  for (const Control& c : controls())
    if (c.keyboard_key != capture_key && same_name(settings.value(c.keyboard_key), def->default_value)) taken = true;
  return settings.set(capture_key, taken ? std::string() : def->default_value).ok();
}

bool debug_hotkey(Hotkey hotkey) {
  switch (hotkey) {
    case Hotkey::PauseFrame:
    case Hotkey::StepFrame:
    case Hotkey::ResumeFrame:
    case Hotkey::FrameOverlay:
    case Hotkey::CaptureFrame: return true;
    default: return false;
  }
}

void reset_controls(platform::Settings& settings, bool debug) {
  for (const Control& c : controls()) {
    if (debug_hotkey(c.hotkey) != debug) continue;
    settings.reset(c.keyboard_key);
    settings.reset(c.controller_key);
  }
}

gfx::LayoutOptions layout_options(const platform::Settings& settings) {
  gfx::LayoutOptions options;
  const std::string& arrangement = settings.choice(key::kArrangement);
  options.arrangement = arrangement == "side_by_side"  ? gfx::Arrangement::SideBySide
                        : arrangement == "bottom_only" ? gfx::Arrangement::BottomOnly
                        : arrangement == "main_screen" ? gfx::Arrangement::MainScreen
                        : arrangement == "stacked_main" ? gfx::Arrangement::StackedMain
                        : arrangement == "side_column" ? gfx::Arrangement::SideColumn
                                                       : gfx::Arrangement::Stacked;
  options.top_overlay = settings.toggle(key::kTopOverlay);
  options.stretch_2d = settings.toggle(key::kStretch2D);
  const std::string& at = settings.choice(key::kTopOverlayAt);
  options.top_overlay_at = at == "left" ? -1 : at == "right" ? 1 : 0;
  options.scaling = settings.choice(key::kScaling) == "fill" ? gfx::Scaling::Fit : gfx::Scaling::WholeNumbers;
  options.gap = static_cast<int>(settings.number(key::kGap));
  options.bottom_first = settings.toggle(key::kTouchScreenFirst);
  options.wide_width = widescreen(settings).ds_width();
  options.fill_width = widescreen_fills(settings);
  return options;
}

gfx::ScreenFilter screen_filter(const platform::Settings& settings) {
  const std::string& v = settings.choice(key::kScreenFilter);
  if (v == "smooth") return gfx::ScreenFilter::Smooth;
  if (v == "sharp") return gfx::ScreenFilter::Sharp;
  return gfx::ScreenFilter::SharpSmoothEdges;
}

TextureFilter texture_filter(const platform::Settings& settings) {
  const std::string& v = settings.choice(key::kTextures);
  if (v == "smooth") return TextureFilter::Smooth;
  if (v == "n64") return TextureFilter::ThreePoint;
  return TextureFilter::Sharp;
}

bool hardware_3d(const platform::Settings& settings) { return settings.choice(key::k3DDrawing) == "hardware"; }

int msaa_samples(const platform::Settings& settings) {
  const std::string& v = settings.choice(key::kAntiAliasing);
  return v == "msaa2" ? 2 : v == "msaa4" ? 4 : v == "msaa8" ? 8 : 1;
}

i18n::Language program_language(const platform::Settings& settings) {
  const std::string& chosen = settings.choice(key::kProgramLanguage);
  if (chosen == "german") return i18n::Language::German;
  if (chosen == "english") return i18n::Language::English;
  if (chosen == "italian") return i18n::Language::Italian;
  if (chosen == "french") return i18n::Language::French;
  if (chosen == "spanish") return i18n::Language::Spanish;
  return i18n::system_language();
}

nds::EdgeMarking edge_marking(const platform::Settings& settings) {
  using Marking = nds::EdgeMarking;
  const std::string chosen = settings.choice(key::kEdgeMarking);
  return chosen == "off" ? Marking::Off : chosen == "pixel" ? Marking::OnePixel : Marking::OriginalThickness;
}

nds::WideAspect widescreen(const platform::Settings& settings) {
  if (widescreen_fills(settings)) return nds::kWide16x9;
  return nds::wide_aspect_named(settings.choice(key::kWidescreen));
}

bool widescreen_fills(const platform::Settings& settings) { return settings.choice(key::kWidescreen) == "auto"; }

int frame_rate(const platform::Settings& settings) {
  const std::string chosen = settings.choice(key::kFrameRate);
  const int rate = chosen == "60"       ? 60
                   : chosen == "90"     ? 90
                   : chosen == "120"    ? 120
                   : chosen == "screen" ? kMostFrameRate
                                        : 0;
  return std::min(rate, kMostFrameRate);
}

unsigned worker_threads(const platform::Settings& settings, unsigned cores) {
  const std::string chosen = settings.choice(key::kWorkerThreads);
  if (chosen == "off") return 1;
  if (chosen == "2") return 2;
  if (chosen == "4") return 4;
  if (chosen == "8") return 8;
  return cores <= 1 ? 1 : std::min(cores, 8u);
}

int resolution_3d(const platform::Settings& settings, int shown_height) {
  const std::string chosen = settings.choice(key::k3DResolution);
  if (chosen == "10") return 10;
  if (chosen == "12") return 12;
  if (chosen.size() == 1 && chosen[0] >= '1' && chosen[0] <= '8') return chosen[0] - '0';
  // No more pixels than are shown: the rest of the way is smoothed (up to
  // 12x, a 4K screen's height).
  return std::clamp(shown_height / 192, 1, 12);
}

nds::UserSettings::Language game_language(const platform::Settings& settings) {
  using Language = nds::UserSettings::Language;
  const std::string& v = settings.choice(key::kLanguage);
  if (v == "french") return Language::French;
  if (v == "german") return Language::German;
  if (v == "italian") return Language::Italian;
  if (v == "spanish") return Language::Spanish;
  if (v == "japanese") return Language::Japanese;
  if (v == "auto") {
    const std::string_view code = i18n::first_of(i18n::system_languages(), {"en", "fr", "de", "it", "es"});
    if (code == "fr") return Language::French;
    if (code == "de") return Language::German;
    if (code == "it") return Language::Italian;
    if (code == "es") return Language::Spanish;
  }
  return Language::English;
}

std::filesystem::path settings_file(const std::filesystem::path& user_data) { return user_data / "settings.txt"; }

}  // namespace bd::ui
