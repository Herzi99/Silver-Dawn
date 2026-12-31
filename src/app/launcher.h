// The launcher: what the window program shows when it is started without a
// ROM, so that a player never needs the command line.
//
// Everything is in the launcher's own look (app/menu_widgets.h): wooden
// planks, ribbons and cards of parchment, drawn by the program itself, with
// nothing read from a ROM, from the very first start on: there the Play
// page asks for the ROM. The game is set up on the Play page, on a card with
// its bar, step, time, Stop and the log behind Details: at the first start
// once the ROM is chosen, and again by itself when it must be (an update that
// changed the game key, a mod built again with changed code that cannot
// borrow the release's library; app::launcher_opening). Play can be pressed
// once it is done. The window is 4 by 3 and is not resized.
//
// The launcher's pages, listed down the board's left side on each of them,
// with the version below them:
//   Play      the first page: the save (whose game, how far, how long
//             played), the game chosen (the original or a mod) with buttons
//             to choose another game or add a mod, a line with a bar while
//             the game is set up or a mod is adapted to a newer Silver Dusk,
//             and the Play button; the ROM is chosen here only. Escape opens
//             the settings; when a newer version is out, a popup says so,
//             once a start (ui::UpdateOffer);
//   Mods      play a mod (a patch, .xdelta, chosen or dropped on the
//             window), make one (Silver Dusk's mod kit, opened with the
//             ROM), and the games known, each with its save of its own;
//   Settings  the settings book;
//   What's new  after an update, for the first run only: what changed since
//             the version the player had before (ui/whats_new.h), opened by
//             itself once and listed above the others until it is clicked
//             away; afterwards under Help & Info;
//   Help      the version and whether a newer one is out on GitHub (asked
//             when the launcher starts, unless switched off), reporting a
//             problem and the log; and, under Advanced, the game's setup
//             (the game library built from the ROM, its code translated to
//             C++ and compiled for this computer; what it needs and the
//             computer lacks is fetched for it and removed after it) and the
//             tools to find out what is slow or wrong.
#pragma once

