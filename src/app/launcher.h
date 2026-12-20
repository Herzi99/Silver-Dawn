// The launcher: what the window program shows when it is started without a
// ROM, so that a player never needs the command line.
//
// Until the game has been built for this version of Bright Dawn, it is the
// setup instead: one page, in the program's own look (nothing of the game is
// shown before the game is built), on which the player chooses their ROM and
// builds the game, and only then goes on to the launcher. The launcher is
// dressed in the game's own settings menu, read from that ROM: its wooden
// board, strips of parchment, title ribbon and message bar, the travel
// journal's parchment, and the game's font (app/menu_skin.h), on every page.
// Its window is 4 by 3, as those pictures are, and is not resized.
//
// The launcher's pages, listed down the board's left side on each of them:
//   Play      the first page: the save (whose game, how far, how long
//             played) and the ROM on strips of parchment, and the Play
//             button; Escape, or a click on the message bar, opens the
//             settings; when a newer version is out, a popup says so, once
//             a start (ui::UpdateOffer);
//   Build     choose the ROM (remembered), and build the game library from
//             it, its code translated to C++ and compiled for this computer,
//             following the builder as it goes; what it needs and the
//             computer lacks is fetched for the build and removed after it;
//             and download the music pack (as on the setup's page too);
//   Settings  the settings book;
//   Updates   whether a newer Bright Dawn is out on GitHub (asked when the
//             launcher starts, unless switched off), and its page; when
//             one is, the first page's message bar says so;
//   Log       where this run's log is.
#pragma once

#include <deque>
#include <filesystem>
#include <initializer_list>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "app/app.h"
#include "app/build_tools.h"
#include "app/child_process.h"
#include "app/fetch.h"
#include "app/menu_skin.h"
#include "app/menu_widgets.h"
#include "app/music_download.h"
#include "app/settings_book.h"
#include "app/update_check.h"
#include "rom/rom.h"
#include "ui/build_progress.h"
#include "ui/save_summary.h"

namespace bd::app {

struct LauncherChoice {
  enum Kind { Quit, Play } kind = Quit;
  std::filesystem::path rom;
};

class Launcher {
 public:
  explicit Launcher(App& app);
  ~Launcher();
  // Shows the launcher until the player chooses.
  LauncherChoice run();

 private:
  enum class Page { Play, SilverDusk, Build, Settings, Updates, Log, Debug };
  struct RomCheck {
    bool ok = false;
    std::string text;   // What it is, or what is wrong with it (in English, for the log).
    std::string shown;  // The same in the player's language.
  };
  enum class BuiltState { None, Ready, OtherVersion, Broken };

  // Between frames only: the game's menus, read from the ROM, change.
  void choose_rom(const std::filesystem::path& path);
  // A file the player gave (dropped, chosen, or written by the town builder):
  // a ROM is chosen and its game built if it is not yet; a patch (.xdelta) is
  // applied to the chosen ROM first.
  void take_file(const std::filesystem::path& path);
  void apply_patch(const std::filesystem::path& patch);
  void build_if_needed();
  // The save of the game the player played before, taken over by this one
  // when it has none yet (a mod changed again in the town builder, say).
  std::filesystem::path save_path(std::uint32_t code_id) const;
  bool take_over_save(std::uint32_t from_code, const std::string& from_name);
  // The game's menus from the ROM, now open, for the launcher's look.
  void read_menu_art(const rom::Rom& rom);
  // In the game's look when its menus could be read from the ROM, and the
  // setup is done; null for ImGui's own.
  const menu::Look* look() const {
    return !setup_ && skin_.ready() && app_.gui.has_game_font() ? &look_ : nullptr;
  }
  // What the save of the game in the ROM holds, if there is one.
  void read_save(std::string_view game_code);
  // Whether the setup has to be gone through first: the game is not built
  // for this version (the build of the developers' own, with the game linked
  // in, needs none).
  bool needs_setup() const;
  void check_tools();
  void check_built_game();
  bool building() const { return fetch_ != nullptr || build_ != nullptr; }
  void begin_build_output();
  void add_output(std::string_view text);
  void start_build();
  void start_builder(const std::vector<std::string>& python);
  void stop_build();
  // `result`: what happened, as for i18n::trf (shown in the player's
  // language, logged in English); nullptr when the game was built.
  void finish_build(bool ok, const char* result, std::initializer_list<std::string_view> arguments = {});
  void poll_build();
  void play(LauncherChoice& choice);

  void draw(LauncherChoice& choice, bool& done);
  void draw_setup();
  // In the game's look, as its settings menu: the title on its ribbon, the
  // page on the wooden board, and the message bar below it.
  void draw_dressed(LauncherChoice& choice, bool& done);
  // The first page: the save and the ROM, on strips of parchment as the
  // settings' lines are, and the Play button.
  void draw_play_board(LauncherChoice& choice, bool& done);
  // The popup about a newer version (ui::UpdateOffer: once a start), and
  // the player's answer: its page, later, or skip this version.
  void draw_update_popup();
  void draw_pages_dressed(LauncherChoice& choice, bool& done);
  // The first page in the program's own look.
  void draw_start(LauncherChoice& choice, bool& done);
  // A page on parchment, filling what is left of the current window.
  void begin_paper(const char* id);
  void end_paper();
  void draw_rom_chooser();
  bool play_button(LauncherChoice& choice, bool& done, ImVec2 size);
  // The save, in a line or two.
  std::string save_text() const;
  void draw_build();
  bool can_build() const;
  // The build's button (or Stop, and how far it is), and its result.
  void draw_build_controls();
  // Silver Dusk's town builder (SilverDusk.exe next to the program): started
  // with the chosen ROM; a ROM it writes is offered, built and played.
  void draw_town_builder();
  void draw_silver_dusk();
  void start_town_builder();
  void poll_town_builder();
  // Everything the build printed, in what is left of the page.
  void draw_build_output();
  // The music pack: its button (or Stop, and how far it is), its result,
  // and what is in the music folder now.
  void draw_music_pack();
  // Starts the music pack's download into the music folder, if it has a
  // link and none is running; the log says why it could not start.
  void start_music_download();
  // The link the music pack is downloaded from: --music-pack-url, or the
  // pack's own (ui/music_download.h); empty if there is none yet.
  std::string music_pack_link() const;
  void draw_log();
  // The check for a newer version, and its result.
  void draw_updates();
  // Whether the check found a newer version.
  bool update_found() const;
  // Where a click on the first page's message bar goes.
  Page bar_page() const { return update_found() ? Page::Updates : Page::Settings; }
  // Tools to find out what is slow or wrong: the frame log.
  void draw_debug();
  // A setting that is on or off, in either look; its buttons lined up with
  // those of the page's other switches, `columns`.
  void draw_toggle(std::string_view key, std::initializer_list<std::string_view> columns);
  // A choice of the Debug page, as draw_toggle() draws a switch: a button
  // for each value.
  void draw_choice(std::string_view key, std::initializer_list<std::string_view> columns);

