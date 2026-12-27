// What the window program's parts share: the command line, the settings,
// the window and its renderer, and the program's own screens.
#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "app/gui.h"
#include "app/self_update.h"
#include "app/scene_recorder.h"
#include "app/update_check.h"
#include "app/mod_update.h"
#include "input/bindings.h"
#include "platform/settings.h"
#include "ui/problem_report.h"
#include "ui/recommended_settings.h"
#include "ui/whats_new.h"
#include "translated_table.h"

namespace bd::app {

// What the command line asked for besides settings, which go into the
// settings as values for this run.
struct Options {
  std::filesystem::path source;  // A ROM, or a folder extracted from one; empty: the launcher.
  bool unthrottled = false;
  bool interpret_only = false;
  std::uint64_t frames = 0;
  std::string capture;
  std::uint64_t capture_every = 0;
  std::uint64_t capture_from = 0;  // --capture-every from this frame on.
  // Write the 3D scene of the last frame here (nds/scene_dump.h).
  std::filesystem::path dump_3d;
  // Draw the 2D pictures with the processor too, and log where the graphics
  // hardware's differ.
  bool check_2d = false;
  // Frame by frame (debug/frame_stepper.h): hold after this frame (0:
  // never), then take this many single steps by themselves and run on.
  std::uint64_t pause_at = 0, step_count = 0;
  // Write the performance report here at the end (debug/perf_report.h).
  std::filesystem::path perf_report;
  std::filesystem::path record_sound;
  // --record: the window as a video (app/scene_recorder.h).
  RecordOptions record;
  // --user-data: the user data directory for this run, in place of the
  // usual one (platform::user_data_dir): for a recording that leaves the
  // player's settings and saves alone.
  std::filesystem::path user_data;
  // --music-dir: the replacement music's folder for this run (only read),
  // in place of the user data folder's "music": a recording with
  // --user-data plays the player's own pack.
  std::filesystem::path music_dir;
  // Write a hash of the emulated state at each frame's end here
  // (nds::Console::state_hash), a line a frame: for the Worker threads'
  // tests, that every thread count leaves the game as Off does.
  std::filesystem::path state_hash;  // Keep the game's sound in this WAV file.
  // The launcher downloads the music pack from here instead of from its own
  // link (ui/music_download.h): for trying a pack before its link is in.
  std::string music_pack_url;
  // The launcher's page to show first, past the setup (play, mods,
  // settings, help, setup or debug): for looking at its pages, with
  // --frames and --capture.
  std::string launcher_page;
  // With launcher_page: a file taken when the launcher first shows, as if
  // dropped on its window (a ROM, a patch or a mod package): for tests.
  std::string launcher_file;
  // For tests: mods' update sources and downloads may be http on this
  // computer (127.0.0.1, localhost) as well as https.
  bool mod_test_local = false;
  // The window's size in pixels (--window-size), in place of the one the
  // settings' scale gives: for trying a display's shape (3440 by 1440)
  // with the offscreen video driver. 0 by 0: the scale's.
  int window_width = 0, window_height = 0;
  // The game's own menu (Escape) opened at the last of --frames on these
  // pages in turn, comma-separated, each one's picture written to
  // --capture (FILE-N.bmp for more than one) once it is drawn: each
  // [de:|en:|it:|fr:|es:]PAGE[@WIDTHxHEIGHT], PAGE main, settings (settings-N for
  // its Nth chapter, from 1), djinn, treasure or practice. For looking at
  // its pages.
  std::string menu_page;  // Also write a frame every so many, named FILE-frame.bmp.
  std::vector<input::ScriptedPress> script;
  std::vector<input::ScriptedTouch> touches;
  std::vector<input::ScriptedStick> sticks;
  std::vector<input::ScriptedWheel> wheel;
  // The Psynergy wheel held open by a script (--psynergy-wheel): from frame
  // `first` to `last` as if the right button were held at the window's
  // middle, the pointer at x, y (window pixels); let go after `last`, what
  // it points at is cast. For tests.
  struct WheelHold {
    int x = 0, y = 0;
    std::uint64_t first = 0, last = 0;
  };
  std::vector<WheelHold> psynergy_wheel;
};

struct App {
  Options options;
  platform::Settings settings;
  std::filesystem::path user_data;
  // --music-dir: the replacement music's folder for this run (only read),
  // in place of the user data folder's "music": a recording with
  // --user-data plays the player's own pack.
  std::filesystem::path music_dir;     // Empty if there is none.
  std::filesystem::path settings_path;  // Empty: not saved.
  SDL_Window* window = nullptr;
  SDL_Renderer* renderer = nullptr;
  // The GPU device the renderer draws with, when it is SDL's GPU renderer
  // (on Vulkan): the graphics hardware's 3D scenes use it too. Destroyed
  // after the renderer.
  SDL_GPUDevice* gpu = nullptr;
  Gui gui;
  // The translated code linked in (bright-dawn-game), or an empty table.
  const TranslatedEntry* translation = nullptr;
  bool translated_build = false;
  // Whether the game being played runs translated code (linked in, or the
  // game built from the player's ROM), not only the interpreter.
  bool native_code = false;
  // What happened as the window was opened: a backend that failed and the
  // renderer used instead (for the performance report).
  std::vector<std::string> start_notes;
  // What "Report a problem" fills in; kept up to date as the run goes on.
  ui::ProblemReport report;
  // The check for a newer Silver Dawn: asked of GitHub once a start, when
  // the launcher first shows, and kept while the game is played; and
  // whether its popup has been shown this start (ui/update_check.h).
  UpdateCheck update;
  ui::UpdateOffer update_offer;
  // The newer version downloaded and put in place (app/self_update.h): kept
  // for the run, as the launcher is made again each time the game ends.
  SelfUpdate self_update;
  // The installed mods' update check (asked with the program's own), and a
  // mod's newer patch being downloaded after the player clicked Update
  // (app/mod_update.h); kept for the run as those are.
  ModUpdateCheck mod_update;
  ModDownload mod_download;
  // What is new since the version of the last run (ui/whats_new.h): decided
  // once a start, as the settings are read. The launcher opens its page by
  // itself the first time it shows (`opened`), and lists it with the pages
  // until the player clicks it away (`dismissed`), for this run only.
  struct WhatsNew {
    ui::WhatsNewPlan plan;
    std::string before;  // The version of the last run; empty if none or not known.
    bool opened = false;
    bool dismissed = false;
  } whats_new;

