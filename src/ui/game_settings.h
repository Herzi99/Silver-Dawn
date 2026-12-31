// Silver Dawn's settings: each one described once, here. The settings book
// (the window program's settings screens) is made from these descriptions,
// and so is the settings file, so a setting added here appears in both.
#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "gfx/screen_layout.h"
#include "input/bindings.h"
#include "nds/hardware_scene.h"
#include "nds/user_settings.h"
#include "nds/wide_aspect.h"
#include "core/i18n.h"
#include "platform/settings.h"

namespace bd::ui {

// Whether the frame rate is Screen by default (and recommended, and taken
// once in place of Original at the start of a new version: ui/
// recommended_settings.h). On since the in-between pictures keep each
// model's bones matched in order while the camera moves.
inline constexpr bool kScreenFrameRateByDefault = true;

// The keys.
namespace key {
inline constexpr std::string_view kScale = "display.scale";
inline constexpr std::string_view kArrangement = "display.arrangement";
inline constexpr std::string_view kPreviousArrangement = "display.previous_arrangement";
inline constexpr std::string_view kTouchScreenFirst = "display.touch_screen_first";
inline constexpr std::string_view kTitleLogo = "display.title_logo";
inline constexpr std::string_view kTopOverlay = "display.top_overlay";
inline constexpr std::string_view kTopOverlayAt = "display.top_overlay_at";
inline constexpr std::string_view kStretch2D = "display.stretch_2d";
inline constexpr std::string_view kGap = "display.gap";
inline constexpr std::string_view kScaling = "display.scaling";
inline constexpr std::string_view kScreenFilter = "display.filter";
inline constexpr std::string_view kHdText = "display.hd_text";
inline constexpr std::string_view kScreenEffect = "display.effect";
inline constexpr std::string_view kFullscreen = "display.fullscreen";
inline constexpr std::string_view kVsync = "display.vsync";
inline constexpr std::string_view kRenderer = "display.renderer";
inline constexpr std::string_view kTextures = "graphics.textures";
inline constexpr std::string_view k3DDrawing = "graphics.drawing_3d";
inline constexpr std::string_view k3DResolution = "graphics.resolution_3d";
inline constexpr std::string_view kFineCoordinates = "graphics.fine_coordinates";
inline constexpr std::string_view kPolygonRoom = "graphics.polygon_room";
inline constexpr std::string_view kSmoothModels = "graphics.smooth_models";
inline constexpr std::string_view kSmoothBackdrops = "graphics.smooth_backdrops";
// (a new name: before, outlines were on unless turned off; at the high
// resolutions they came out as broken black dashes around every figure)
inline constexpr std::string_view kEdgeMarking = "graphics.outlines";
inline constexpr std::string_view kAntiAliasing = "graphics.anti_aliasing";
inline constexpr std::string_view kWidescreen = "graphics.widescreen";
inline constexpr std::string_view kFrameRate = "graphics.frame_rate";
inline constexpr std::string_view kWidescreenHud = "graphics.widescreen_hud";
inline constexpr std::string_view kWorkerThreads = "graphics.worker_threads";
// Whether the game tells, once a run, that the computer cannot keep it at
// full speed, and offers the light settings (ui::recommended::SlowHint).
inline constexpr std::string_view kSlowHint = "graphics.slow_hint";
inline constexpr std::string_view kSound = "sound.enabled";
inline constexpr std::string_view kVolume = "sound.volume";
inline constexpr std::string_view kSoundQuality = "sound.quality";
inline constexpr std::string_view kInterpolation = "sound.interpolation";
inline constexpr std::string_view kReplaceMusic = "sound.music_pack";
inline constexpr std::string_view kMusicVolume = "sound.music_volume";
// Video clips (app/clip_recorder.h): Normal or High, and the longest a
// clip runs, in minutes.
inline constexpr std::string_view kClipQuality = "videos.quality";
inline constexpr std::string_view kClipLongest = "videos.longest";
inline constexpr std::string_view kPlayBuilt = "game.play_built";
inline constexpr std::string_view kLanguage = "game.language";
inline constexpr std::string_view kProgramLanguage = "game.program_language";
inline constexpr std::string_view kRom = "game.rom";
inline constexpr std::string_view kSkipOpening = "quality_of_life.skip_opening";
inline constexpr std::string_view kPartyFollow = "quality_of_life.party_follow";
inline constexpr std::string_view kBattleSpeed = "quality_of_life.battle_speed";
inline constexpr std::string_view kWalkSpeed = "quality_of_life.walk_speed";
inline constexpr std::string_view kEncounterRate = "quality_of_life.encounter_rate";
inline constexpr std::string_view kUnsavedWarning = "quality_of_life.unsaved_warning";
inline constexpr std::string_view kEnemyHp = "quality_of_life.enemy_hp";
inline constexpr std::string_view kQuickHeal = "quality_of_life.quick_heal";
inline constexpr std::string_view kPsynergyWheel = "quality_of_life.psynergy_wheel";
inline constexpr std::string_view kMenuClicks = "quality_of_life.menu_clicks";
inline constexpr std::string_view kMoreMemory = "game.more_memory";
inline constexpr std::string_view kMoreTextureMemory = "game.more_texture_memory";
inline constexpr std::string_view kAnalogWalking = "controls.analog_walking";
inline constexpr std::string_view kBuildJobs = "builder.jobs";
inline constexpr std::string_view kBuildCompiler = "builder.compiler";
inline constexpr std::string_view kLogLevel = "log.level";
inline constexpr std::string_view kLogsKept = "log.kept";
// The launcher's Updates page: not in the settings book.
inline constexpr std::string_view kCheckUpdates = "updates.check";
// Updates downloaded and put in place by themselves when the launcher
// finds one (app/self_update.h); off: offered only.
inline constexpr std::string_view kAutoUpdate = "updates.auto";
// Fewer movements in the launcher and the menus (ui/motion.h): nothing
// slides, grows or shakes; changes are shown at once or fade. "off" (the
// default: all of them), "on", or "auto": as the computer is set.
inline constexpr std::string_view kReduceAnimations = "program.reduce_animations";
// The version turned down in the launcher's popup ("Skip this version"): a
// tag, such as "v0.2.0"; empty for none.
inline constexpr std::string_view kSkippedVersion = "updates.skipped_version";
// The recommended settings' version last applied at a start
// (ui/recommended_settings.h); 0 for none yet. Not in the settings book.
inline constexpr std::string_view kRecommended = "program.recommended";
// The settings whose value the program set itself (the recommendations,
// the graphics lowered on a slow computer), comma-separated: until the
// player sets one, the program may set it again. Not in the settings book.
inline constexpr std::string_view kSetByProgram = "program.set_by_program";
// Whether the note that the graphics were lowered was shown. Not in the
// settings book.
inline constexpr std::string_view kLoweredNoted = "program.lowered_noted";
// Whether the launcher's page of first choices (window or full screen, the
// quality) is still to be shown: "due" in a settings file made at this
// start, "done" once chosen; empty (in a file of before) it is never shown.
// Not in the settings book.
inline constexpr std::string_view kFirstChoices = "program.first_choices";
// The version the last run was (BD_VERSION): after an update, the launcher
// shows once what is new since it (ui/whats_new.h).
inline constexpr std::string_view kSeenVersion = "updates.seen_version";
// The launcher's Debug page: not in the settings book.
inline constexpr std::string_view kFrameLog = "debug.frame_log";
inline constexpr std::string_view kFrameLogSync = "debug.frame_log_sync";
inline constexpr std::string_view kProcessor2D = "debug.processor_2d";
inline constexpr std::string_view kPauseStep = "debug.pause_step";
inline constexpr std::string_view kFrameOverlay = "debug.frame_overlay";
inline constexpr std::string_view kCaptureHotkey = "debug.capture_hotkey";
inline constexpr std::string_view kPerfReport = "debug.perf_report";
inline constexpr std::string_view kGpuWorkarounds = "debug.gpu_workarounds";
inline constexpr std::string_view kDumpAssets = "debug.dump_assets";
}  // namespace key

// `on_steam_deck`: the program runs on a Steam Deck (steam_deck_here()), where
// a few defaults differ: the back button L4 opens Silver Dawn's menu.
std::vector<platform::SettingDef> game_setting_definitions(bool on_steam_deck = false);

// The Controls chapter of the settings book: its settings, then the
// bindings, drawn by a page of their own (app/controls_page.h) rather than
// from the definitions.
inline constexpr std::string_view kControlsChapter = "Controls";
// The chapter of the sound's settings, which ends with the music pack and
// the music folder.
inline constexpr std::string_view kSoundChapter = "Sound";
// The chapter of what most players never need to change; it ends with the
// debug keys. The game's menu may leave it out.
inline constexpr std::string_view kAdvancedChapter = "Advanced";
// The chapter of the video clips' settings, which ends with their folder.
inline constexpr std::string_view kVideosChapter = "Videos";

// Something the window does, bound like a DS button.
enum class Hotkey {
  None,              // A DS button.
  BottomScreenOnly,  // The touch screen alone, or back to the screens before.
  FullScreen,        // Full screen or a window (Alt+Enter too).
  TopScreenPicture,  // The top screen's picture in the corner, on or off.
  Scaling,           // Whole-number scaling or filling the window.
  Screenshot,        // The picture shown now, as a PNG in the screenshots folder.
  // Fast forward: the game at its own speed, twice or three times as fast;
  // the speed stays until another is chosen.
  SpeedNormal,
  SpeedTwice,
  SpeedThrice,
  // A video clip of the window and the game's sound: started, or ended and
  // saved (app/clip_recorder.h).
  RecordClip,
  // Silver Dawn's own menu (settings, quit), as Escape and a controller's
  // Guide button open it; while it shows, closes it again. On a Steam Deck
  // the back button L4 by default: in Game Mode Steam keeps the Guide
  // (Steam) button for itself.
  OpenMenu,
  // Debug (launcher, Debug page), each only while its setting is on.
  PauseFrame,    // Pause and step: hold the game after the current frame.
  StepFrame,     // While held: run exactly one frame.
  ResumeFrame,   // Run on.
  FrameOverlay,  // The frame overlay on or off.
  CaptureFrame,  // Capture this frame: the picture and its frame-log row.
};

// What can be bound on the Controls page: a DS button or a hotkey, to a key
// and to a controller button. Each binding is a setting of its own, kept in
// the settings file like the others: the control's name as SDL names it
// ("Right Shift", "dpup"), or empty for none.
struct Control {
  std::string label;
  std::string keyboard_key;    // "controls.keyboard.<name>"
  std::string controller_key;  // "controls.controller.<name>"
  input::DsButton button = input::DsButton::A;  // When hotkey is None.
  Hotkey hotkey = Hotkey::None;
};
const std::vector<Control>& controls();
// Whether a hotkey is one of the debug ones (launcher, Debug page), whose
// bindings are in the Advanced chapter rather than in Controls.
bool debug_hotkey(Hotkey hotkey);
// The bindings of DS buttons the settings give: one for each bound.
std::vector<input::Binding> keyboard_bindings(const platform::Settings& settings);
std::vector<input::Binding> controller_bindings(const platform::Settings& settings);
// The key or controller button bound to a hotkey, as SDL names it; empty
// for none.
std::string hotkey_binding(const platform::Settings& settings, Hotkey hotkey, bool keyboard);
// The controller button bound to OpenMenu by default on a Steam Deck: L4,
// its upper left back button, which SDL names "paddle2". Elsewhere none.
inline constexpr std::string_view kDeckMenuButton = "paddle2";
// Whether a key (`keyboard`) or a controller button, as SDL names it, opens
// Silver Dawn's menu: Escape and the Guide button always, and the control
// bound to OpenMenu.
bool opens_menu(const platform::Settings& settings, std::string_view control, bool keyboard);

// Where the Screenshot hotkey keeps its pictures: "screenshots" in the user
// data folder.
inline std::filesystem::path screenshot_folder(const std::filesystem::path& user_data) {
  return user_data / "screenshots";
}
// The file name of a picture the Screenshot hotkey keeps, from the local date
// and time it was taken ("Silver Dawn 2026-12-27 19-13-33.png"); `number`
// above 1 for a second one in the same second ("... (2).png").
std::string screenshot_file_name(int year, int month, int day, int hour, int minute, int second, int number = 1);
// What the BottomScreenOnly hotkey sets, in order: to the touch screen
// alone, remembering the arrangement before; or from it, back to that one.
std::vector<std::pair<std::string, std::string>> bottom_screen_switch(const platform::Settings& settings);
// The keys of the bindings (keyboard or controller) whose control is also
// bound to another DS button.
std::vector<std::string> bound_twice(const platform::Settings& settings, bool keyboard);
// The key of the video clip, F8, was the debug key Capture this frame's
// before clips came: a settings file of then has F8 for it and no key for
// the clip. Capture this frame moves to its new default (F2), so that F8
// records and no two controls share a key.
// True if it changed something (then the file is to be saved).
bool move_capture_frame_key(platform::Settings& settings);
// Every binding back to its default; of the debug hotkeys only, or of the
// rest only.
void reset_controls(platform::Settings& settings, bool debug);

// The screens' arrangement the settings ask for.
// The language of the program's own texts (launcher, settings, menus).
i18n::Language program_language(const platform::Settings& settings);
gfx::LayoutOptions layout_options(const platform::Settings& settings);
// How the screens are scaled to the window.
gfx::ScreenFilter screen_filter(const platform::Settings& settings);
// How the 3D scenes' textures are drawn: sharp (nearest, as on the DS),
// smoothed (bilinear), or as the N64 smooths them (three-point).
enum class TextureFilter { Sharp, Smooth, ThreePoint };
TextureFilter texture_filter(const platform::Settings& settings);
// Whether the graphics hardware is to draw the 3D scenes.
bool hardware_3d(const platform::Settings& settings);
// How many times the DS's resolution the graphics hardware draws 3D scenes
// at (1 to 8), for a screen shown `shown_height` pixels high: as set, or
// for "auto" the least that is at least as high, so no detail is lost.
int resolution_3d(const platform::Settings& settings, int shown_height);
// The outlines the game asks for (edge marking): off, one DS pixel wide at
// any resolution, or one pixel of the resolution drawn at.
nds::EdgeMarking edge_marking(const platform::Settings& settings);
// Modern anti-aliasing of the 3D scenes with the graphics hardware (where
// the DS's own smoothing is not drawn): MSAA's points a pixel, 1 for none.
int msaa_samples(const platform::Settings& settings);
// Widescreen's aspect (Off, 16:9, 16:10 or 21:9): nds::kNotWide for Off.
// With the graphics hardware only (the caller checks). Automatic (Silver
// Dawn): 16:9, the shape a window opens at; the game widens the screen to
// the window it is shown in (widescreen_fills, gfx::fill_side).
nds::WideAspect widescreen(const platform::Settings& settings);
// Whether Widescreen is Automatic: as wide as the window lets the main
// screen be.
bool widescreen_fills(const platform::Settings& settings);
// The pictures a second the bottom screen's 3D is drawn at (60 to
// kMostFrameRate), or 0 for Original: as the game draws it.
inline constexpr int kMostFrameRate = 240;  // Screen: as many as it refreshes, up to this.
int frame_rate(const platform::Settings& settings);
// Worker threads (docs/DEVELOPMENT.md, "The thread model"): how many
// threads the game's frames are worked on by, for a computer with `cores`
// processors; 1 for Off: everything on one thread, as before there was a
// choice. Auto is Off with one processor, and else as many as it has, at
// most 8.
unsigned worker_threads(const platform::Settings& settings, unsigned cores);
// The language the console is set to, which the game reads at its start.
nds::UserSettings::Language game_language(const platform::Settings& settings);

// Where the settings are kept: settings.txt in the user data directory.
std::filesystem::path settings_file(const std::filesystem::path& user_data);

}  // namespace bd::ui