  // Pieces of the pages, in either look.
  void heading(const char* text) const;
  void note(const std::string& text) const;
  void coloured(bool good, const std::string& text) const;
  ImVec4 colour(bool good) const;
  bool button(const char* label, ImVec2 size = ImVec2(0, 0)) const;
  bool small_button(const char* label) const;
  // What the item just drawn does, for the message bar when it is hovered.
  void explain(const char* text);
  // The message bar's text when nothing is hovered.
  std::string standing_hint() const;

  App& app_;
  Page page_ = Page::Play;
  bool setup_ = false;  // The setup is shown instead of the launcher.
  MenuSkin skin_;
  menu::Look look_;
  bool skin_changed_ = false;  // The game font is to change before the next frame.
  std::string hint_;           // For the message bar, this frame.
  bool update_popup_ = false;  // The popup about a newer version is open.
  bool play_shown_ = false;    // The first page was shown last frame too.
  SettingsBook book_;
  std::filesystem::path rom_;
  // Typed by the player during a frame: chosen before the next.
  std::optional<std::filesystem::path> rom_asked_;
  RomCheck rom_check_;
  std::optional<ui::SaveSummary> save_;
  bool font_dressed_ = false;  // The game's font is the program's now.
  std::string rom_typed_;
  // The file dialog answers from another thread.
  struct DialogAnswer {
    std::mutex mutex;
    std::optional<std::string> path;
    std::string error;
    bool open = false;
  };
  std::shared_ptr<DialogAnswer> dialog_ = std::make_shared<DialogAnswer>();

  std::filesystem::path library_;  // Where the game library is kept (for this ROM's code).
  std::uint32_t code_id_ = kReleaseCode;  // program_code_id of the chosen ROM.
  std::string game_code_;                 // Its game code (BO5P), when it is one.
  // The game chosen before this one, whose save can be taken over.
  std::optional<std::uint32_t> previous_code_;
  std::string previous_name_;
  std::optional<std::uint32_t> town_source_code_;  // The code of the ROM the town builder opened.
  std::string save_result_;
  bool save_failed_ = false;
  std::filesystem::path program_;  // This program, which the library is built for.
  std::optional<std::filesystem::path> builder_;
  FoundTool python_;
  bool tools_checked_ = false;
  BuiltState built_state_ = BuiltState::None;
  std::string built_detail_;

  std::unique_ptr<Fetch> fetch_;
  std::unique_ptr<ChildProcess> build_;
  std::optional<std::filesystem::path> town_builder_;     // SilverDusk.exe, if it is next to the program.
  std::unique_ptr<ChildProcess> town_process_;
  // A town ROM built by an older town builder: built again by the new one
  // (its --rebuild-if-old) before it is played; the save goes on with it.
  std::unique_ptr<ChildProcess> rebuild_process_;
  std::filesystem::path rebuild_rom_;   // The ROM being looked at.
  std::uint32_t rebuild_code_ = 0;      // Its code before.
  std::string rebuild_result_;          // What happened, for the Play page.
  bool rebuild_failed_ = false;
  std::set<std::filesystem::path> rebuild_checked_;  // Looked at in this run.
  void check_town_rom();
  void poll_rebuild();
  bool rebuilding() const { return rebuild_process_ != nullptr; }
  std::filesystem::path town_source_;                   // The ROM it was opened with.
  std::filesystem::file_time_type town_started_{};       // When it was started: newer ROMs are its.
  std::vector<std::filesystem::path> town_folders_;     // Where its ROM is looked for.
  std::optional<std::filesystem::path> town_rom_;        // The newest ROM it wrote.
  std::uint64_t town_checked_at_ = 0;
  std::string patch_result_;  // What became of the last patch given.
  bool patch_failed_ = false;
  ui::BuildProgress progress_;
  std::deque<std::string> output_;
  bool scroll_to_end_ = false;
  bool stopping_ = false;
  std::uint64_t stop_asked_at_ = 0;
  std::uint64_t build_started_at_ = 0;
  std::string build_result_;
  bool build_failed_ = false;

  MusicDownload music_;
  // The setup: the music pack is downloaded when the build starts (a box,
  // ticked at first), where the music folder has no music yet.
  bool music_with_build_ = true;
  std::size_t music_count_ = 0;  // The pieces of music in the music folder, as last counted,
  std::uint64_t music_counted_at_ = 0;  // when (SDL's ticks),
  MusicDownload::State music_counted_state_ = MusicDownload::State::Idle;  // and the download's state then.
};

}  // namespace bd::app