  // What the recommended settings go by (ui/recommended_settings.h): found
  // when first asked (the graphics device's type asks a Vulkan instance of
  // its own), then kept.
  std::optional<ui::Machine> machine_found;
  // The settings set anew at this start (recommended or new defaults), as
  // a note the game shows once at its foot; empty for none.
  std::string settings_note;

  explicit App(platform::Settings s) : settings(std::move(s)) {}

  const ui::Machine& machine();

  // The player changed these settings (or the program, with `by_player`
  // false: ui::recommended keeps which): saved, and logged.
  void settings_changed(const std::vector<std::string>& keys, bool by_player = true);
  void set_setting(std::string_view key, std::string_view value);
};

// Shows a message in a box, as well as logging it, since on Windows the
// window program has no console to print to.
void complain(SDL_Window* window, const std::string& message);

// Fewer animations (ui/motion.h) from now on, when the setting Reduce
// animations is on or the computer is set to show fewer.
void apply_motion_setting(const platform::Settings& settings);

// Opens a folder in the system's file manager, making it first if need be.
void open_folder(const std::filesystem::path& folder);

// The music folder in the user data folder (empty if there is none): the
// replacement music is read from it (audio/music_pack.h), and the music
// pack goes into it. Made at start, so that it is there to be filled.
std::filesystem::path music_folder(const std::filesystem::path& user_data);

// Where the frame log is written (launcher, Debug page): next to the
// program.
std::filesystem::path frame_log_path();
// Where the performance report is written when the launcher's Debug page
// asks for it: next to the program too.
std::filesystem::path perf_report_path();

// "Report a problem": opens the project's bug form in the browser, with what
// is known of this run filled in, and the folder of the logs, so that the
// log can be attached.
void report_problem(const App& app);

}  // namespace bd::app