#include <deque>
#include <filesystem>
#include <initializer_list>
#include <map>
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
#include "app/mod_install.h"
#include "app/patch_rom_search.h"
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
  enum class Page { Play, Mods, Settings, Help, Setup, Debug, WhatsNew, FirstChoices };
  // The page of the list that is shown as chosen: Help for its own pages,
  // and for What's new once it is no longer listed.
  Page listed(Page page) const {
    if (page == Page::WhatsNew) return whats_new_listed() ? page : Page::Help;
    if (page == Page::FirstChoices) return Page::Play;
    return page == Page::Setup || page == Page::Debug ? Page::Help : page;
  }
  // What's new is listed with the pages: after an update, until it is
  // clicked away, for this run (App::WhatsNew).
  bool whats_new_listed() const { return app_.whats_new.plan.show && !app_.whats_new.dismissed; }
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
  // A patch applied to the chosen ROM, or, where it does not fit, to the
  // ROM it was made from, looked for among the player's ROMs (patch_rom_search.h);
  // `rom` is the one the player chose for it (the button under a patch that
  // fit none). Where none fits, the result says what it needs, with that
  // button (pending_patch_).
  void apply_patch(const std::filesystem::path& patch, const std::optional<std::filesystem::path>& rom = {});
  // A mod package of Silver Dusk (app/mod_install.h): the patch for the
  // player's release applied to their clean ROM, the mod remembered with its
  // release (mods.txt), chosen and set up as a patch is. The clean ROM is
  // looked for as a patch's ROM is, of the other release too where the mod
  // has no patch for the player's; `rom` as above.
  void install_package(const std::filesystem::path& path, const std::optional<std::filesystem::path>& rom = {});
  // The player's unchanged ROM of a release ("EU", "US"): the chosen one or
  // one of the games known, checked by its SHA-1. Nothing if there is none.
  std::optional<std::filesystem::path> clean_rom_of(const std::string& release);
  // The ROMs a patch from `patch_folder` may have been made from
  // (patch_rom_candidates): the one the chosen ROM was made from, the games
  // known, the ROMs mods were made from before, and the ROMs in the chosen
  // ROM's folder and the patch's.
  std::vector<std::filesystem::path> rom_candidates(const std::filesystem::path& patch_folder,
                                                    const std::filesystem::path& except);
  // `patched` was made from `source`: kept in rom_sources.txt.
  void remember_source(const std::filesystem::path& patched, const std::filesystem::path& source);
  // Whether the chosen ROM is already changed (not an unchanged dump).
  bool chosen_rom_changed();
  // "the unchanged European ROM (BO5P)", in the player's language.
  static std::string unchanged_rom_text(std::string_view release);
  // "The ROM set up (...) is already changed ..." or which release it is,
  // when that is why a patch does not fit; empty otherwise.
  std::string chosen_rom_text(std::string_view needed_release);
  // The button under a patch that fit none of the player's ROMs: a ROM
  // chosen for it.
  void draw_patch_rom_button();
  // The mod installed or updated: remembered, chosen and set up.
  void installed_mod(const ui::InstalledMod& mod);
  // Update of an installed mod: its newer patch downloaded (after the click),
  // then checked and applied once it is there (poll_mod_update), the mod's
  // save backed up first.
  void start_mod_update(const ui::ModUpdateFound& found);
  void poll_mod_update();
  // The installed mods, each with its version, release and update.
  void draw_installed_mods();
  // A story patch (kind "story") goes on from the player's save of the
  // original game of its release: a copy of it (checked by
  // ui::original_save_problem) becomes the patch's save, the patch's own
  // save, if it has one, copied aside first. Never from a mod's save.
  void continue_from_original(const ui::InstalledMod& mod);
  // The story patch installed from the ROM `rom`, if it is one.
  const ui::InstalledMod* story_patch_of(const std::filesystem::path& rom) const;
  // The save file of the original game of a release, and of the mod's ROM
  // (empty if the mod's ROM is not among the games known yet).
  std::filesystem::path original_save_path(const std::string& release) const;
  std::filesystem::path mod_save_path(const ui::InstalledMod& mod) const;
  void build_if_needed();
  // The save of the game the player played before, taken over by this one
  // when it has none yet (a mod changed again in the town builder, say).
  std::filesystem::path save_path(std::uint32_t code_id) const;
  bool take_over_save(std::uint32_t from_code, const std::string& from_name);
  // The launcher's look (app/menu_widgets.h), on every page and at the first
  // start too: it needs nothing of the ROM.
  const menu::Look* look() const { return &look_; }
  // What the save of the game in the ROM holds, if there is one.
  void read_save(std::string_view game_code);
  // Whether the setup has to be gone through first: the game is not built
  // for this version (the build of the developers' own, with the game linked
  // in, needs none).
  bool needs_setup() const;
  void check_tools();
  void check_built_game();
  // For a mod without a game library of its own: the release's code made
  // from the original ROM among the games known, when it is not kept yet
  // (app::release_code_path).
  void keep_release_code();
  bool building() const { return fetch_ != nullptr || build_ != nullptr; }
  void begin_build_output();
  void add_output(std::string_view text);
  // The game set up for the chosen ROM; for a mod without a game library of
  // its own whose release's library is of before (an update), the release's
  // again, from the player's unchanged ROM, so that the mod borrows it as
  // before (and a mod built again later needs no setup). `own`: the mod's
  // own, as Translate the mod fully asks.
  void start_build(bool own = false);
  void choose_build_target(bool own);
  // The chosen game has to be set up before it plays natively: its library
  // (or for a mod, the release's) cannot be used.
  bool setup_wanted() const;
  void start_builder(const std::vector<std::string>& python);
  // Python for the builder where there is none: kept in the tools folder
  // after the first build (app/fetch.h).
  void start_python_fetch();
  // A mod with the release's code, played the first time since it has a
  // save of its own: that save made from the one it shared with the
  // original (app::take_over_shared_save).
  void take_over_shared_save_once();
  // The builder's --tools-dir: the compiler kept between builds.
  void add_tools_folder(std::vector<std::string>& args) const;
  void stop_build();
  // `result`: what happened, as for i18n::trf (shown in the player's
  // language, logged in English); nullptr when the game was built.
  void finish_build(bool ok, const char* result, std::initializer_list<std::string_view> arguments = {});
  void poll_build();
  void play(LauncherChoice& choice);

  void draw(LauncherChoice& choice, bool& done);
  // In the launcher's look: on wooden planks, the column of pages on the
  // left, the page beside it, and on all but the first page the message bar
  // below it.
  void draw_dressed(LauncherChoice& choice, bool& done);
  // The column: the name, the list of pages, the card of updates, and the
  // version at its foot.
  void draw_page_list();
  void draw_page(LauncherChoice& choice, bool& done);
  // The popup about a newer version (ui::UpdateOffer: once a start), and
  // the player's answer: its page, later, or skip this version.
  void draw_update_popup();
  // The first start's page (key::kFirstChoices): a window or full screen,
  // and the quality, preselected for this computer; opened by itself while
  // it is due, once the game is set up.
  void open_first_choices();
  void draw_first_choices();
  // The popup of the backups of the chosen game's save (nds/save_backups.h):
  // when each was taken and what it holds, and one restored after the player
  // has confirmed it. read_backups() reads the list again.
  void draw_backups_popup();
  void read_backups();
  // A page on parchment, filling what is left of the current window.
  void begin_paper(const char* id);
  void end_paper();
  // The first page: the save, the game chosen, how its setup goes, Play.
  void draw_play(LauncherChoice& choice, bool& done);
  // The line with a bar while the game is set up or a mod adapted; false
  // when neither is going on and nothing came of it to say.
  // `card_drawn`: the setup's card is already on the page, above.
  bool draw_status(bool card_drawn = false);
  // The card of the setup, on the Play page and on the first start's page:
  // why it is set up, its bar, step, time and Stop while it runs, what came
  // of it, what is missing, and the log behind Details.
  void draw_setup_card();
  // Update now, with its bar, or the release's page where this program
  // cannot update itself.
  void draw_update_now();
  // What the setup printed, `height` tall, scrolled to its end as it grows.
  void draw_log(float height);
  bool play_button(LauncherChoice& choice, bool& done, ImVec2 size);
  // Why Play cannot be pressed now; empty when it can.
  std::string play_blocked() const;
  // The game chosen as the player knows it: "Original (Europe)", or
  // 'Mod "Dennis' Town"'; and a few words about it.
  std::string game_name(const KnownGame& game) const;
  // The file dialog for a ROM (.nds) or a patch (.xdelta): what is chosen
  // is taken as a file dropped on the window is.
  void choose_file(bool patch);
  bool dialog_open() const;
  // On a page that needs a ROM, when none is chosen: a line that says so,
  // with a button to the Play page, where it is chosen. False then.
  bool rom_line();
  // The save of a game, in a line: whose, how far, how long played.
  std::string save_line(const KnownGame& game) const;
  void draw_mods();
  // The games known (games.txt), each with its save: chosen here, or a
  // save taken over from another.
  void draw_known_games();
  void remember_game();
  // The game's setup (under Help, Advanced): what it needs, the game
  // library, and its build with its log.
  void draw_game_setup();
  bool can_build() const;
  // The build's button (or Stop, and how far it is), and its result.
  void draw_build_controls();
  // Silver Dusk with the chosen ROM: its mod kit, or with `editors`
  // straight into its editors (--editor).
  void start_town_builder(bool editors, bool story = false);
  void poll_town_builder();
  // Everything the build printed, in what is left of the page.
  void draw_build_output();
  // Starts the music pack's download into the music folder, if it has a
  // link and none is running; the log says why it could not start.
  void start_music_download();
  // The link the music pack is downloaded from: --music-pack-url, or the
  // pack's own (ui/music_download.h); empty if there is none yet.
  std::string music_pack_link() const;
  // Help & Info: the version and updates, problems, and the way to the
  // advanced pages.
  void draw_help();
  // What is new in this version (ui/whats_new.h): the changes in their
  // groups, scrolled on a card, and the button that clicks the page away.
  void draw_whats_new();
  // Opens What's new, if it is listed and was not opened yet in this run.
  void open_whats_new();
  // What What's new lists: the changes since the version of before, after an
  // update; else this version's own.
  ui::WhatsNewPlan whats_new_view() const;
  // Whether the check found a newer version.
  bool update_found() const;
  // A release to update to: a newer one, or, for a test build (which
  // cannot be compared with the releases), the newest.
  bool update_offered() const;
  // Whether this program can update itself to it: a release's package for
  // this system, and a program that is not the developers' own build.
  bool can_update() const;
  void start_update();
  // The card of updates, always in the column of pages: the newer version
  // and Update now, how far the update or the check is, or that this one
  // is the newest, with Check for updates.
  void draw_update_card();
  // For an AppImage that is not updated by itself: how to put the new one
  // in place by hand.
  void draw_appimage_by_hand();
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
  // Goes on beside the last item for the button `label` (as button() draws
  // it), or under it where the button would not fit: longer translations
  // wrap instead of running past the card.
  void beside(const char* label) const;
  float button_width(const char* label) const;
  bool small_button(const char* label) const;
  // What the item just drawn does, for the message bar when it is hovered.
  void explain(const char* text);
  // The message bar's text when nothing is hovered.
  std::string standing_hint() const;

  App& app_;
  Page page_ = Page::Play;
  bool first_start_ = false;  // Nothing was set up on this computer before (launcher_opening).
  MenuSkin skin_;
  menu::Look look_;
  std::string hint_;           // For the message bar, this frame.
  bool update_popup_ = false;  // The popup about a newer version is open.
  bool play_shown_ = false;    // The first page was shown last frame too.
  bool update_asked_ = false;  // Update now was pressed: put in place as soon as it is ready.
  Page shown_page_ = Page::Play;  // The page shown last frame.
  ImRect update_card_;            // Where the card of updates was drawn last: the popup grows from it.
  SettingsBook book_;
  std::filesystem::path rom_;
  // Typed by the player during a frame: chosen before the next.
  std::optional<std::filesystem::path> rom_asked_;
  RomCheck rom_check_;
  std::optional<ui::SaveSummary> save_;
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
  bool mod_ = false;                      // It is a mod: its code changed, or made by Silver Dusk.
  std::vector<KnownGame> games_;          // The games known, the chosen one first.
  // Their saves, as last read (by ROM): read again when the Mods page is opened.
  std::map<std::filesystem::path, std::optional<ui::SaveSummary>> game_saves_;
  bool games_read_ = false;
  // The game chosen before this one, whose save can be taken over.
  std::optional<std::uint32_t> previous_code_;
  std::string previous_name_;
  std::optional<std::uint32_t> town_source_code_;  // The code of the ROM the town builder opened.
  // The first start's choices, as the page shows them (preselected once).
  bool first_chosen_ready_ = false;
  bool first_full_screen_ = false;
  int first_quality_ = 0;  // ui::recommended::Quality.
  std::string save_result_;
  bool save_failed_ = false;
  struct BackupEntry {
    std::filesystem::path file;
    std::string when;                       // The date and time, as shown.
    std::optional<ui::SaveSummary> summary; // What it holds, where it can be read.
  };
  std::vector<BackupEntry> backups_;
  int backup_chosen_ = -1;
  bool backup_confirm_ = false;  // Restoring the chosen one is being confirmed.
  std::optional<ImRect> backups_asked_;  // The button that asked for the popup, until it is opened.
  std::filesystem::path program_;  // This program, which the library is built for.
  // The AppImage this program was started from, if it was: an update
  // replaces that file (app/self_update.h).
  std::optional<std::filesystem::path> appimage_;
  std::optional<std::filesystem::path> builder_;
  FoundTool python_;
  bool tools_checked_ = false;
  BuiltState built_state_ = BuiltState::None;
  // A mod without a game library of its own, when the release's is set up:
  // it plays with that one (release_ready_), what the mod changed
  // interpreted, once the release's code is kept (borrowed_); no setup is
  // needed for it.
  bool release_ready_ = false;
  bool borrowed_ = false;
  std::string built_detail_;
  BuiltState release_state_ = BuiltState::None;  // For a mod: the release's game library.
  // The chosen ROM's code changed since it was chosen last (remember_game).
  bool code_changed_ = false;
  // What the setup builds: the chosen ROM into library_, or, for a mod, the
  // release's (choose_build_target).
  std::filesystem::path build_rom_, build_library_;
  bool show_log_ = false;  // Details: the setup's log shown on its card.

  std::unique_ptr<Fetch> fetch_;
  std::unique_ptr<ChildProcess> build_;
  std::optional<std::filesystem::path> town_builder_;     // SilverDusk.exe, if it is next to the program.
  // Silver Dawn Story Patch, the story builder (Silver Dusk built as a
  // program of its own), in its folder of the package, if it is there.
  std::optional<std::filesystem::path> story_patch_;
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
  std::vector<ui::InstalledMod> installed_mods_;           // mods.txt.
  RomHashes rom_hashes_;                                     // SHA-1 of ROMs read in this run.
  RomSources rom_sources_;                                   // rom_sources.txt.
  // A patch or mod package that fit none of the player's ROMs: the next ROM
  // chosen with the button under it is the one it is applied to.
  std::optional<std::filesystem::path> pending_patch_;
  bool dialog_for_patch_ = false;  // The file dialog open is for pending_patch_.
  std::optional<ui::ModUpdateFound> mod_updating_;          // The update being downloaded.
  std::string mod_update_result_;
  bool mod_update_failed_ = false;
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
};

}  // namespace bd::app
