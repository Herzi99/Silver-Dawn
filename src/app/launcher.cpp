#include "app/launcher.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cinttypes>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>

#include "core/i18n.h"
#include "core/log.h"
#include "core/version.h"
#include "debug/asset_dump.h"
#include "app/vcdiff.h"
#include "core/sha256.h"
#include "game_library_host.h"
#include "nds/program.h"
#include "nds/save_backups.h"
#include "imgui.h"
#include "platform/paths.h"
#include "rom/game_id.h"
#include "rom/rom.h"
#include "ui/game_settings.h"
#include "ui/music_download.h"
#include "ui/update_check.h"

namespace bd::app {
namespace {

constexpr std::size_t kMostOutputLines = 5000;

// Good and bad news on the program's dark pages.
const ImVec4 kGood(0.55f, 0.82f, 0.45f, 1.0f);
const ImVec4 kBad(0.93f, 0.45f, 0.38f, 1.0f);

constexpr ImGuiWindowFlags kWholeWindow = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                          ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus;

}  // namespace

Launcher::Launcher(App& app) : app_(app) {
  look_ = menu::Look{&skin_, app_.renderer, &app_.gui};
  book_.set_music_folder(music_folder(app_.user_data));
  if (!app_.user_data.empty()) book_.set_screenshot_folder(ui::screenshot_folder(app_.user_data));
  book_.set_app(&app_);
  book_.set_music_pack(&music_, music_pack_link(), app_.user_data);
  if (!app_.user_data.empty()) library_ = game_library_path(app_.user_data);
  if (Result<std::filesystem::path> self = platform::executable_path(); self) program_ = self.value();
  appimage_ = platform::appimage_file();
  // Read before a ROM is chosen, which puts it first in the list.
  games_ = read_known_games(known_games_file(app_.user_data));
  rom_sources_ = read_rom_sources(rom_sources_file(app_.user_data));
  const std::string remembered = app_.settings.value(ui::key::kRom);
  if (!remembered.empty()) choose_rom(from_utf8(remembered));
  builder_ = find_builder();
  if (!program_.empty()) {
    std::error_code ec;
    // In its own folder in the package, or, as packages before had it,
    // next to the program.
    for (const std::filesystem::path& folder : {program_.parent_path() / "Silver Dusk", program_.parent_path()}) {
      for (const char* name : {"SilverDusk.exe", "silverdusk", "SilverDusk"}) {
        const std::filesystem::path candidate = folder / name;
        if (!town_builder_ && std::filesystem::is_regular_file(candidate, ec)) town_builder_ = candidate;
      }
    }
    log::info("launcher", "Silver Dusk's mod kit: " + (town_builder_ ? utf8(*town_builder_) : std::string("not next to the program")));
    // The story builder: in its own folder of the package (a package made
    // before it was part of Silver Dusk's release has none).
    for (const char* name : {"SilverDawnStoryPatch.exe", "silverdawn-storypatch"}) {
      const std::filesystem::path candidate = program_.parent_path() / "Silver Dawn Story Patch" / name;
      if (!story_patch_ && std::filesystem::is_regular_file(candidate, ec)) story_patch_ = candidate;
    }
    log::info("launcher", "Silver Dawn Story Patch: " + (story_patch_ ? utf8(*story_patch_) : std::string("not in the package")));
  }
  check_town_rom();  // The remembered ROM, now that the town builder is known.
  check_built_game();
  // The first start's page only for a computer on which no game was set up
  // before; else the launcher, which sets the game up again itself where it
  // must (looked at before the files of games no longer known go below).
  const LauncherOpening opening =
      launcher_opening({app_.translated_build, !needs_setup(), !games_.empty(), !remembered.empty(),
                        any_game_library(app_.user_data)});
  // Always the launcher (its look needs nothing of the ROM): at the very
  // first start its Play page asks for the ROM, and the game is set up on its
  // card as soon as one is chosen (build_if_needed), with the music pack.
  first_start_ = opening == LauncherOpening::FirstSetup;
  // The game set up for games no longer known (a mod changed again in
  // Silver Dusk has a new code each time), removed: tens of MB each.
  if (!games_.empty() && !app_.user_data.empty()) {
    std::vector<std::uint32_t> keep;
    for (const KnownGame& g : games_) keep.push_back(g.code_id);
    keep.push_back(code_id_);
    // The releases' own, which mods borrow, stay whatever the list holds.
    keep.push_back(kAmericanReleaseCode);
    if (const std::size_t removed = remove_stale_game_files(app_.user_data / "game", keep); removed > 0)
      log::info("launcher", "removed " + std::to_string(removed) + " files of games set up before that are no longer known");
  }
  // A newer version: asked of GitHub once a start, when the launcher first
  // shows (a test build learns the newest release, to update to it if
  // asked). curl asks in a process of its own: the launcher does not wait
  // for it, and without a network the check fails with a line in the log
  // only.
  if (app_.update.state() == UpdateCheck::State::Idle && app_.settings.toggle(ui::key::kCheckUpdates))
    app_.update.start();
  // The mods installed from packages, and, with the program's own check,
  // whether their sources have newer versions.
  if (!app_.user_data.empty()) installed_mods_ = ui::read_installed_mods(ui::installed_mods_file(app_.user_data));
  if (app_.mod_update.state() == ModUpdateCheck::State::Idle && app_.settings.toggle(ui::key::kCheckUpdates) &&
      std::any_of(installed_mods_.begin(), installed_mods_.end(), [](const ui::InstalledMod& m) { return !m.update.empty(); }))
    app_.mod_update.start(installed_mods_, app_.options.mod_test_local);
  if (const std::string& wanted = app_.options.launcher_page; !wanted.empty()) {
    page_ = wanted == "mods"       ? Page::Mods
            : wanted == "settings" ? Page::Settings
            : wanted == "help"     ? Page::Help
            : wanted == "setup"    ? Page::Setup
            : wanted == "debug"    ? Page::Debug
            : wanted == "news"     ? Page::WhatsNew
            : wanted == "first"    ? Page::FirstChoices
                                   : Page::Play;
    if (!app_.options.launcher_file.empty()) rom_asked_ = from_utf8(app_.options.launcher_file);
    // The Play page with its popup of the save's backups open.
    if (wanted == "backups") backups_asked_ = ImRect(0, 0, 1, 1);
    // For looking at it: as after an update, with this version's changes.
    if (page_ == Page::WhatsNew && !app_.whats_new.plan.show) {
      app_.whats_new.plan = whats_new_view();
      app_.whats_new.before.clear();
    }
  }
  if (opening != LauncherOpening::Launcher) check_tools();
  // A game was set up before, but this one has to be set up (again): after
  // an update that changed the builder's files, or for a mod built again
  // with changed code. It is done by itself, on the Play page's card with
  // its bar, never on the first start's page; the saves, settings and mods
  // stay as they were.
  // (Also with --launcher-page play: the first page as at any start.)
  if (opening == LauncherOpening::SetUpInLauncher &&
      (app_.options.launcher_page.empty() || app_.options.launcher_page == "play")) {
    page_ = Page::Play;
    if (rom_check_.ok && can_build()) {
      log::info("launcher", std::string("the game is set up again in the launcher: ") +
                                (built_state_ == BuiltState::OtherVersion || release_state_ == BuiltState::OtherVersion
                                     ? "the game set up before is of another version"
                                 : code_changed_ ? "the ROM's code changed since it was chosen last"
                                 : built_state_ == BuiltState::Broken ? "the game set up before cannot be used"
                                                                      : "this game is not set up yet"));
      start_build();
    } else {
      log::info("launcher", "the game is to be set up again, but cannot be now: the Play page says why");
    }
  }
  if (first_start_) log::info("launcher", "the first start: no game was set up on this computer before");
  // After an update: what is new, opened by itself the first time the
  // launcher shows in this run (after the setup, if there is one).
  // The first start's choices (a window or full screen, and the quality)
  // come first, as a card of the dressed launcher; the Play page, with its
  // ROM and the setup's card, follows them.
  open_first_choices();
  if (!first_start_ && page_ != Page::FirstChoices) open_whats_new();
}

void Launcher::open_first_choices() {
  // Also with --launcher-page play: the first page as at any start.
  const std::string& wanted = app_.options.launcher_page;
  if (app_.settings.value(ui::key::kFirstChoices) != "due" || (!wanted.empty() && wanted != "play")) return;
  log::info("launcher", "the first start: its choices are asked");
  page_ = Page::FirstChoices;
}

void Launcher::open_whats_new() {
  if (!whats_new_listed() || app_.whats_new.opened || !app_.options.launcher_page.empty()) return;
  app_.whats_new.opened = true;
  page_ = Page::WhatsNew;
  log::info("whats new", "the page is opened by itself");
}

ui::WhatsNewPlan Launcher::whats_new_view() const {
  if (app_.whats_new.plan.show) return app_.whats_new.plan;
  // This version's own changes, as a player of a version of before them
  // would be shown.
  return ui::plan_whats_new("", true, BD_VERSION, ui::embedded_release_notes());
}

bool Launcher::needs_setup() const {
  return !app_.translated_build && built_state_ != BuiltState::Ready && !release_ready_;
}

Launcher::~Launcher() {
  fetch_.reset();
  if (build_ == nullptr || !build_->running()) return;
  // The window is closing during a build: the builder is asked to stop, and
  // made to if it does not.
  log::info("builder", "stopping the build: the program is closing");
  build_->close_input();
  for (int i = 0; i < 1500 && build_->running(); ++i) {
    build_->poll([](std::string_view) {});
    SDL_Delay(10);
  }
  if (build_->running()) build_->kill();
}

void Launcher::choose_rom(const std::filesystem::path& path) {
  if (rom_check_.ok && path != rom_) {
    previous_code_ = code_id_;
    previous_name_ = utf8(rom_.filename());
  }
  save_result_.clear();
  rom_ = path;
  rom_check_ = {};
  code_changed_ = false;
  save_.reset();
  mod_ = false;
  rom_typed_ = utf8(path);
  Result<rom::Rom> rom = rom::Rom::open(path);
  if (!rom) {
    rom_check_.text = rom_check_.shown = rom.error().message;
  } else if (Status status = rom::require_dark_dawn(rom.value().header()); !status) {
    rom_check_.text = rom_check_.shown = status.error().message;
  } else {
    const rom::KnownTitle* title = rom::identify_title(rom.value().header());
    rom_check_.ok = true;
    app_.report.game_code = title->game_code;
    // A patched game (the town builder's, say) whose code is changed has a
    // game library and a save of its own (build_tools.h).
    code_id_ = kReleaseCode;
    if (Result<nds::Program> program = nds::program_from_rom(rom.value()); program)
      code_id_ = program_code_id(program.value());
    const std::string variant = code_variant(code_id_);
    game_code_ = title->game_code;
    // A mod that changes only data keeps the release's code: it is known by
    // its data (build_tools.h), and has a save of its own.
    mod_ = is_silver_dusk_rom(path) || (!variant.empty() && code_id_ != kAmericanReleaseCode) ||
           is_data_mod(rom.value().bytes(), game_code_);
    take_over_shared_save_once();
    read_save(title->game_code);
    const std::string region = rom::to_string(title->region), code(title->game_code);
    const bool moddable = title->region == rom::Region::Europe || title->game_code == "BO5E";
    const auto text = [&](auto&& say) {
      return say("Golden Sun: Dark Dawn ({0}, {1})", {say(region.c_str(), {}), code}) +
             (variant.empty() || code_id_ == kAmericanReleaseCode ? std::string()
                                                                  : say(", patched: its code is changed ({0})", {variant})) +
             (moddable ? std::string() : say(". It runs, but Silver Dusk mods need the European or American ROM", {}));
    };
    // In the log in English, on the screen in the player's language.
    rom_check_.text = text([](const char* t, std::initializer_list<std::string_view> a) { return i18n::fill(t, a); });
    rom_check_.shown = text([](const char* t, std::initializer_list<std::string_view> a) { return i18n::trf(t, a); });
  }
  if (!app_.user_data.empty()) {
    const std::filesystem::path library = game_library_build_path(app_.user_data, code_id_);
    if (library != library_) {
      library_ = library;
      check_built_game();
    }
  }
  check_town_rom();
  log::writef(rom_check_.ok ? log::Level::Info : log::Level::Warning, "launcher", "ROM %s: %s", utf8(path).c_str(),
              rom_check_.text.c_str());
  if (rom_check_.ok && app_.settings.value(ui::key::kRom) != utf8(path)) app_.set_setting(ui::key::kRom, utf8(path));
  if (rom_check_.ok) remember_game();
}

void Launcher::remember_game() {
  const KnownGame game{rom_, game_code_, code_id_, mod_};
  if (!games_.empty() && games_.front().rom == game.rom && games_.front().code_id == game.code_id &&
      games_.front().mod == game.mod)
    return;
  // The ROM changed since it was chosen last (a mod built again by Silver
  // Dusk): its save goes on with it, a copy, the one of before kept.
  const std::optional<std::uint32_t> before = code_before(games_, game);
  code_changed_ = before.has_value();
  games_ = with_known_game(games_, game);
  games_read_ = false;
  if (before) {
    log::info("launcher", utf8(rom_) + " has changed since it was chosen last: its save goes on with it");
    take_over_save(*before, utf8(rom_.filename()));
  }
  if (!write_known_games(known_games_file(app_.user_data), games_))
    log::warning("launcher", "the list of games could not be written");
}

void Launcher::take_file(const std::filesystem::path& path) {
  std::string ext = utf8(path.extension());
  for (char& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  if (ext == ".xdelta" || ext == ".vcdiff" || ext == ".delta") {
    apply_patch(path);
    return;
  }
  if (is_mod_package(path)) {
    install_package(path);
    return;
  }
  patch_result_.clear();
  pending_patch_.reset();
  choose_rom(path);
  build_if_needed();
}

void Launcher::build_if_needed() {
  // A mod plays with the release's game library: its own is set up only
  // when asked for (Translate the mod fully).
  if (app_.translated_build || !rom_check_.ok || built_state_ == BuiltState::Ready || release_ready_ || building()) return;
  if (!tools_checked_) check_tools();
  if (!can_build()) {
    // The Play page's card says what is missing, with the way to the setup's page.
    if (page_ != Page::Mods) page_ = Page::Play;
    return;
  }
  log::info("launcher", "the game of this ROM is not set up yet: setting it up");
  // The Play page shows how it goes.
  if (page_ != Page::Mods) page_ = Page::Play;
  start_build();
}

void Launcher::apply_patch(const std::filesystem::path& patch, const std::optional<std::filesystem::path>& rom) {
  patch_failed_ = true;
  pending_patch_.reset();
  const std::string file = utf8(patch.filename());
  const auto failed = [&](const char* text, std::initializer_list<std::string_view> arguments) {
    patch_result_ = i18n::trf(text, arguments);
    log::warning("launcher", i18n::fill(text, arguments));
  };
  const auto applied = [&](const std::filesystem::path& source, const std::filesystem::path& written) {
    patch_failed_ = false;
    remember_source(written, source);
    choose_rom(written);
    build_if_needed();
  };
  std::filesystem::path written;
  std::string error;
  // A ROM the player chose for this patch: applied to it, or why not.
  if (rom) {
    if (!write_patched_rom(*rom, patch, written, error)) {
      failed("The patch {0} could not be applied: {1}.", {file, error});
      pending_patch_ = patch;
      return;
    }
    constexpr const char* kApplied = "The patch {0} is applied: {1}.";
    patch_result_ = i18n::trf(kApplied, {file, utf8(written.filename())});
    log::info("launcher", i18n::fill(kApplied, {file, utf8(written.filename())}));
    applied(*rom, written);
    return;
  }
  // The chosen ROM first, as the player meant it.
  bool tried = false;
  if (rom_check_.ok && patch_base_problem(game_code_, code_id_).empty()) {
    tried = true;
    if (write_patched_rom(rom_, patch, written, error)) {
      constexpr const char* kApplied = "The patch {0} is applied: {1}.";
      patch_result_ = i18n::trf(kApplied, {file, utf8(written.filename())});
      log::info("launcher", i18n::fill(kApplied, {file, utf8(written.filename())}));
      applied(rom_, written);
      return;
    }
    log::info("launcher", "the patch " + file + " does not fit the chosen ROM (" + error +
                              "): looking for the ROM it was made from");
  }
  // It fits only the ROM it was made from: one of the player's others,
  // often the unchanged ROM next to a mod's.
  std::vector<std::uint8_t> delta, patched;
  {
    std::ifstream in(patch, std::ios::binary);
    delta.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  }
  const std::vector<std::filesystem::path> candidates = rom_candidates(patch.parent_path(), tried ? rom_ : std::filesystem::path());
  log::info("launcher", "the patch " + file + " is tried on " + std::to_string(candidates.size()) + " other ROMs");
  if (const std::optional<std::filesystem::path> source = rom_for_vcdiff(candidates, delta, patched)) {
    if (!write_patched_rom_bytes(*source, patch, patched, written, error)) {
      failed("The patch {0} could not be applied: {1}.", {file, error});
      return;
    }
    constexpr const char* kFound = "The patch {0} was not made from the ROM set up but from {1}, found among your "
                                   "ROMs: the mod is made from it, and it stays unchanged: {2}.";
    patch_result_ = i18n::trf(kFound, {file, utf8(source->filename()), utf8(written.filename())});
    log::info("launcher", i18n::fill(kFound, {file, utf8(source->filename()), utf8(written.filename())}) + " (" +
                              utf8(*source) + ")");
    applied(*source, written);
    return;
  }
  // None fits: what it needs, in words, and a button to choose that ROM.
  const std::string named = release_named_by(patch);
  std::string text = named.empty()
                         ? i18n::trf("The patch {0} fits none of your ROMs: it needs the ROM it was made from, "
                                     "unchanged or changed as it was then.",
                                     {file})
                         : i18n::trf("The patch {0} fits none of your ROMs: it needs the ROM it was made from, most "
                                     "likely {1}.",
                                     {file, unchanged_rom_text(named)});
  std::string log_text = named.empty() ? i18n::fill("The patch {0} fits none of your ROMs: it needs the ROM it was "
                                                    "made from, unchanged or changed as it was then.",
                                                    {file})
                                       : i18n::fill("The patch {0} fits none of your ROMs: it needs the ROM it was "
                                                    "made from, most likely {1}.",
                                                    {file, "the unchanged " + named + " ROM"});
  if (const std::string chosen = chosen_rom_text(named); !chosen.empty()) text += " " + chosen;
  text += " ";
  text += i18n::tr("Choose that ROM with the button below; it stays unchanged.");
  patch_result_ = text;
  log::warning("launcher", log_text + " (tried " + std::to_string(candidates.size() + (tried ? 1 : 0)) + " ROMs)");
  pending_patch_ = patch;
}

std::vector<std::filesystem::path> Launcher::rom_candidates(const std::filesystem::path& patch_folder,
                                                            const std::filesystem::path& except) {
  std::vector<std::filesystem::path> first;
  if (rom_check_.ok) {
    if (const std::optional<std::filesystem::path> source = source_of(rom_sources_, rom_)) first.push_back(*source);
    first.push_back(rom_);
  }
  // The ROMs mods were made from before, and the unchanged ROMs known:
  // most patches are made from one of them.
  for (const auto& [patched, source] : rom_sources_) first.push_back(source);
  for (const KnownGame& game : games_)
    if (game.code_id == kReleaseCode || game.code_id == kAmericanReleaseCode) first.push_back(game.rom);
  for (const KnownGame& game : games_) first.push_back(game.rom);
  std::vector<std::filesystem::path> folders;
  if (!rom_.empty()) folders.push_back(rom_.parent_path());
  folders.push_back(patch_folder);
  return patch_rom_candidates(first, folders, except);
}

void Launcher::remember_source(const std::filesystem::path& patched, const std::filesystem::path& source) {
  if (patched == source) return;
  rom_sources_ = with_rom_source(rom_sources_, patched, source);
  if (!app_.user_data.empty() && !write_rom_sources(rom_sources_file(app_.user_data), rom_sources_))
    log::warning("launcher", "the list of the ROMs mods were made from could not be written");
}

bool Launcher::chosen_rom_changed() {
  if (!rom_check_.ok) return false;
  if (mod_ || (code_id_ != kReleaseCode && code_id_ != kAmericanReleaseCode)) return true;
  return ui::release_of_clean_sha1(rom_hashes_.sha1(rom_)).empty();
}

std::string Launcher::unchanged_rom_text(std::string_view release) {
  return release == "US" ? i18n::tr("the unchanged American ROM (BO5E)") : i18n::tr("the unchanged European ROM (BO5P)");
}

std::string Launcher::chosen_rom_text(std::string_view needed_release) {
  if (!rom_check_.ok) return {};
  const std::string name = utf8(rom_.filename());
  const std::string release = ui::release_of_game(game_code_);
  if (!needed_release.empty() && release != needed_release)
    return release == "US" ? i18n::trf("The ROM set up ({0}) is the American release (BO5E).", {name})
                           : i18n::trf("The ROM set up ({0}) is the European release (BO5P).", {name});
  if (chosen_rom_changed()) return i18n::trf("The ROM set up ({0}) is already changed: it is a mod's ROM.", {name});
  return {};
}

void Launcher::draw_patch_rom_button() {
  if (!pending_patch_) return;
  ImGui::BeginDisabled(dialog_open() || building() || rebuilding());
  if (button("Choose the ROM for this patch...")) {
    dialog_for_patch_ = true;
    choose_file(false);
  }
  explain("Choose the ROM the patch was made from: the mod is made from it, and it stays unchanged.");
  ImGui::EndDisabled();
}

std::optional<std::filesystem::path> Launcher::clean_rom_of(const std::string& release) {
  if (release != "EU" && release != "US") return std::nullopt;
  const std::string_view sha1 = release == "US" ? ui::kCleanAmericaSha1 : ui::kCleanEuropeSha1;
  return rom_with_sha1(rom_candidates({}, {}), sha1, release == "US" ? "BO5E" : "BO5P", rom_hashes_);
}

void Launcher::install_package(const std::filesystem::path& path, const std::optional<std::filesystem::path>& rom) {
  patch_failed_ = true;
  pending_patch_.reset();
  const std::string file = utf8(path.filename());
  const auto failed = [&](const char* text, std::initializer_list<std::string_view> arguments) {
    patch_result_ = i18n::trf(text, arguments);
    log::warning("launcher", i18n::fill(text, arguments));
  };
  ModPackage package;
  std::string error;
  if (!read_mod_package(path, package, error)) {
    failed("The mod package {0} cannot be used: {1}.", {file, error});
    return;
  }
  const ui::ModManifest& mod = package.manifest;
  // The player's release: that of the chosen ROM, else of a game known.
  std::string release = rom_check_.ok ? ui::release_of_game(game_code_) : std::string();
  for (const KnownGame& game : games_)
    if (release.empty()) release = ui::release_of_game(game.game_code);
  const ui::ModPatch* patch = nullptr;
  std::optional<std::filesystem::path> clean;
  if (rom) {
    // The ROM the player chose for it: the patch of its release, if it is
    // the ROM that patch is made from.
    const std::string chosen_release = ui::release_of_game(dark_dawn_rom_code(*rom));
    patch = ui::patch_for_release(mod, chosen_release);
    if (patch == nullptr) {
      failed("The mod {0} has no patch for your ROM ({1}): it was made for {2} only.",
             {mod.name, chosen_release.empty() ? utf8(rom->filename()) : chosen_release, ui::releases_text(mod)});
      pending_patch_ = path;
      return;
    }
    if (rom_hashes_.sha1(*rom) != patch->source) {
      constexpr const char* kText = "{0} is not the ROM the mod {1} is made from: it needs {2}.";
      patch_result_ = i18n::trf(kText, {utf8(rom->filename()), mod.name, unchanged_rom_text(patch->release)});
      log::warning("launcher", i18n::fill(kText, {utf8(rom->filename()), mod.name, "the unchanged " + patch->release + " ROM"}));
      pending_patch_ = path;
      return;
    }
    clean = rom;
  } else {
    // The patch of the player's release first, then the others the mod
    // has: each from the ROM its manifest names (its SHA-1), looked for
    // among the player's ROMs.
    std::vector<const ui::ModPatch*> order;
    if (const ui::ModPatch* mine = ui::patch_for_release(mod, release)) order.push_back(mine);
    for (const ui::ModPatch& p : mod.patches)
      if (std::find(order.begin(), order.end(), &p) == order.end()) order.push_back(&p);
    const std::vector<std::filesystem::path> candidates = rom_candidates(path.parent_path(), {});
    for (const ui::ModPatch* p : order) {
      if ((clean = rom_with_sha1(candidates, p->source, p->game, rom_hashes_))) {
        patch = p;
        break;
      }
    }
    if (!clean) {
      const ui::ModPatch* mine = ui::patch_for_release(mod, release);
      const ui::ModPatch* needed = mine != nullptr ? mine : mod.patches.empty() ? nullptr : &mod.patches.front();
      if (needed == nullptr) {
        failed("The mod {0} has no patch for your ROM ({1}): it was made for {2} only.",
               {mod.name, release, ui::releases_text(mod)});
        return;
      }
      std::string text, log_text;
      if (mine != nullptr || release.empty()) {
        constexpr const char* kText = "The mod {0} is made from {1}, and none of your ROMs is that one.";
        text = i18n::trf(kText, {mod.name, unchanged_rom_text(needed->release)});
        log_text = i18n::fill(kText, {mod.name, "the unchanged " + needed->release + " ROM"});
      } else {
        constexpr const char* kText = "The mod {0} has a patch for {1} only: it needs {2}.";
        text = i18n::trf(kText, {mod.name, ui::releases_text(mod), unchanged_rom_text(needed->release)});
        log_text = i18n::fill(kText, {mod.name, ui::releases_text(mod), "the unchanged " + needed->release + " ROM"});
      }
      if (const std::string chosen = chosen_rom_text(needed->release); !chosen.empty()) text += " " + chosen;
      text += " ";
      text += i18n::tr("Choose that ROM with the button below; it stays unchanged.");
      patch_result_ = text;
      log::warning("launcher", log_text);
      pending_patch_ = path;
      return;
    }
  }
  const auto bytes = package.files.find(patch->file);
  if (bytes == package.files.end()) {
    failed("The package of {0} lacks its patch for your ROM ({1}).", {mod.name, patch->file});
    return;
  }
  // Next to the unchanged ROM, named after the patch; a ROM of that name
  // that is not this mod's (another mod's, or one built in Silver Dusk) is
  // left as it is, the mod's written beside it.
  std::filesystem::path out = mod_rom_path(*clean, *patch);
  {
    const auto ours = [&](const std::filesystem::path& p) {
      for (const ui::InstalledMod& m : installed_mods_)
        if (m.id == mod.id && m.rom == p) return true;
      return false;
    };
    std::error_code ec;
    const std::filesystem::path first = out;
    for (int n = 2; n < 100 && std::filesystem::exists(out, ec) && !ours(out) && rom_hashes_.sha1(out) != patch->target; ++n)
      out = first.parent_path() / from_utf8(utf8(first.stem()) + " (" + std::to_string(n) + ").nds");
  }
  if (!install_mod_patch(*clean, *patch, bytes->second, out, error)) {
    failed("The mod {0} could not be installed: {1}.", {mod.name, error});
    return;
  }
  patch_failed_ = false;
  remember_source(out, *clean);
  const bool elsewhere = !rom_check_.ok || *clean != rom_;
  if (elsewhere && !rom) {
    constexpr const char* kFound = "The mod {0} {1} is installed, made from {2}, found among your ROMs (it stays "
                                   "unchanged): {3}.";
    patch_result_ = i18n::trf(kFound, {mod.name, mod.version, utf8(clean->filename()), utf8(out.filename())});
    log::info("launcher", i18n::fill(kFound, {mod.name, mod.version, utf8(clean->filename()), utf8(out.filename())}) +
                              " (" + utf8(*clean) + ")");
  } else {
    constexpr const char* kInstalled = "The mod {0} {1} is installed for your ROM ({2}): {3}.";
    patch_result_ = i18n::trf(kInstalled, {mod.name, mod.version, patch->release, utf8(out.filename())});
    log::info("launcher", i18n::fill(kInstalled, {mod.name, mod.version, patch->release, utf8(out.filename())}));
  }
  installed_mod(ui::InstalledMod{mod.id, mod.version, patch->release, mod.update, mod.name, out, mod.kind});
  if (mod.kind == "story") page_ = Page::Mods;  // Where it offers to go on from the original's save.
}

void Launcher::installed_mod(const ui::InstalledMod& mod) {
  installed_mods_ = ui::with_installed_mod(installed_mods_, mod);
  if (!app_.user_data.empty() && !ui::write_installed_mods(ui::installed_mods_file(app_.user_data), installed_mods_))
    log::warning("launcher", "the list of installed mods could not be written");
  choose_rom(mod.rom);
  build_if_needed();
}

void Launcher::start_mod_update(const ui::ModUpdateFound& found) {
  if (app_.mod_download.busy() || app_.user_data.empty()) return;
  const ui::ModPatch* patch = ui::patch_for_release(found.manifest, found.installed.release);
  if (patch == nullptr) return;
  mod_updating_ = found;
  mod_update_result_.clear();
  const std::filesystem::path file =
      app_.user_data / "mods" / "download" / std::filesystem::path(std::u8string(patch->file.begin(), patch->file.end()));
  if (!app_.mod_download.start(found.patch_url, file, app_.options.mod_test_local)) {
    constexpr const char* kText = "The update of {0} failed: {1}.";
    mod_update_failed_ = true;
    mod_update_result_ = i18n::trf(kText, {found.installed.name, app_.mod_download.error()});
    log::warning("update", i18n::fill(kText, {found.installed.name, app_.mod_download.error()}));
    mod_updating_.reset();
  }
}

void Launcher::poll_mod_update() {
  if (!mod_updating_ || app_.mod_download.busy()) return;
  const ModDownload::State state = app_.mod_download.state();
  if (state != ModDownload::State::Done && state != ModDownload::State::Failed) return;
  const ui::ModUpdateFound found = *mod_updating_;
  mod_updating_.reset();
  const std::filesystem::path file = app_.mod_download.file();
  const auto give_up = [&](const std::string& why) {
    constexpr const char* kText = "The update of {0} failed: {1}.";
    mod_update_failed_ = true;
    mod_update_result_ = i18n::trf(kText, {found.installed.name, why});
    log::warning("update", i18n::fill(kText, {found.installed.name, why}));
    std::error_code ec;
    std::filesystem::remove(file, ec);
  };
  if (state == ModDownload::State::Failed) {
    give_up(app_.mod_download.error());
    return;
  }
  // GitHub's digest of the asset, where it gives one; the manifest's SHA-1
  // is checked as the patch is applied.
  if (!found.patch_sha256.empty() && sha256_of_file(file).value_or(std::string()) != found.patch_sha256) {
    give_up("the download is not the file GitHub lists");
    return;
  }
  std::vector<std::uint8_t> bytes;
  {
    std::ifstream in(file, std::ios::binary);
    bytes.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  }
  const ui::ModPatch* patch = ui::patch_for_release(found.manifest, found.installed.release);
  const std::optional<std::filesystem::path> clean = clean_rom_of(found.installed.release);
  if (patch == nullptr || !clean) {
    give_up("your unchanged ROM (" + found.installed.release + ") is not among your games");
    return;
  }
  // The mod's save as it is, kept aside first (saves/before-<id>-<version>/).
  for (const KnownGame& game : games_) {
    if (game.rom != found.installed.rom) continue;
    std::string error;
    const std::size_t copied = back_up_mod_save(app_.user_data, game_save_file_name(game.game_code, game.code_id, game.mod, game.rom),
                                                found.installed.id, found.installed.version, error);
    log::info("update", std::to_string(copied) + " save files of " + found.installed.name + " backed up" +
                            (error.empty() ? "" : ": " + error));
  }
  std::string error;
  if (!install_mod_patch(*clean, *patch, bytes, found.installed.rom, error)) {
    give_up(error);
    return;
  }
  std::error_code ec;
  std::filesystem::remove(file, ec);
  ui::InstalledMod mod = found.installed;
  mod.version = found.manifest.version;
  mod.name = found.manifest.name;
  if (!found.manifest.update.empty()) mod.update = found.manifest.update;
  mod.kind = found.manifest.kind;
  app_.mod_update.forget(mod.id, mod.release);
  constexpr const char* kUpdated = "{0} is updated to {1}; its save goes on with it, a copy of it is kept.";
  mod_update_failed_ = false;
  mod_update_result_ = i18n::trf(kUpdated, {mod.name, mod.version});
  log::info("update", i18n::fill(kUpdated, {mod.name, mod.version}));
  installed_mod(mod);
}

std::filesystem::path Launcher::save_path(std::uint32_t code_id) const {
  if (app_.user_data.empty() || game_code_.empty()) return {};
  // The chosen game's own: a mod with the release's code has one of its own.
  if (code_id == code_id_) return app_.user_data / "saves" / game_save_file_name(game_code_, code_id_, mod_, rom_);
  // This ROM's of before, when it was a mod of the release's code (built
  // again since with changed code): its own save, not the original's.
  if (mod_ && code_id == release_code_of(game_code_)) {
    const std::filesystem::path own = app_.user_data / "saves" / game_save_file_name(game_code_, code_id, true, rom_);
    std::error_code ec;
    if (std::filesystem::is_regular_file(own, ec)) return own;
  }
  return app_.user_data / "saves" / save_file_name(game_code_, code_id);
}

void Launcher::take_over_shared_save_once() {
  if (app_.user_data.empty() || !has_mod_save(game_code_, code_id_, mod_)) return;
  std::string error;
  const bool copied = take_over_shared_save(app_.user_data / "saves", game_code_, code_id_, mod_, rom_, error);
  if (copied)
    log::info("launcher", "the mod " + utf8(rom_.filename()) + " has a save of its own from now on, " +
                              game_save_file_name(game_code_, code_id_, mod_, rom_) + ": a copy of the one it shared with the "
                              "original, which is left as it is");
  if (!error.empty()) log::warning("launcher", "the mod's own save could not be made from the shared one: " + error);
}

bool Launcher::take_over_save(std::uint32_t from_code, const std::string& from_name) {
  const std::filesystem::path from = save_path(from_code), to = save_path(code_id_);
  std::string error;
  if (!take_over_save_file(from, to, error)) {
    if (!error.empty()) {
      constexpr const char* kText = "The save of {0} could not be taken over: {1}.";
      save_failed_ = true;
      save_result_ = i18n::trf(kText, {from_name, error});
      log::warning("launcher", i18n::fill(kText, {from_name, error}));
    }
    return false;
  }
  constexpr const char* kTaken = "The save of {0} is taken over; that game keeps its own as it was.";
  save_failed_ = false;
  save_result_ = i18n::trf(kTaken, {from_name});
  log::info("launcher", i18n::fill(kTaken, {from_name}) + " (" + utf8(from) + " to " + utf8(to) + ")");
  read_save(game_code_);
  return true;
}

void Launcher::read_save(std::string_view game_code) {
  save_.reset();
  if (app_.user_data.empty()) return;
  // Where the game's save is kept between runs (as main.cpp keeps it).
  const std::filesystem::path file = app_.user_data / "saves" / game_save_file_name(game_code, code_id_, mod_, rom_);
  std::ifstream in(file, std::ios::binary);
  if (!in) return;
  const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  save_ = ui::read_save_summary(bytes);
  log::info("launcher", save_ ? "the save: " + save_->name + ", level " + std::to_string(save_->level) + ", " +
                                    ui::play_time(save_->frames_played) + " played"
                              : "the save file holds no saved game yet");
}

void Launcher::check_tools() {
  python_ = find_python();
  builder_ = find_builder();
  tools_checked_ = true;
  log::info("builder", "builder files: " + (builder_ ? utf8(*builder_) : std::string("not found")));
  log::info("builder", python_.found ? "Python " + python_.version + " (" + python_.command[0] + ")" : python_.problem);
}

void Launcher::check_built_game() {
  built_state_ = BuiltState::None;
  built_detail_.clear();
  // A mod's own library and the release's are both looked at anew: a mod
  // without a library of its own (one built again with changed code has
  // none yet) plays with the release's, with no setup of its own.
  release_ready_ = borrowed_ = false;
  release_state_ = BuiltState::None;
  if (app_.translated_build || library_.empty()) return;
  std::error_code ec;
  if (std::filesystem::is_regular_file(library_, ec)) {
    // Loaded to be checked, and let go again: it is loaded for good when the
    // game is played, and must not be held while the builder replaces it.
    runtime::GameLibrary library;
    if (library.open(library_, BD_GAME_KEY)) {
      built_state_ = BuiltState::Ready;
      built_detail_ = std::string("built for ") + library.built_for();
    } else {
      built_detail_ = library.error();
      built_state_ = built_detail_.find("was built for") != std::string::npos ? BuiltState::OtherVersion
                                                                            : BuiltState::Broken;
    }
    log::info("launcher", "game library " + utf8(library_) + ": " +
                              (built_state_ == BuiltState::Ready ? "ready, " : "not usable: ") + built_detail_);
  }
  if (built_state_ == BuiltState::Ready || !rom_check_.ok || code_id_ == release_code_of(game_code_) ||
      release_code_of(game_code_) == 0 ||
      app_.user_data.empty())
    return;
  const std::filesystem::path release = release_library_path(app_.user_data, game_code_);
  if (!std::filesystem::is_regular_file(release, ec)) return;
  runtime::GameLibrary release_library;
  if (!release_library.open(release, BD_GAME_KEY)) {
    release_state_ = std::string(release_library.error()).find("was built for") != std::string::npos
                         ? BuiltState::OtherVersion
                         : BuiltState::Broken;
    log::info("launcher", "the release's game library is not usable: " + std::string(release_library.error()));
    return;
  }
  release_state_ = BuiltState::Ready;
  release_ready_ = true;
  if (!std::filesystem::is_regular_file(release_code_path(app_.user_data, game_code_), ec)) keep_release_code();
  borrowed_ = std::filesystem::is_regular_file(release_code_path(app_.user_data, game_code_), ec);
  log::info("launcher", borrowed_ ? "the mod plays with the release's game library, what it changed interpreted"
                                  : "the mod plays with the release's game library once the original has been played");
}

void Launcher::keep_release_code() {
  for (const KnownGame& game : games_) {
    std::error_code ec;
    if (game.game_code != game_code_ || game.code_id != release_code_of(game.game_code) ||
        !std::filesystem::is_regular_file(game.rom, ec))
      continue;
    Result<rom::Rom> rom = rom::Rom::open(game.rom);
    if (!rom) continue;
    Result<nds::Program> program = nds::program_from_rom(rom.value());
    if (!program || program_code_id(program.value()) != release_code_of(game.game_code)) continue;
    if (save_program_code(release_code_path(app_.user_data, game.game_code), program.value())) {
      log::info("launcher", "the release's code is kept for mods, from " + utf8(game.rom));
      return;
    }
  }
}

void Launcher::begin_build_output() {
  output_.clear();
  progress_ = ui::BuildProgress();
  build_result_.clear();
  build_failed_ = false;
  stopping_ = false;
  build_started_at_ = SDL_GetTicks();
}

void Launcher::add_output(std::string_view text) {
  output_.emplace_back(text);
  if (output_.size() > kMostOutputLines) output_.pop_front();
  scroll_to_end_ = true;
}

bool Launcher::setup_wanted() const {
  // Not where the player switched the built game off (Settings, Advanced,
  // Play the built game), nor without a folder to set it up in.
  return !app_.translated_build && rom_check_.ok && built_state_ != BuiltState::Ready && !release_ready_ &&
         !library_.empty() && !app_.options.interpret_only && app_.settings.toggle(ui::key::kPlayBuilt);
}

void Launcher::choose_build_target(bool own) {
  build_rom_ = rom_;
  build_library_ = library_;
  const std::uint32_t release = release_code_of(game_code_);
  // A mod without a library of its own, whose release's library is there
  // but of before: the release's is set up again, from the player's
  // unchanged ROM among the games known, and the mod borrows it as before.
  if (own || release == 0 || code_id_ == release || built_state_ != BuiltState::None ||
      (release_state_ != BuiltState::OtherVersion && release_state_ != BuiltState::Broken) || app_.user_data.empty())
    return;
  for (const KnownGame& game : games_) {
    std::error_code ec;
    if (game.game_code != game_code_ || game.code_id != release || !std::filesystem::is_regular_file(game.rom, ec)) continue;
    build_rom_ = game.rom;
    build_library_ = release_library_path(app_.user_data, game_code_);
    log::info("launcher", "the mod borrows the release's game library: that one is set up again, from " + utf8(game.rom));
    return;
  }
}

void Launcher::start_build(bool own) {
  if (building()) return;
  choose_build_target(own);
  show_log_ = false;
  begin_build_output();
  if (first_start_ && music_with_build_ && !music_.busy() && ui::download_url(music_pack_link()) &&
      ui::music_files(music_folder(app_.user_data)) == 0) {
    add_output("Downloading the music pack too, into the music folder.");
    start_music_download();
  }
  if (python_.found) {
    start_builder(python_.command);
    return;
  }
  start_python_fetch();
}

void Launcher::start_python_fetch() {
  // No Python here: one is fetched for the builds, once, and kept in the
  // tools folder for the next ones.
  const std::optional<Download> download = python_download();
  if (!download) {
    finish_build(false, "{0}: install Python 3.10 or later", {python_.problem});
    return;
  }
  fetch_ = std::make_unique<Fetch>();
  std::string error;
  if (!fetch_->start(*download, error, tools_folder(app_.user_data))) {
    fetch_.reset();
    finish_build(false, "{0} could not be fetched: {1}", {download->what, error});
    return;
  }
  if (fetch_->was_kept())
    add_output(download->what + ": kept from an earlier build, nothing downloaded: " + utf8(fetch_->program()));
  else
    add_output("Getting " + download->what + " for the builds, once (" + std::to_string(download->size / (1024 * 1024)) +
               " MB), from " + download->url);
}

void Launcher::add_tools_folder(std::vector<std::string>& args) const {
  // The compiler is kept there between builds: downloaded once.
  if (const std::filesystem::path tools = tools_folder(app_.user_data); !tools.empty()) {
    args.push_back("--tools-dir");
    args.push_back(utf8(tools));
  }
}

void Launcher::start_builder(const std::vector<std::string>& python) {
  std::vector<std::string> args = python;
  args.push_back(utf8(*builder_ / "tools" / "gamebuilder" / "build_game.py"));
  args.push_back(utf8(build_rom_.empty() ? rom_ : build_rom_));
  args.push_back("--program");
  args.push_back(utf8(program_));
  args.push_back("--out");
  args.push_back(utf8(build_library_.empty() ? library_ : build_library_));
  args.push_back("--stop-on-stdin-eof");
  const long long jobs = app_.settings.number(ui::key::kBuildJobs);
  if (jobs > 0) {
    args.push_back("--jobs");
    args.push_back(std::to_string(jobs));
  }
  if (const std::string compiler = app_.settings.value(ui::key::kBuildCompiler); !compiler.empty()) {
    args.push_back("--compiler");
    args.push_back(compiler);
  }
  add_tools_folder(args);
  std::string line;
  for (const std::string& a : args) line += (line.empty() ? "" : " ") + a;
  log::info("builder", "starting: " + line);
  build_ = std::make_unique<ChildProcess>();
  std::string error;
  if (!build_->start(args, true, error)) {
    build_.reset();
    finish_build(false, "The builder could not be started: {0}", {error});
  }
}

void Launcher::stop_build() {
  if (!building() || stopping_) return;
  log::info("builder", "stopping the build, as asked");
  stopping_ = true;
  stop_asked_at_ = SDL_GetTicks();
  if (fetch_ != nullptr) fetch_->stop();
  if (build_ != nullptr) build_->close_input();
}

void Launcher::finish_build(bool ok, const char* result, std::initializer_list<std::string_view> arguments) {
  const std::uint64_t seconds = (SDL_GetTicks() - build_started_at_) / 1000;
  char took[64];
  std::snprintf(took, sizeof took, " (%" PRIu64 " min %" PRIu64 " s)", seconds / 60, seconds % 60);
  build_failed_ = !ok;
  if (result == nullptr) {
    build_result_ = i18n::trf("The game was set up{0}.", {took});
    log::info("builder", i18n::fill("The game was set up{0}.", {took}));
  } else {
    build_result_ = i18n::trf(result, arguments);
    (build_failed_ ? log::warning : log::info)("builder", i18n::fill(result, arguments));
  }
  build_.reset();
  // Python fetched for the builds stays kept in the tools folder; only a
  // half-fetched one goes with the fetch.
  fetch_.reset();
  stopping_ = false;
  check_built_game();
}

void Launcher::poll_build() {
  if (fetch_ != nullptr && build_ == nullptr) {
    fetch_->poll([&](std::string_view text) { add_output(text); });
    if (fetch_->state() == Fetch::State::Done) {
      start_builder({utf8(fetch_->program())});
    } else if (fetch_->state() == Fetch::State::Failed) {
      if (stopping_) {
        finish_build(false, "The setup was stopped.");
      } else {
        finish_build(false, "Python could not be fetched: {0}", {fetch_->error()});
      }
    }
    return;
  }
  if (build_ == nullptr) return;
  build_->poll([&](std::string_view text) {
    progress_.take_line(text);
    if (text.rfind("== ", 0) == 0 || text.rfind("error: ", 0) == 0 || text.rfind("The game: ", 0) == 0)
      log::info("builder", std::string(text));
    add_output(text);
  });
  if (stopping_ && build_->running() && SDL_GetTicks() - stop_asked_at_ > 20000) {
    log::warning("builder", "the builder did not stop when asked: it is ended");
    build_->kill();
  }
  if (!build_->ended()) return;
  const bool ok = (!ChildProcess::kExitCodeKnown || build_->exit_code() == 0) && !progress_.game().empty();
  if (stopping_) {
    finish_build(false, "The setup was stopped.");
  } else if (ok) {
    finish_build(true, nullptr);
  } else {
    const std::uint64_t seconds = (SDL_GetTicks() - build_started_at_) / 1000;
    char took[64];
    std::snprintf(took, sizeof took, " (%" PRIu64 " min %" PRIu64 " s)", seconds / 60, seconds % 60);
    const std::string why =
        progress_.error().empty() ? "exit status " + std::to_string(build_->exit_code()) : progress_.error();
    finish_build(false, "The setup failed{0}: {1}.", {took, why});
  }
}

void Launcher::play(LauncherChoice& choice) {
  choice.kind = LauncherChoice::Play;
  choice.rom = rom_;
}

LauncherChoice Launcher::run() {
  LauncherChoice choice;
  SDL_SetWindowTitle(app_.window, (std::string("Silver Dawn ") + BD_VERSION).c_str());
  const bool vsync = SDL_SetRenderVSync(app_.renderer, 1);
  log::info("launcher", "shown");
  bool done = false;
  std::uint64_t frame = 0;
  while (!done) {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
      app_.gui.process_event(event);
      // A ROM dropped on the window is chosen as if picked in the dialog.
      if (event.type == SDL_EVENT_DROP_FILE && event.drop.data != nullptr && !building())
        rom_asked_ = from_utf8(event.drop.data);
      if (event.type == SDL_EVENT_QUIT) {
        log::info("window", "closed");
        choice.kind = LauncherChoice::Quit;
        done = true;
      }
    }
    std::optional<std::string> chosen;
    std::string dialog_error;
    {
      std::lock_guard lock(dialog_->mutex);
      chosen.swap(dialog_->path);
      dialog_error.swap(dialog_->error);
    }
    if (chosen) {
      // The ROM chosen for a patch that fit none of the player's ROMs.
      if (dialog_for_patch_ && pending_patch_) {
        const std::filesystem::path patch = *pending_patch_;
        if (is_mod_package(patch)) install_package(patch, from_utf8(*chosen));
        else apply_patch(patch, from_utf8(*chosen));
      } else {
        take_file(from_utf8(*chosen));
      }
    }
    if (!dialog_open()) dialog_for_patch_ = false;
    if (!dialog_error.empty()) log::warning("launcher", "the file dialog: " + dialog_error);
    if (rom_asked_) {
      const std::filesystem::path asked = *rom_asked_;
      rom_asked_.reset();
      take_file(asked);
    }
    poll_build();
    poll_town_builder();
    poll_rebuild();
    app_.update.poll();
    app_.self_update.poll();
    app_.mod_update.poll();
    app_.mod_download.poll();
    poll_mod_update();
    music_.poll();
    // A newer version: downloaded by itself when the player wants that
    // (once a run), and, once it is ready, put in place and started, when
    // asked or, by itself, while the first page (or the setup's, with a ROM
    // not set up yet, of whatever release) is shown and nothing runs.
    if (update_found() && can_update() && app_.self_update.state() == SelfUpdate::State::Idle &&
        app_.settings.toggle(ui::key::kAutoUpdate) &&
        !ui::skipped(app_.update.result().latest, app_.settings.value(ui::key::kSkippedVersion))) {
      log::info("update", "updating by itself to " + app_.update.result().latest.tag);
      app_.self_update.start(app_.update.result().latest, program_, appimage_);
    }
    if (app_.self_update.state() == SelfUpdate::State::Ready &&
        (update_asked_ || (page_ == Page::Play && !building() && !rebuilding() && !update_popup_)) &&
        !building() && !(town_process_ && town_process_->running())) {
      // The saves as they are, kept aside first (saves/update-from-<this version>/).
      std::string error;
      const std::size_t copied = back_up_saves(app_.user_data, BD_VERSION, error);
      log::info("update", std::to_string(copied) + " saves backed up before the update" + (error.empty() ? "" : ": " + error));
      if (app_.self_update.install_and_start()) {
        log::info("launcher", "closed for the new version");
        choice.kind = LauncherChoice::Quit;
        done = true;
      }
      update_asked_ = false;
    }
    if (done) break;
    app_.gui.set_game_look(look() != nullptr);
    book_.set_look(look());
    SDL_SetRenderDrawColor(app_.renderer, 0, 0, 0, 255);
    SDL_RenderClear(app_.renderer);
    app_.gui.begin_frame();
    draw(choice, done);
    app_.gui.end_frame();
    // --frames, without a ROM: the launcher ends after so many, its last
    // picture written to --capture.
    if (app_.options.frames > 0 && ++frame >= app_.options.frames) {
      if (!app_.options.capture.empty()) {
        if (SDL_Surface* surface = SDL_RenderReadPixels(app_.renderer, nullptr)) {
          if (!SDL_SaveBMP(surface, app_.options.capture.c_str()))
            log::warning("launcher", std::string("cannot write the capture: ") + SDL_GetError());
          SDL_DestroySurface(surface);
        }
      }
      choice.kind = LauncherChoice::Quit;
      done = true;
    }
    SDL_RenderPresent(app_.renderer);
    if (!vsync) SDL_Delay(15);
  }
  // The game's screens are in the program's own look.
  book_.set_look(nullptr);
  app_.gui.set_game_look(false);
  return choice;
}

void Launcher::draw(LauncherChoice& choice, bool& done) {
  hint_.clear();
  // Escape goes between the first page and the others, unless the settings
  // wait for a key to bind.
  // A controller's Start (Menu, Options, +) as Escape.
  if ((ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadStart, false)) &&
      !ImGui::GetIO().WantTextInput && !book_.waiting_for_input() && !update_popup_)
    page_ = page_ == Page::Play ? Page::Settings : Page::Play;
  // A page just opened: what it shows is looked at again.
  if (page_ != shown_page_) {
    shown_page_ = page_;
    if (page_ == Page::Mods) games_read_ = false;
    if ((page_ == Page::Setup || page_ == Page::Mods) && !tools_checked_) check_tools();
  }
  draw_dressed(choice, done);
}

void Launcher::draw_dressed(LauncherChoice& choice, bool& done) {
  namespace colour = menu::colour;
  const ImGuiViewport* view = ImGui::GetMainViewport();
  const float em = ImGui::GetFontSize();
  const ImVec2 top = view->Pos, bottom(view->Pos.x + view->Size.x, view->Pos.y + view->Size.y);
  // The planks behind everything, and the column of pages in darker wood
  // with a gold edge.
  ImDrawList* back = ImGui::GetBackgroundDrawList();
  menu::draw_wood(back, ImRect(top, bottom));
  const float column = std::floor(std::clamp(view->Size.x * 0.26f, em * 12.0f, em * 17.0f));
  const float edge = std::max(2.0f, std::floor(em / 6));
  back->AddRectFilled(top, ImVec2(top.x + column, bottom.y), ImGui::GetColorU32(colour::kDarkWood));
  back->AddRectFilled(ImVec2(top.x + column - edge, top.y), ImVec2(top.x + column, bottom.y), ImGui::GetColorU32(colour::kGold));

  ImGui::SetNextWindowPos(view->Pos);
  ImGui::SetNextWindowSize(view->Size);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
  ImGui::Begin("Silver Dawn", nullptr,
               kWholeWindow | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar |
                   ImGuiWindowFlags_NoScrollWithMouse);
  ImGui::PopStyleVar();
  if (page_ != Page::Play) play_shown_ = false;
  // The column and the page: the keys and a controller go between them as
  // if they were one window.
  ImGui::SetCursorScreenPos(top);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(em * 0.9f, em * 1.2f));
  ImGui::BeginChild("pages", ImVec2(column - edge, view->Size.y),
                    ImGuiChildFlags_NavFlattened | ImGuiChildFlags_AlwaysUseWindowPadding,
                    ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
  ImGui::PopStyleVar();
  draw_page_list();
  ImGui::EndChild();

  // The page; below it, but on the first page, the message bar: what is
  // under the pointer, or what to do.
  const bool bar = page_ != Page::Play;
  const ImVec2 margin(em * 1.4f, em * 1.2f);
  const float bar_height = bar ? std::floor(em * 2.7f) : 0.0f;
  const ImVec2 page_min(top.x + column + margin.x, top.y + margin.y);
  const ImVec2 page_max(bottom.x - margin.x, bottom.y - margin.y - (bar ? bar_height + em * 0.6f : 0.0f));
  // A page just chosen fades in, coming from the column and from the side
  // of its ribbon there: from below when it is further down than the page
  // before, from above when further up (What's new is at the top).
  int from = 0;
  const float shown = menu::switched("page shown", static_cast<int>(page_),
                                     page_ == Page::WhatsNew ? -1 : static_cast<int>(listed(page_)), &from);
  const ImVec2 offset = menu::switched_offset(shown, from, ImVec2(0, 1), ImVec2(1, 0));
  ImGui::SetCursorScreenPos(ImVec2(page_min.x + offset.x, page_min.y + offset.y));
  ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * shown);
  ImGui::BeginChild("page area", ImVec2(std::max(1.0f, page_max.x - page_min.x), std::max(1.0f, page_max.y - page_min.y)),
                    ImGuiChildFlags_NavFlattened, ImGuiWindowFlags_NoBackground);
  draw_page(choice, done);
  ImGui::EndChild();
  ImGui::PopStyleVar();
  if (bar) {
    // On the settings page as wide as the book's column, and in the middle
    // with it.
    float left = page_min.x, right = page_max.x;
    if (page_ == Page::Settings) {
      const float width = std::min(right - left, std::floor(em * SettingsBook::kLineWidth));
      left = std::floor(left + (right - left - width) / 2);
      right = left + width;
    }
    menu::message_bar(look(), ImGui::GetWindowDrawList(), ImRect(left, bottom.y - margin.y - bar_height, right, bottom.y - margin.y),
                      hint_.empty() ? standing_hint() : hint_);
  }
  if (page_ == Page::Play) draw_update_popup();
  if (page_ == Page::Play) draw_backups_popup();
  ImGui::End();
}

void Launcher::draw_page_list() {
  namespace colour = menu::colour;
  const float em = ImGui::GetFontSize();
  if (look() != nullptr) {
    // The sun and the name, as the mod kit has its own.
    ImDrawList* list = ImGui::GetWindowDrawList();
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const ImVec2 sun(at.x + em * 0.95f, at.y + em * 1.0f);
    const ImU32 gold = ImGui::GetColorU32(colour::kBrightGold);
    list->AddCircleFilled(sun, em * 0.42f, gold);
    for (int i = 0; i < 8; ++i) {
      const float a = IM_PI * 0.25f * static_cast<float>(i);
      list->AddLine(ImVec2(sun.x + std::cos(a) * em * 0.62f, sun.y + std::sin(a) * em * 0.62f),
                    ImVec2(sun.x + std::cos(a) * em * 0.92f, sun.y + std::sin(a) * em * 0.92f), gold,
                    std::max(1.5f, em / 7));
    }
    ImGui::SetCursorScreenPos(ImVec2(at.x + em * 2.2f, at.y));
    ImGui::BeginGroup();
    ImGui::PushTextWrapPos(0.0f);
    ImGui::PushFont(app_.gui.outlined_font(), em * 1.3f);
    ImGui::PushStyleColor(ImGuiCol_Text, colour::kLight);
    ImGui::TextUnformatted("Silver Dawn");
    ImGui::PopStyleColor();
    ImGui::PopFont();
    menu::small_text(look(), "Golden Sun: Dark Dawn");
    ImGui::PopTextWrapPos();
    ImGui::EndGroup();
    ImGui::SetCursorScreenPos(ImVec2(at.x, std::max(ImGui::GetCursorScreenPos().y, at.y + em * 2.2f) + em * 0.7f));
  }
  const struct {
    Page page;
    const char* name;
    const char* hint;
  } pages[] = {{Page::Play, "Play", "Your save, the game chosen, and the Play button."},
               {Page::Mods, "Mods", "Play a mod, make one with Silver Dusk, and your games with their saves."},
               {Page::Settings, "Settings", "How the game is shown, sounds and is played."},
               {Page::Help, "Help & Info", "The version and updates, reporting a problem, and the game's setup."}};
  // What's new, after an update and for that run only: above the others,
  // until it is clicked away.
  menu::begin_glide(look(), "pages");
  if (whats_new_listed()) {
    if (menu::ribbon_button(look(), "What's new", page_ == Page::WhatsNew, ImVec2(-1.0f, std::floor(em * 2.5f)), true))
      page_ = Page::WhatsNew;
    explain("What changed since the version you had before. Shown after an update, until you click it away.");
  }
  for (const auto& p : pages) {
    if (menu::ribbon_button(look(), p.name, listed(page_) == p.page, ImVec2(-1.0f, std::floor(em * 2.5f)), true))
      page_ = p.page;
    explain(p.hint);
  }
  menu::end_glide();
  // The card of updates, always.
  ImGui::Dummy(ImVec2(0, em * 0.3f));
  draw_update_card();
  // The version at the foot of the column; a click on it opens Help & Info.
  std::string version = i18n::trf("Version {0}", {BD_VERSION});
  if (app_.translated_build) version += i18n::tr(", the built game");
  const UpdateCheck::State state = app_.update.state();
  const ui::UpdateResult::Kind kind = app_.update.result().kind;
  if (update_found()) version += std::string(" · ") + i18n::tr("update available");
  else if (state == UpdateCheck::State::Done && kind == ui::UpdateResult::UpToDate) version += std::string(" · ") + i18n::tr("up to date");
  else if (state == UpdateCheck::State::Done && kind == ui::UpdateResult::NotRelease) version += std::string(" · ") + i18n::tr("test build");
  // As far down as its lines (wrapped) leave room for.
  const float size = em * 0.85f;
  ImGui::PushFont(nullptr, size);
  const float height = ImGui::CalcTextSize(version.c_str(), nullptr, false, ImGui::GetContentRegionAvail().x).y +
                       ImGui::GetStyle().WindowPadding.y;
  ImGui::PopFont();
  ImGui::SetCursorPosY(std::max(ImGui::GetCursorPosY() + em * 0.5f, ImGui::GetWindowHeight() - height));
  ImGui::PushTextWrapPos(0.0f);
  ImGui::PushFont(nullptr, size);
  ImGui::PushStyleColor(ImGuiCol_Text, look() != nullptr ? colour::kNavyText : ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
  ImGui::TextUnformatted(version.c_str());
  ImGui::PopStyleColor();
  ImGui::PopFont();
  ImGui::PopTextWrapPos();
  if (ImGui::IsItemClicked()) page_ = Page::Help;
  explain(update_found() ? "A newer version is out: Help & Info tells more." : "The version of Silver Dawn you have.");
}

void Launcher::draw_page(LauncherChoice& choice, bool& done) {
  if (page_ == Page::Settings) {
    // The settings book lays its lines of parchment on the wood itself.
    ImGui::BeginChild("page", ImVec2(0, 0), ImGuiChildFlags_NavFlattened, ImGuiWindowFlags_NoBackground);
    app_.settings_changed(book_.draw(app_.settings));
    ImGui::EndChild();
    if (!book_.hovered_help().empty()) hint_ = book_.hovered_help();
    return;
  }
  if (page_ == Page::Play) {
    ImGui::BeginChild("page", ImVec2(0, 0), ImGuiChildFlags_NavFlattened, ImGuiWindowFlags_NoBackground);
    draw_play(choice, done);
    ImGui::EndChild();
    return;
  }
  // The other pages: their cards on the wood, scrolled where they are
  // longer than the window.
  if (page_ == Page::WhatsNew) {
    draw_whats_new();
    return;
  }
  if (page_ == Page::FirstChoices) {
    ImGui::BeginChild("page", ImVec2(0, 0), ImGuiChildFlags_NavFlattened, ImGuiWindowFlags_NoBackground);
    draw_first_choices();
    ImGui::EndChild();
    return;
  }
  if (page_ == Page::Setup || page_ == Page::Debug) {
    begin_paper("page");
    if (page_ == Page::Setup) draw_game_setup();
    else draw_debug();
    end_paper();
    return;
  }
  ImGui::BeginChild("page", ImVec2(0, 0), ImGuiChildFlags_NavFlattened, ImGuiWindowFlags_NoBackground);
  if (page_ == Page::Mods) draw_mods();
  else draw_help();
  ImGui::EndChild();
}

void Launcher::draw_play(LauncherChoice& choice, bool& done) {
  namespace colour = menu::colour;
  const float em = ImGui::GetFontSize();
  const ImVec2 room = ImGui::GetContentRegionAvail();
  const float button_height = std::floor(em * 3.0f);
  // What is above the Play button scrolls, where there is not room for it.
  ImGui::BeginChild("above", ImVec2(0, std::max(em * 4, room.y - button_height - ImGui::GetStyle().ItemSpacing.y * 2)),
                    ImGuiChildFlags_NavFlattened, ImGuiWindowFlags_NoBackground);
  // The save, as the game's list of saves shows one: whose game and how
  // far, then how long played and the coins; the leader's letter before it.
  menu::begin_card(look(), menu::Card::Paper);
  if (look() != nullptr) {
    const float tile = std::floor(em * 3.4f);
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImDrawList* list = ImGui::GetWindowDrawList();
    list->AddRectFilled(at, ImVec2(at.x + tile, at.y + tile), ImGui::GetColorU32(save_ ? colour::kBlue : colour::kPaperLine), em * 0.5f);
    list->AddRect(at, ImVec2(at.x + tile, at.y + tile), ImGui::GetColorU32(colour::kBrightGold), em * 0.5f, 0,
                  std::max(2.0f, std::floor(em / 8)));
    std::string letter = save_ && !save_->name.empty() ? save_->name.substr(0, 1) : std::string("?");
    if (save_ && !save_->name.empty() && (static_cast<unsigned char>(letter[0]) & 0x80) != 0) {
      // A letter of more than one byte, whole.
      std::size_t n = 1;
      while (n < save_->name.size() && (static_cast<unsigned char>(save_->name[n]) & 0xC0) == 0x80) ++n;
      letter = save_->name.substr(0, n);
    }
    ImFont* bold = app_.gui.outlined_font();
    const ImVec2 size = bold->CalcTextSizeA(em * 1.6f, FLT_MAX, 0.0f, letter.c_str());
    list->AddText(bold, em * 1.6f, ImVec2(std::floor(at.x + (tile - size.x) / 2), std::floor(at.y + (tile - size.y) / 2)),
                  save_ ? IM_COL32(255, 255, 255, 255) : ImGui::GetColorU32(colour::kInkSoft), letter.c_str());
    ImGui::Dummy(ImVec2(tile, tile));
    ImGui::SameLine(0.0f, em * 1.1f);
  }
  ImGui::BeginGroup();
  menu::title(look(), "Your save");
  ImGui::PushFont(nullptr, em * 1.45f);
  if (!rom_check_.ok) menu::label(look(), "No game chosen yet");
  else if (!save_) menu::label(look(), "No saved game yet");
  else menu::label(look(), (save_->name + " · " + i18n::trf("Level {0}", {std::to_string(save_->level)})).c_str());
  ImGui::PopFont();
  if (!rom_check_.ok) menu::small_text(look(), "Choose your ROM below: your own copy of Golden Sun: Dark Dawn.");
  else if (!save_) menu::small_text(look(), "Play starts a new game.");
  else
    menu::small_text(look(), (i18n::trf("{0} played", {ui::play_time(save_->frames_played)}) + "     " +
                              i18n::trf("{0} coins", {std::to_string(save_->coins)}))
                                 .c_str());
  ImGui::EndGroup();
  // The save's backups, at the card's right.
  if (rom_check_.ok && !save_path(code_id_).empty()) {
    const float width = button_width("Backups...");
    ImGui::SameLine();
    ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), ImGui::GetWindowContentRegionMax().x - width));
    ImGui::BeginDisabled(dialog_open() || building() || rebuilding());
    if (button("Backups...")) {
      read_backups();
      backup_chosen_ = backups_.empty() ? -1 : 0;
      backup_confirm_ = false;
      // Opened where the popups are drawn, outside this page's child window.
      backups_asked_ = ImRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
    }
    ImGui::EndDisabled();
    explain("The last ten versions of this game's save, each kept before the game saved over it: one can be "
            "taken back.");
  }
  if (menu::end_card(look()))
    hint_ = i18n::tr(save_ ? "Your saved game, as the game's own list of saves shows it."
                           : "Your saved game shows here once the game has saved.");

  // While the game is set up, or has to be, that comes first: its card,
  // right under the save, where its bar is seen without scrolling.
  const bool setup_first = building() || (setup_wanted() && !rebuilding());
  if (setup_first) draw_setup_card();
  // The game chosen: the original or a mod, and the ways to another.
  menu::begin_card(look(), menu::Card::Blue);
  menu::title(look(), "Chosen game");
  ImGui::PushFont(nullptr, em * 1.2f);
  menu::label(look(), rom_check_.ok ? game_name({rom_, game_code_, code_id_, mod_}).c_str() : "None chosen yet");
  ImGui::PopFont();
  if (rom_check_.ok || !rom_.empty()) menu::small_text(look(), rom_check_.shown.c_str());
  // A mod with the release's game library: ready without a setup of its own.
  const bool borrowing = rom_check_.ok && release_ready_ && built_state_ != BuiltState::Ready && !building();
  if (borrowing)
    menu::label(look(), borrowed_ ? "Mod ready · runs with the original's translation"
                                  : "Start the original game once; then mods start without a setup.");
  ImGui::Dummy(ImVec2(0, em * 0.2f));
  ImGui::BeginDisabled(dialog_open() || building() || rebuilding());
  if (button(rom_check_.ok ? "Choose another game..." : "Choose your ROM...")) choose_file(false);
  explain("Choose your own copy of Golden Sun: Dark Dawn, or a mod's ROM: a .nds file. It can also be dropped on "
          "this window.");
  {
    const char* text = i18n::tr("Add a mod (patch)...");
    const float width = ImGui::CalcTextSize(text).x + em * 2.2f;
    ImGui::SameLine();
    if (ImGui::GetContentRegionAvail().x < width) ImGui::NewLine();
  }
  ImGui::BeginDisabled(!rom_check_.ok);
  if (button("Add a mod (patch)...")) choose_file(true);
  explain("Choose a mod's patch (.xdelta): the mod is made from your ROM, set up and played.");
  ImGui::EndDisabled();
  if (borrowing && borrowed_) {
    const float width = ImGui::CalcTextSize(i18n::tr("Translate the mod fully (faster)")).x + em * 2.2f;
    ImGui::SameLine();
    if (ImGui::GetContentRegionAvail().x < width) ImGui::NewLine();
    if (button("Translate the mod fully (faster)")) {
      if (!tools_checked_) check_tools();
      if (can_build()) start_build(true);
      else page_ = Page::Setup;
    }
    explain("Sets this mod up for this computer as the original is: some minutes, once. It then runs faster.");
  }
  ImGui::EndDisabled();
  // A game with no save yet can take over the one of the game played before
  // (a mod changed again, a newer version of a mod).
  {
    std::error_code ec;
    const std::filesystem::path mine = save_path(code_id_);
    const std::filesystem::path theirs = previous_code_ ? save_path(*previous_code_) : std::filesystem::path();
    if (rom_check_.ok && !mine.empty() && !theirs.empty() && mine != theirs &&
        !std::filesystem::exists(mine, ec) && std::filesystem::is_regular_file(theirs, ec)) {
      if (button(i18n::trf("Take over the save of {0}", {previous_name_}).c_str()))
        take_over_save(*previous_code_, previous_name_);
      explain("This game has no save yet: go on with the save of the game chosen before. That game keeps its own.");
    }
  }
  menu::end_card(look());
  if (!patch_result_.empty()) menu::result(look(), !patch_failed_, patch_result_);
  draw_patch_rom_button();
  if (!save_result_.empty()) menu::result(look(), !save_failed_, save_result_);
  draw_status(setup_first);
  ImGui::EndChild();

  // The Play button at the bottom right, and how the settings are reached;
  // the keys and a controller start on it. While it cannot be pressed, why
  // in its place.
  const float width = std::max(em * 11, room.x * 0.36f);
  const std::string blocked = play_blocked();
  const std::string beside = blocked.empty() ? std::string(i18n::tr("Escape: settings")) : blocked;
  ImGui::SetCursorPosY(ImGui::GetCursorPosY() + ImGui::GetStyle().ItemSpacing.y);
  const float row_y = ImGui::GetCursorPosY();
  const float text_room = std::max(em * 4, room.x - width - em);
  ImGui::PushFont(nullptr, em * 0.92f);
  const ImVec2 text_size = ImGui::CalcTextSize(beside.c_str(), nullptr, false, text_room);
  ImGui::SetCursorPos(ImVec2(std::max(0.0f, room.x - width - em - text_size.x), row_y + std::max(0.0f, (button_height - text_size.y) / 2)));
  ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + text_room);
  ImGui::PushStyleColor(ImGuiCol_Text, look() != nullptr ? colour::kPaper : ImGui::GetStyleColorVec4(ImGuiCol_Text));
  if (blocked.empty() && app_.gui.controller_last()) {
    // With a controller used last: its Start button's glyph, then the page.
    const input::Glyph start = input::pad_glyph("start", app_.gui.pad_style());
    const float h = ImGui::GetTextLineHeight() * 1.15f;
    const char* settings = i18n::tr("Settings");
    const float w = menu::pad_glyph_width(h, start) + em * 0.4f + ImGui::CalcTextSize(settings).x;
    ImGui::SetCursorPosX(std::max(0.0f, room.x - width - em - w));
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float gw = menu::pad_glyph(ImGui::GetWindowDrawList(), ImVec2(at.x, at.y - (h - ImGui::GetTextLineHeight()) / 2), h, start);
    ImGui::Dummy(ImVec2(gw + em * 0.4f, ImGui::GetTextLineHeight()));
    ImGui::SameLine(0.0f, 0.0f);
    ImGui::TextUnformatted(settings);
  } else {
    ImGui::TextUnformatted(beside.c_str());
  }
  ImGui::PopStyleColor();
  ImGui::PopTextWrapPos();
  ImGui::PopFont();
  ImGui::SetCursorPos(ImVec2(std::max(0.0f, room.x - width), row_y));
  play_button(choice, done, ImVec2(width, button_height));
  ImGui::SetItemDefaultFocus();
  if (play_shown_) return;
  // Just shown: the keys and a controller start on Play (without showing
  // their frame until they are used).
  play_shown_ = true;
  ImGui::SetFocusID(ImGui::GetItemID(), ImGui::GetCurrentWindow());
}

bool Launcher::update_offered() const {
  const ui::UpdateResult& result = app_.update.result();
  return app_.update.state() == UpdateCheck::State::Done && !result.latest.tag.empty() &&
         (result.kind == ui::UpdateResult::Newer || result.kind == ui::UpdateResult::NotRelease);
}

bool Launcher::can_update() const {
  if (app_.translated_build || !update_offered() || program_.empty()) return false;
  // Never one older than this program, or of before the rename; for a test
  // build, only a release made after its commit (ui::may_install). An
  // AppImage only with the release's AppImage: for a release without one,
  // its page is offered.
  const ui::UpdateResult& result = app_.update.result();
  const ui::ReleaseAsset* package = update_asset(result.latest, appimage_.has_value());
  return package != nullptr && ui::may_install(BD_VERSION, result.latest, package->name, result.standing);
}

void Launcher::start_update() {
  if (!can_update() || app_.self_update.busy()) return;
  update_asked_ = true;
  app_.self_update.start(app_.update.result().latest, program_, appimage_);
}

void Launcher::draw_appimage_by_hand() {
  menu::small_text(look(), i18n::trf("Download {0} from its page and put it in the place of {1}, under the same "
                                     "name (a Steam shortcut then starts the new version). Saves and settings stay.",
                                     {std::string(ui::kAppImageName), utf8(*appimage_)})
                               .c_str());
}

void Launcher::draw_update_card() {
  const SelfUpdate& update = app_.self_update;
  const ui::UpdateResult& result = app_.update.result();
  const ui::Release& latest = result.latest;
  const UpdateCheck::State state = app_.update.state();
  const float em = ImGui::GetFontSize();
  ImGui::PushID("update");
  // A little smaller than the pages' names, as the mod kit's.
  ImGui::PushFont(nullptr, em * 0.88f);
  const float line = ImGui::GetFontSize();
  const ImVec2 wide(-FLT_MIN, 0.0f);
  menu::begin_card(look(), menu::Card::Paper);
  const bool updating = update.busy() || (update.state() == SelfUpdate::State::Ready && update.tag() == latest.tag);
  if (updating) {
    menu::title(look(), "Updating");
    menu::label(look(), i18n::trf("Silver Dawn {0}", {latest.tag}).c_str());
    const bool unpacking = update.state() != SelfUpdate::State::Downloading;
    // Update now, turned into its bar.
    menu::Running run;
    run.running = true;
    run.fraction = unpacking ? -1.0f : update.fraction();
    menu::progress_button(look(), "Update now###update now", ImVec2(-FLT_MIN, std::floor(line * 2.3f)), run, 0.0f,
                          menu::ButtonKind::Gold, true);
    menu::small_text(look(), unpacking ? "Unpacking..." : "Downloading...");
  } else if (update_offered()) {
    const bool newer = result.kind == ui::UpdateResult::Newer;
    menu::title(look(), newer ? "NEW VERSION" : "Test build");
    using Standing = ui::UpdateResult::Standing;
    if (!newer)
      menu::small_text(look(), result.standing == Standing::ReleaseNewer ? "The newest release is newer than this test build:"
                               : result.standing == Standing::Unknown
                                   ? "A test build cannot be compared with the releases. The newest release:"
                                   : "This test build is newer than the newest release:");
    menu::label(look(), i18n::trf("Silver Dawn {0}", {latest.tag}).c_str());
    if (can_update()) {
      menu::Running run;
      run.failed = update.state() == SelfUpdate::State::Failed;
      if (menu::progress_button(look(), newer ? "Update now###update now" : "Update to it###update now",
                                ImVec2(-FLT_MIN, std::floor(line * 2.3f)), run, 0.0f, menu::ButtonKind::Gold, true))
        start_update();
      explain("Downloads the new version from GitHub, puts it in place of this one and starts it. Your saves, settings "
              "and the game set up stay.");
      menu::small_text(look(), "Downloads the new version from GitHub and starts again. Saves stay.");
      if (update.state() == SelfUpdate::State::Failed && update.tag() == latest.tag) {
        menu::result(look(), false, i18n::trf("The update failed: {0}.", {update.error()}));
        // An AppImage that could not replace itself (its folder cannot be
        // written, for one): the player puts the new one in its place.
        if (appimage_) {
          if (button("Open its page", wide) && !SDL_OpenURL(latest.page.c_str()))
            log::warning("update", std::string("cannot open the browser: ") + SDL_GetError());
          draw_appimage_by_hand();
        }
      }
    } else {
      if (button("Open its page", wide) && !SDL_OpenURL(latest.page.c_str()))
        log::warning("update", std::string("cannot open the browser: ") + SDL_GetError());
      explain("Open the release's page on GitHub, with its notes and its downloads.");
      // An AppImage cannot be unpacked over: for a release without an
      // AppImage, the player is told what to do with the new version.
      if (appimage_ && newer) draw_appimage_by_hand();
    }
  } else {
    menu::title(look(), "Updates");
    // While GitHub is asked: a placeholder for the answer, and the button
    // as its bar.
    if (menu::begin_handoff(look(), "answer", state != UpdateCheck::State::Checking, 1)) switch (state) {
      case UpdateCheck::State::Idle: menu::small_text(look(), "Not checked yet."); break;
      case UpdateCheck::State::Checking: break;
      case UpdateCheck::State::Failed:
        menu::small_text(look(), i18n::trf("The check failed: {0}.", {app_.update.error()}).c_str());
        break;
      case UpdateCheck::State::Done:
        switch (result.kind) {
          case ui::UpdateResult::UpToDate: menu::label(look(), "Up to date"); break;
          case ui::UpdateResult::NoRelease: menu::small_text(look(), "No release is out yet."); break;
          default: menu::small_text(look(), "GitHub's answer could not be read."); break;
        }
        break;
    }
    menu::end_handoff();
    menu::Running run;
    run.running = state == UpdateCheck::State::Checking;
    run.failed = state == UpdateCheck::State::Failed;
    run.text = i18n::tr("Asking GitHub...");
    if (menu::progress_button(look(), "Check for updates", wide, run)) app_.update.start();
    explain("Ask GitHub now whether a newer version is out.");
  }
  if (const std::size_t mods = app_.mod_update.found().size(); mods > 0) {
    menu::small_text(look(), i18n::trf("Newer versions of mods: {0}", {std::to_string(mods)}).c_str());
    if (small_button("Show the mods")) page_ = Page::Mods;
    explain("The Mods page lists the installed mods, with Update for those that have a newer version.");
  }
  menu::end_card(look());
  update_card_ = ImRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
  ImGui::PopFont();
  ImGui::PopID();
}

bool Launcher::draw_status(bool card_drawn) {
  const float em = ImGui::GetFontSize();
  const bool adapting = rebuilding();
  // The setup's card while it runs, and while the game still has to be set
  // up (stopped, failed, or something it needs is missing).
  const bool setup_card = building() || (setup_wanted() && !adapting);
  const bool told = !build_result_.empty();
  if (!setup_card && !adapting && !told && rebuild_result_.empty()) return false;
  if (setup_card) {
    if (!card_drawn) draw_setup_card();
  } else if (told) {
    // Done: Play can be pressed now. Or Translate the mod fully failed, and
    // the mod still plays with the release's library.
    menu::result(look(), !build_failed_, build_result_);
    if (build_failed_) {
      if (small_button("Details")) page_ = Page::Setup;
      explain("The game's setup, under Help & Info: what it needs, and what it printed.");
    }
  }
  if (adapting) {
    menu::begin_card(look(), menu::Card::Paper);
    menu::label(look(), "The mod is being adapted to the new version of Silver Dusk...");
    // How long it takes, the mod kit does not say: the bar only moves.
    menu::progress(look(), -1.0f, std::floor(em * 0.65f));
    menu::small_text(look(), "Play is possible once it is done: about half a minute. Your save goes on with it.");
    menu::end_card(look());
  } else if (!rebuild_result_.empty()) {
    menu::result(look(), !rebuild_failed_, rebuild_result_);
  }
  return true;
}

void Launcher::draw_update_popup() {
  const ui::UpdateResult* found = update_found() ? &app_.update.result() : nullptr;
  if (app_.update_offer.due(found, app_.settings.value(ui::key::kSkippedVersion), page_ == Page::Play && !building())) {
    log::info("update", "the popup about " + found->latest.tag + " is shown");
    // Growing from the card of updates, which says the same.
    menu::open_popup("newer version", update_card_);
  }
  update_popup_ = ImGui::IsPopupOpen("newer version");
  if (!update_popup_) {
    menu::popup_closed("newer version");
    return;
  }
  const ui::Release& latest = app_.update.result().latest;
  const float em = ImGui::GetFontSize();
  const ImGuiViewport* view = ImGui::GetMainViewport();
  const ImVec2 padding(em * 1.3f, em * 1.1f);
  // The buttons, the gold one of updating first where there is one (its
  // width a button's and the room of its arrows and wider ends), and what
  // each tells when the pointer is on it.
  enum class Answer { None, Update, Open, Later, Skip } answer = Answer::None;
  struct Choice {
    Answer answer;
    const char* label;
    const char* explanation;
    bool gold;
    float width;
  };
  std::vector<Choice> choices;
  const auto offer = [&](Answer then, const char* label, const char* explanation, bool gold) {
    choices.push_back({then, label, explanation, gold, button_width(label) + (gold && look() != nullptr ? em * 1.5f : 0.0f)});
  };
  if (can_update())
    offer(Answer::Update, "Update now",
          "Downloads the new version from GitHub, puts it in place of this one and starts it. Your saves, settings "
          "and the game set up stay.",
          true);
  offer(Answer::Open, "Open the download page", "Opens the new version's page on GitHub in your browser, to download it.",
        false);
  offer(Answer::Later, "Later", "Closes this. The next start asks again.", false);
  offer(Answer::Skip, "Skip this version", "Does not show this again for this version; a newer one is shown.", false);
  float row = 0.0f;
  for (const Choice& c : choices) row += c.width + (row > 0.0f ? ImGui::GetStyle().ItemSpacing.x : 0.0f);
  // As wide as the buttons in one row (and half an em, for the widths'
  // rounding and the frame), and at least 34 em, where the window has room
  // for it; in a narrower one the buttons go onto more lines.
  const float width = std::min(view->Size.x * 0.84f, std::max(em * 34, row + padding.x * 2 + em * 0.5f));
  ImGui::SetNextWindowPos(view->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
  ImGui::SetNextWindowSizeConstraints(ImVec2(width, 0), ImVec2(width, view->Size.y * 0.9f));
  // A scrollbar only where what it holds did not fit the last frame (a very
  // small window). ImGui would otherwise keep the one it gives the popup's
  // first frame, before its height is known, and the buttons and the text
  // would wrap short of the right edge.
  const ImGuiWindow* last = ImGui::FindWindowByName("newer version");
  const bool fits = last != nullptr && last->ContentSize.y + padding.y * 2 <= view->Size.y * 0.9f;
  ImGui::PushStyleColor(ImGuiCol_ModalWindowDimBg, ImVec4(0.0f, 0.0f, 0.0f, 0.45f));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, padding);
  if (look() != nullptr) {
    // A card of parchment in its brown frame, as the pages' are: the
    // popup's own background, so that a scrollbar is drawn on it.
    ImGui::PushStyleColor(ImGuiCol_PopupBg, menu::colour::kPaper);
    ImGui::PushStyleColor(ImGuiCol_Border, menu::colour::kPaperEdge);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, em * 0.8f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, std::max(2.0f, std::floor(em / 6)));
  }
  const bool open = menu::begin_popup_modal("newer version", nullptr,
                                           ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove |
                                               ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
                                               (fits ? ImGuiWindowFlags_NoScrollbar : 0));
  if (look() != nullptr) {
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);
  }
  ImGui::PopStyleVar();
  ImGui::PopStyleColor();
  if (!open) return;
  // What is in it lies on that parchment: dark text, as on the pages' cards.
  menu::begin_card(look(), menu::Card::Inside);
  menu::title(look(), "NEW VERSION");
  ImGui::PushFont(nullptr, em * 1.3f);
  menu::label(look(), i18n::trf("Silver Dawn {0} is out", {latest.tag}).c_str());
  ImGui::PopFont();
  note(i18n::trf("You have {0}.", {BD_VERSION}));
  ImGui::Spacing();
  const std::string notes = ui::notes_start(latest.notes, 6, 64);
  if (!notes.empty()) {
    ImGui::TextWrapped("%s", notes.c_str());
  } else {
    note("Its page tells what is new.");
  }
  ImGui::Spacing();
  ImGui::Spacing();
  // Each button beside the one before where it fits, else at the start of
  // the next line; one wider than the popup by itself (a long translation in
  // a small window) is as wide as the popup, its label on more lines.
  const float line = ImGui::GetContentRegionAvail().x;
  bool first = true;
  const auto place = [&](const Choice& c) {
    if (!first) {
      ImGui::SameLine();
      if (ImGui::GetCursorPosX() + c.width > ImGui::GetWindowContentRegionMax().x) ImGui::NewLine();
    }
    first = false;
    const ImVec2 size(c.width > line ? line : 0.0f, 0.0f);
    return c.gold ? menu::gold_button(look(), c.label, size, false, true) : menu::action_button(look(), c.label, size);
  };
  for (const Choice& c : choices) {
    if (place(c)) answer = c.answer;
    // The first, Update now or else the download page, has the keys' and
    // the controller's focus.
    if (&c == &choices.front()) ImGui::SetItemDefaultFocus();
    explain(c.explanation);
  }
  menu::end_card(look());
  // Escape, or a controller's back button: later.
  if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false))
    answer = Answer::Later;
  switch (answer) {
    case Answer::None: break;
    case Answer::Update:
      log::info("update", "the popup: update now");
      start_update();
      break;
    case Answer::Open:
      log::info("update", "the popup: the download page is opened");
      if (!SDL_OpenURL(latest.page.c_str())) log::warning("update", std::string("cannot open the browser: ") + SDL_GetError());
      break;
    case Answer::Later: log::info("update", "the popup: later"); break;
    case Answer::Skip:
      log::info("update", "the popup: " + latest.tag + " is skipped");
      app_.set_setting(ui::key::kSkippedVersion, latest.tag);
      break;
  }
  if (answer != Answer::None) {
    ImGui::CloseCurrentPopup();
    update_popup_ = false;
  }
  menu::end_popup();
}


void Launcher::draw_first_choices() {
  using ui::recommended::Quality;
  const float em = ImGui::GetFontSize();
  if (!first_chosen_ready_) {
    // Preselected for this computer: a window on a desktop (full screen
    // only on a handheld), the quality by its graphics device.
    const ui::Machine& machine = app_.machine();
    first_full_screen_ = ui::recommended::suggested_full_screen(machine);
    first_quality_ = static_cast<int>(ui::recommended::suggested_quality(machine));
    first_chosen_ready_ = true;
    log::info("launcher", std::string("the first choices suggested: ") + (first_full_screen_ ? "full screen" : "a window") +
                              ", quality " + std::to_string(first_quality_) +
                              (machine.handheld.empty() ? std::string() : ", a handheld: " + machine.handheld));
  }
  menu::begin_card(look(), menu::Card::Paper);
  menu::title(look(), "WELCOME");
  ImGui::PushFont(nullptr, em * 1.45f);
  menu::label(look(), "How should the game be shown?");
  ImGui::PopFont();
  menu::small_text(look(), "Chosen for this computer. Both can be changed later in Settings.");
  ImGui::Dummy(ImVec2(0, em * 0.4f));

  menu::heading(look(), "Display");
  menu::begin_glide(look(), "first display");
  if (menu::choice_button(look(), "Window", !first_full_screen_)) first_full_screen_ = false;
  explain("The game in a window of its own, beside your other programs. F11 switches to full screen.");
  ImGui::SameLine();
  if (menu::choice_button(look(), "Full screen", first_full_screen_)) first_full_screen_ = true;
  explain("The game fills the screen. F11 switches back to a window.");
  menu::end_glide();
  ImGui::Dummy(ImVec2(0, em * 0.4f));

  menu::heading(look(), "Quality");
  struct Option {
    Quality quality;
    const char* label;
    const char* text;
  };
  static constexpr Option kOptions[] = {
      {Quality::Beautiful, "Beautiful", "Sharp 3D that fits the window, smooth edges and as many pictures as the screen shows."},
      {Quality::Balanced, "Balanced", "Sharp 3D up to 3 times the DS's, lighter smooth edges, the game's own frame rate."},
      {Quality::Fast, "Fast", "Light graphics for handhelds and older computers: the game keeps its full speed."}};
  menu::begin_glide(look(), "first quality");
  for (const Option& o : kOptions) {
    if (&o != &kOptions[0]) ImGui::SameLine();
    if (menu::choice_button(look(), o.label, first_quality_ == static_cast<int>(o.quality)))
      first_quality_ = static_cast<int>(o.quality);
    explain(o.text);
  }
  menu::end_glide();
  for (const Option& o : kOptions)
    if (first_quality_ == static_cast<int>(o.quality)) menu::small_text(look(), o.text);
  ImGui::Dummy(ImVec2(0, em * 0.6f));
  const bool go_on = menu::gold_button(look(), "Continue", ImVec2(std::max(em * 11, button_width("Continue") + em * 1.5f), std::floor(em * 2.6f)), false);
  ImGui::SetItemDefaultFocus();
  explain("Takes these choices and goes on to the Play page.");
  menu::end_card(look());
  if (!go_on) return;
  const std::vector<ui::Recommendation> taken = ui::recommended::apply_first_start(
      app_.settings, app_.machine(), first_full_screen_, static_cast<Quality>(first_quality_));
  std::vector<std::string> keys;
  for (const ui::Recommendation& r : taken) {
    log::info("settings", "first choices: " + r.key + " = " + r.value + " (" + r.why + ")");
    keys.push_back(r.key);
  }
  (void)app_.settings.set(ui::key::kFirstChoices, "done");
  keys.emplace_back(ui::key::kFirstChoices);
  // Set by the program from the player's choice: it may lower them again
  // on a slow computer (ui::recommended::StepDown) until the player changes
  // one in the settings.
  app_.settings_changed(keys, false);
  page_ = Page::Play;
  if (!first_start_) open_whats_new();
}

void Launcher::read_backups() {
  backups_.clear();
  const std::filesystem::path save = save_path(code_id_);
  if (save.empty()) return;
  for (const nds::SaveBackup& backup : nds::list_save_backups(save)) {
    BackupEntry entry;
    entry.file = backup.file;
    const auto two = [](int n) { return (n < 10 ? "0" : "") + std::to_string(n); };
    entry.when = i18n::trf("{1}/{2}/{0}, {3}:{4}", {std::to_string(backup.time.year), two(backup.time.month),
                                                    two(backup.time.day), two(backup.time.hour), two(backup.time.minute)});
    std::ifstream in(backup.file, std::ios::binary);
    if (in) {
      const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
      entry.summary = ui::read_save_summary(bytes);
    }
    backups_.push_back(std::move(entry));
  }
  if (backup_chosen_ >= static_cast<int>(backups_.size())) backup_chosen_ = backups_.empty() ? -1 : 0;
}

void Launcher::draw_backups_popup() {
  if (backups_asked_) {
    read_backups();
    if (backup_chosen_ < 0 && !backups_.empty()) backup_chosen_ = 0;
    menu::open_popup("save backups", *backups_asked_);
    backups_asked_.reset();
  }
  if (!ImGui::IsPopupOpen("save backups")) {
    menu::popup_closed("save backups");
    return;
  }
  const float em = ImGui::GetFontSize();
  const ImGuiViewport* view = ImGui::GetMainViewport();
  const ImVec2 padding(em * 1.3f, em * 1.1f);
  const float width = std::min(view->Size.x * 0.84f, em * 36);
  ImGui::SetNextWindowPos(view->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
  ImGui::SetNextWindowSizeConstraints(ImVec2(width, 0), ImVec2(width, view->Size.y * 0.9f));
  // A scrollbar only where what it holds did not fit the last frame, as in
  // draw_update_popup().
  const ImGuiWindow* last = ImGui::FindWindowByName("save backups");
  const bool fits = last != nullptr && last->ContentSize.y + padding.y * 2 <= view->Size.y * 0.9f;
  ImGui::PushStyleColor(ImGuiCol_ModalWindowDimBg, ImVec4(0.0f, 0.0f, 0.0f, 0.45f));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, padding);
  if (look() != nullptr) {
    ImGui::PushStyleColor(ImGuiCol_PopupBg, menu::colour::kPaper);
    ImGui::PushStyleColor(ImGuiCol_Border, menu::colour::kPaperEdge);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, em * 0.8f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, std::max(2.0f, std::floor(em / 6)));
  }
  const bool open = menu::begin_popup_modal("save backups", nullptr,
                                           ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove |
                                               ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
                                               (fits ? ImGuiWindowFlags_NoScrollbar : 0));
  if (look() != nullptr) {
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);
  }
  ImGui::PopStyleVar();
  ImGui::PopStyleColor();
  if (!open) return;
  menu::begin_card(look(), menu::Card::Inside);
  menu::title(look(), "BACKUPS");
  ImGui::PushFont(nullptr, em * 1.3f);
  menu::label(look(), game_name({rom_, game_code_, code_id_, mod_}).c_str());
  ImGui::PopFont();
  note("Before the game saves over your save, the save as it was is kept here: the last ten of this game. Each game "
       "and each mod has its own.");
  ImGui::Spacing();
  const std::filesystem::path save = save_path(code_id_);
  const bool running = nds::save_in_use(save);
  bool close = false;
  if (backups_.empty()) {
    menu::small_text(look(), "No backups yet: one is kept each time the game saves over your save.");
  } else if (!backup_confirm_) {
    // The list, the newest first; it scrolls where the window is small.
    const float row = em * 1.9f;
    const float height = std::min(row * static_cast<float>(backups_.size()) + em * 0.4f, view->Size.y * 0.45f);
    ImGui::BeginChild("backup list", ImVec2(0, height), ImGuiChildFlags_NavFlattened, ImGuiWindowFlags_NoBackground);
    for (std::size_t i = 0; i < backups_.size(); ++i) {
      const BackupEntry& entry = backups_[i];
      std::string detail;
      if (!entry.summary) detail = i18n::tr("no saved game in it");
      else
        detail = entry.summary->name + " · " + i18n::trf("Level {0}", {std::to_string(entry.summary->level)}) + " · " +
                 i18n::trf("{0} played", {ui::play_time(entry.summary->frames_played)});
      const std::string id = "##backup" + std::to_string(i);
      if (menu::list_button(look(), id.c_str(), entry.when, backup_chosen_ == static_cast<int>(i), detail))
        backup_chosen_ = static_cast<int>(i);
      if (i == 0) ImGui::SetItemDefaultFocus();
    }
    ImGui::EndChild();
  }
  ImGui::Spacing();
  if (running) menu::small_text(look(), "The game is running with this save: close it first to restore a backup.");
  if (backup_confirm_ && backup_chosen_ >= 0 && backup_chosen_ < static_cast<int>(backups_.size())) {
    const BackupEntry& entry = backups_[static_cast<std::size_t>(backup_chosen_)];
    ImGui::PushFont(nullptr, em * 1.1f);
    menu::label(look(), i18n::trf("Restore the backup of {0}?", {entry.when}).c_str());
    ImGui::PopFont();
    note("Your save as it is now is kept as a backup first, so this can be undone.");
    ImGui::Spacing();
    ImGui::BeginDisabled(running);
    const bool yes = button("Yes, restore");
    ImGui::SetItemDefaultFocus();
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (button("Cancel")) backup_confirm_ = false;
    if (yes) {
      const nds::BackupTime now = nds::backup_time_now();
      if (Status status = nds::restore_save_backup(save, entry.file, now); status) {
        constexpr const char* kRestored = "The backup of {0} is restored; the save of before is kept as a backup.";
        save_failed_ = false;
        save_result_ = i18n::trf(kRestored, {entry.when});
        log::info("launcher", i18n::fill(kRestored, {entry.when}) + " (" + utf8(entry.file) + ")");
      } else {
        constexpr const char* kFailed = "The backup could not be restored: {0}.";
        save_failed_ = true;
        save_result_ = i18n::trf(kFailed, {status.error().message});
        log::warning("launcher", i18n::fill(kFailed, {status.error().message}));
      }
      read_save(game_code_);
      games_read_ = false;
      close = true;
    }
  } else {
    ImGui::BeginDisabled(running || backup_chosen_ < 0);
    if (button("Restore...")) backup_confirm_ = true;
    explain("Puts the chosen backup in the place of your save, after asking. Your save as it is now is kept as a "
            "backup first.");
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (button("Close")) close = true;
    if (backups_.empty()) ImGui::SetItemDefaultFocus();
  }
  menu::end_card(look());
  if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false)) {
    if (backup_confirm_) backup_confirm_ = false;
    else close = true;
  }
  if (close) {
    backup_confirm_ = false;
    ImGui::CloseCurrentPopup();
  }
  menu::end_popup();
}

void Launcher::begin_paper(const char* id) {
  const ImVec2 size = ImGui::GetContentRegionAvail();
  if (look() == nullptr) {
    ImGui::BeginChild(id, size, ImGuiChildFlags_Borders);
    return;
  }
  // One card of parchment, the page scrolled within it where it is longer.
  const float em = ImGui::GetFontSize();
  const ImVec2 min = ImGui::GetCursorScreenPos();
  const ImVec2 max(min.x + size.x, min.y + size.y);
  ImDrawList* list = ImGui::GetWindowDrawList();
  const float edge = std::max(2.0f, std::floor(em / 6));
  list->AddRectFilled(min, max, ImGui::GetColorU32(menu::colour::kPaper), em * 0.8f);
  list->AddRect(ImVec2(min.x + edge / 2, min.y + edge / 2), ImVec2(max.x - edge / 2, max.y - edge / 2),
                ImGui::GetColorU32(menu::colour::kPaperEdge), em * 0.8f, 0, edge);
  list->AddRect(ImVec2(min.x + edge * 2, min.y + edge * 2), ImVec2(max.x - edge * 2, max.y - edge * 2),
                ImGui::GetColorU32(menu::colour::kPaperLine), em * 0.65f, 0, std::max(1.0f, edge / 2));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(em * 1.1f, em * 0.9f));
  ImGui::BeginChild(id, size, ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_NavFlattened);
  ImGui::PopStyleVar();
  menu::begin_card(look(), menu::Card::Inside);
}

void Launcher::end_paper() {
  if (look() != nullptr) menu::end_card(look());
  ImGui::EndChild();
}

void Launcher::heading(const char* text) const {
  if (look() != nullptr) {
    ImGui::Dummy(ImVec2(0, ImGui::GetFontSize() * 0.15f));
    menu::title(look(), text);
    return;
  }
  text = i18n::tr(text);
  ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_CheckMark));
  ImGui::PushFont(nullptr, app_.gui.sharp_size(ImGui::GetStyle().FontSizeBase * 1.4f));
  ImGui::TextUnformatted(text);
  ImGui::PopFont();
  ImGui::PopStyleColor();
}

void Launcher::note(const std::string& text) const {
  ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
  ImGui::TextWrapped("%s", i18n::tr(text.c_str()));
  ImGui::PopStyleColor();
}

ImVec4 Launcher::colour(bool good) const {
  if (look() != nullptr) return good ? menu::colour::kGood : menu::colour::kBad;
  return good ? kGood : kBad;
}

void Launcher::coloured(bool good, const std::string& text) const {
  ImGui::PushStyleColor(ImGuiCol_Text, colour(good));
  ImGui::TextWrapped("%s", i18n::tr(text.c_str()));
  ImGui::PopStyleColor();
}

// The width button() gives `label` by itself.
float Launcher::button_width(const char* label) const {
  const float em = ImGui::GetFontSize();
  if (look() != nullptr) ImGui::PushFont(app_.gui.outlined_font(), 0.0f);
  const float text = ImGui::CalcTextSize(i18n::tr(label), nullptr, true).x;
  if (look() != nullptr) ImGui::PopFont();
  return text + (look() != nullptr ? em * 1.9f : ImGui::GetStyle().FramePadding.x * 2);
}

bool Launcher::button(const char* label, ImVec2 size) const {
  // A width given is the least: a longer translation makes it wider.
  if (size.x > 0.0f) size.x = std::max(size.x, button_width(label));
  return menu::action_button(look(), label, size);
}

void Launcher::beside(const char* label) const {
  const float width = button_width(label);
  ImGui::SameLine();
  if (ImGui::GetCursorPosX() + width > ImGui::GetWindowContentRegionMax().x) ImGui::NewLine();
}

bool Launcher::small_button(const char* label) const {
  return look() != nullptr ? menu::action_button(look(), label) : ImGui::SmallButton(i18n::tr(label));
}

void Launcher::explain(const char* text) {
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) hint_ = i18n::tr(text);
}

std::string Launcher::standing_hint() const {
  const std::string name = std::string("Silver Dawn ") + BD_VERSION;
  if (building()) return i18n::tr("The game is being set up from your ROM. This takes some minutes, once.");
  switch (page_) {
    case Page::Play:
      if (update_found()) return i18n::trf("Silver Dawn {0} is out: click here.", {app_.update.result().latest.tag});
      if (app_.gui.controller_last())
        return i18n::trf("Choose a page on the left; {0} goes to the settings.",
                         {i18n::tr(input::pad_button_name("start", app_.gui.pad_style()).c_str())});
      return i18n::tr("Choose a page on the left; Escape goes to the settings.");
    case Page::Mods: return i18n::tr("A mod changes the game; each game keeps a save of its own.");
    case Page::Settings: return i18n::tr("Point at a setting to see what it does.");
    case Page::Help: return name + (update_found() ? i18n::tr(": a newer version is out.") : ".");
    case Page::Setup: return i18n::tr("The game is set up from your ROM, and its code then runs natively.");
    case Page::Debug: return i18n::tr("Point at a switch to see what it does.");
    case Page::WhatsNew: return i18n::tr("What changed in this update. Got it takes you on to the game.");
    case Page::FirstChoices: return i18n::tr("Two choices for this computer; both can be changed later in Settings.");
  }
  return name;
}

bool Launcher::play_button(LauncherChoice& choice, bool& done, ImVec2 size) {
  const std::string blocked = play_blocked();
  ImGui::BeginDisabled(!blocked.empty());
  const bool pressed = look() != nullptr ? menu::gold_button(look(), "Play", size, true) : button("Play", size);
  ImGui::EndDisabled();
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    hint_ = blocked.empty() ? std::string(i18n::tr("Play the game chosen.")) : blocked;
  if (pressed) {
    play(choice);
    done = true;
  }
  return pressed;
}

std::string Launcher::play_blocked() const {
  if (!rom_check_.ok) return i18n::tr("Choose your ROM first: Choose your ROM, above.");
  if (building()) return i18n::tr("The game is being set up: Play is possible once it is done.");
  if (rebuilding()) return i18n::tr("The mod is being adapted to the new Silver Dusk: Play is possible once it is done.");
  // Never the whole game interpreted without a word: set up first.
  if (setup_wanted()) return i18n::tr("The game is not set up yet: Set it up again, above.");
  return {};
}

std::string Launcher::game_name(const KnownGame& game) const {
  if (game.mod) return i18n::trf("Mod \"{0}\"", {utf8(game.rom.stem())});
  const char region = game.game_code.size() == 4 ? game.game_code[3] : ' ';
  const char* where = region == 'P' ? "Europe" : region == 'E' ? "USA" : region == 'J' ? "Japan" : nullptr;
  return where != nullptr ? i18n::trf("Original ({0})", {i18n::tr(where)}) : i18n::trf("Original ({0})", {game.game_code});
}

std::string Launcher::save_line(const KnownGame& game) const {
  const auto found = game_saves_.find(game.rom);
  if (found == game_saves_.end() || !found->second) return i18n::tr("No save yet");
  const ui::SaveSummary& save = *found->second;
  return i18n::trf("{0}, Lv. {1}, {2} played", {save.name, std::to_string(save.level), ui::play_time(save.frames_played)});
}

bool Launcher::dialog_open() const {
  std::lock_guard lock(dialog_->mutex);
  return dialog_->open;
}

void Launcher::choose_file(bool patch) {
  static const SDL_DialogFileFilter roms[] = {{"Nintendo DS ROM", "nds"}, {"All files", "*"}};
  static const SDL_DialogFileFilter patches[] = {{"Patch or mod package", "xdelta;vcdiff;delta;sdmod;zip;json"},
                                                       {"All files", "*"}};
  if (dialog_open()) return;
  std::string folder = rom_.empty() ? std::string() : utf8(rom_.parent_path());
  // The dialog may answer on another thread, after this launcher is gone:
  // it holds its own share of where the answer goes.
  auto* holder = new std::shared_ptr<DialogAnswer>(dialog_);
  {
    std::lock_guard lock(dialog_->mutex);
    dialog_->open = true;
  }
  SDL_ShowOpenFileDialog(
      [](void* userdata, const char* const* files, int) {
        auto* h = static_cast<std::shared_ptr<DialogAnswer>*>(userdata);
        {
          std::lock_guard lock((*h)->mutex);
          (*h)->open = false;
          if (files == nullptr) (*h)->error = SDL_GetError();
          else if (files[0] != nullptr) (*h)->path = files[0];
        }
        delete h;
      },
      holder, app_.window, patch ? patches : roms, 2, folder.empty() ? nullptr : folder.c_str(), false);
}

bool Launcher::rom_line() {
  if (rom_check_.ok) return true;
  coloured(false, "No ROM is chosen yet: it is chosen on the Play page.");
  if (button("To the Play page")) page_ = Page::Play;
  explain("Your ROM, your own copy of Golden Sun: Dark Dawn, is chosen on the Play page.");
  ImGui::Spacing();
  return false;
}



void Launcher::draw_game_setup() {
  if (small_button("Back")) page_ = Page::Help;
  explain("Back to Help & Info.");
  heading("Game setup");
  note("Silver Dawn sets the game up from your ROM once: it translates the game's code to C++ and compiles it for "
       "this computer, so that the game runs natively.");
  ImGui::Spacing();
  rom_line();
  ImGui::TextUnformatted(i18n::tr("What it needs:"));
  const auto requirement = [this](bool ok, const std::string& what, const std::string& detail) {
    ImGui::Bullet();
    ImGui::PushStyleColor(ImGuiCol_Text, colour(ok));
    ImGui::TextUnformatted(i18n::tr(what.c_str()));
    ImGui::PopStyleColor();
    if (!detail.empty()) {
      ImGui::Indent();
      note(detail);
      ImGui::Unindent();
    }
  };
  requirement(rom_check_.ok, rom_check_.ok ? "Your ROM" : "Your ROM: choose it on the Play page", "");
  requirement(builder_.has_value(), builder_ ? "The builder's files" : "The builder's files were not found",
              builder_ ? utf8(*builder_)
                       : "They come with Silver Dawn, in the folder \"builder\" next to the program.");
  const std::optional<Download> python = python_download();
  if (python_.found) {
    requirement(true, "Python " + python_.version, "");
  } else if (python) {
    requirement(true, i18n::trf("Python: {0} is fetched once and kept for the next setups", {python->what}),
                i18n::trf("{0} on this computer.", {python_.problem}));
  } else {
    requirement(false, python_.problem,
                "Install Python 3.10 or later, then check again.");
  }
  ImGui::Bullet();
  if (const std::string compiler = app_.settings.value(ui::key::kBuildCompiler); compiler.empty())
    ImGui::TextWrapped("%s", i18n::tr("The compiler: Zig, about 95 MB, fetched once and kept for the next setups."));
  else
    ImGui::TextWrapped(i18n::tr("The compiler: %s, as chosen in Settings, Advanced, Setup."), compiler.c_str());
  const bool running = building();
  ImGui::BeginDisabled(running);
  if (button("Check again")) check_tools();
  ImGui::EndDisabled();
  explain("Look again for what the setup needs.");

  ImGui::Spacing();
  ImGui::TextUnformatted(i18n::tr("The game set up:"));
  ImGui::SameLine();
  ImGui::TextWrapped("%s", library_.empty() ? "(no user data folder)" : utf8(library_).c_str());
  if (!library_.empty()) {
    if (small_button("Open the folder")) open_folder(library_.parent_path());
    explain("Open the folder the game set up is in.");
  }
  if (built_state_ == BuiltState::Ready) coloured(true, i18n::trf("Set up, and ready: {0}", {built_detail_}));
  else if (built_state_ != BuiltState::None) coloured(false, i18n::trf("Set up, but it cannot be used: {0}", {built_detail_}));

  ImGui::Spacing();
  draw_build_controls();
  draw_build_output();
}

std::string Launcher::music_pack_link() const {
  return app_.options.music_pack_url.empty() ? std::string(ui::kMusicPackLink) : app_.options.music_pack_url;
}

void Launcher::start_music_download() {
  const std::optional<std::string> url = ui::download_url(music_pack_link());
  if (!url || music_.busy()) return;
  std::string error;
  if (!music_.start(*url, std::string(ui::kMusicPackSha256), app_.user_data, error))
    log::warning("music", "the music pack: " + error);
}

bool Launcher::can_build() const {
  return rom_check_.ok && builder_ && (python_.found || python_download()) && !library_.empty() && !program_.empty();
}

void Launcher::start_town_builder(bool editors, bool story) {
  const std::optional<std::filesystem::path> program = story ? story_patch_ : town_builder_;
  if (!program || !rom_check_.ok || (town_process_ && town_process_->running())) return;
  // A story patch is made from the unchanged ROM of the player's release
  // (it is played on from the original's save): that one, where it is known.
  std::filesystem::path rom = rom_;
  if (story)
    if (const std::optional<std::filesystem::path> clean = clean_rom_of(ui::release_of_game(game_code_))) rom = *clean;
  town_process_ = std::make_unique<ChildProcess>();
  std::string error;
  town_started_ = std::filesystem::file_time_type::clock::now();
  town_rom_.reset();
  town_source_ = rom;
  town_source_code_ = rom == rom_ ? code_id_ : (game_code_ == "BO5E" ? kAmericanReleaseCode : kReleaseCode);
  // The town builder saves the ROM it writes as a browser download, or next
  // to the ROM it opened.
  town_folders_ = {rom.parent_path(), program->parent_path()};
  if (const char* downloads = SDL_GetUserFolder(SDL_FOLDER_DOWNLOADS); downloads != nullptr)
    town_folders_.push_back(from_utf8(downloads));
  // In the program's language (Silver Dusk knows German and English). For
  // the mod kit, after the ROM: a Silver Dusk that does not know --lang yet
  // opens the ROM all the same (one that is locked takes a first argument
  // with "--" for a tool of its own). The editors are asked for as Silver
  // Dusk takes them: --editor --lang <de|en> <rom>.
  // The Story Patch knows the program's five languages.
  const i18n::Language language = i18n::language();
  const char* lang = language == i18n::Language::German ? "de" : "en";
  if (story)
    lang = language == i18n::Language::German    ? "de"
           : language == i18n::Language::Italian ? "it"
           : language == i18n::Language::French  ? "fr"
           : language == i18n::Language::Spanish ? "es"
                                                 : "en";
  const std::vector<std::string> args =
      editors ? std::vector<std::string>{utf8(*program), "--editor", "--lang", lang, utf8(rom)}
              : std::vector<std::string>{utf8(*program), utf8(rom), "--lang", lang};
  if (!town_process_->start(args, false, error)) {
    town_process_.reset();
    log::warning("launcher", "Silver Dusk could not be started: " + error);
    return;
  }
  log::info("launcher", std::string(story ? "Silver Dawn Story Patch" : "Silver Dusk") + " started with " + utf8(rom) +
                            (editors ? ", its editors" : story ? "" : ", its mod kit") +
                            " (--lang " + lang + ")");
}

void Launcher::check_town_rom() {
  if (!rom_check_.ok || !town_builder_ || rebuilding() || rebuild_checked_.contains(rom_)) return;
  // Only a ROM of the mod kit (on Windows, a file open here could not be
  // replaced by the ROM it writes: is_silver_dusk_rom has closed it).
  if (!is_silver_dusk_rom(rom_)) return;
  rebuild_checked_.insert(rom_);
  rebuild_process_ = std::make_unique<ChildProcess>();
  std::string error;
  if (!rebuild_process_->start({utf8(*town_builder_), "--rebuild-if-old", utf8(rom_)}, false, error)) {
    rebuild_process_.reset();
    log::warning("launcher", "the town builder could not look at the town ROM: " + error);
    return;
  }
  rebuild_rom_ = rom_;
  rebuild_code_ = code_id_;
  rebuild_result_.clear();
  log::info("launcher", "the town builder looks whether " + utf8(rom_) + " is to be built again");
}

void Launcher::poll_rebuild() {
  if (!rebuild_process_) return;
  std::string outcome;
  rebuild_process_->poll([&](std::string_view line) {
    log::info("town builder", std::string(line));
    if (line.starts_with("REBUILD ")) outcome = std::string(line.substr(8));
  });
  if (outcome.empty() && !rebuild_process_->ended()) return;
  if (outcome.empty() && rebuild_process_->ended()) outcome = "error (it ended without saying so)";
  rebuild_process_.reset();
  if (outcome == "current") return;
  if (outcome == "rebuilt") {
    log::info("launcher", "the town ROM was built again with the newer town builder");
    const std::uint32_t before = rebuild_code_;
    const std::string name = utf8(rebuild_rom_.filename());
    rebuild_checked_.insert(rebuild_rom_);
    if (rom_ == rebuild_rom_) {
      choose_rom(rebuild_rom_);
      // The game goes on with the save of the town as it was.
      if (rom_check_.ok && before != code_id_) take_over_save(before, name);
      build_if_needed();
    }
    rebuild_failed_ = false;
    rebuild_result_ = i18n::tr("Your mod was adapted to the newer Silver Dusk; your save goes on with it.");
    return;
  }
  rebuild_failed_ = true;
  rebuild_result_ = outcome == "nobase"
                        ? i18n::tr("Your mod could not be adapted to the newer Silver Dusk: the ROM it was made from "
                                   "was not found. Open that ROM once in Silver Dusk.")
                        : i18n::tr("Your mod could not be adapted to the newer Silver Dusk; see the log.");
  log::warning("launcher", "building the town ROM again: " + outcome);
}

void Launcher::poll_town_builder() {
  if (town_process_) town_process_->poll([](std::string_view line) { log::info("town builder", std::string(line)); });
  if (town_folders_.empty()) return;
  // Once a second: the newest .nds written in its folders since it started,
  // once it has been written whole (unchanged for two seconds).
  const std::uint64_t now = SDL_GetTicks();
  if (town_checked_at_ != 0 && now - town_checked_at_ < 1000) return;
  town_checked_at_ = now;
  std::filesystem::file_time_type newest_time{};
  const std::optional<std::filesystem::path> newest =
      // The ROM it opened counts too: written again, it is the mod changed.
      newest_rom_written(town_folders_, {}, town_started_, std::filesystem::file_time_type::clock::now(),
                         std::chrono::seconds(2), &newest_time);
  if (newest && newest != town_rom_ && !building()) {
    town_rom_ = newest;
    town_started_ = newest_time;  // A later one is taken too.
    log::info("launcher", "Silver Dusk's mod kit wrote " + utf8(*newest) + ": taken");
    const std::optional<std::uint32_t> source = town_source_code_;
    const std::string source_name = utf8(town_source_.filename());
    take_file(*newest);
    // The game goes on: what was played with the ROM it was made from is
    // played on with it, when it has no save of its own yet.
    if (source && rom_check_.ok && *source != code_id_) take_over_save(*source, source_name);
  }
}


void Launcher::draw_mods() {
  const float em = ImGui::GetFontSize();
  if (!rom_check_.ok) {
    menu::begin_card(look(), menu::Card::Paper);
    rom_line();
    menu::end_card(look());
  }
  // Playing a mod and making one side by side, where there is room.
  const float room = ImGui::GetContentRegionAvail().x;
  const bool beside = look() != nullptr && room >= em * 30;
  const float width = beside ? std::floor((room - em) / 2) : room;
  const ImGuiChildFlags flags = ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_NavFlattened;
  const ImGuiWindowFlags window = ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar;
  ImGui::BeginChild("play a mod", ImVec2(width, 0), flags, window);
  menu::begin_card(look(), menu::Card::Paper);
  menu::title(look(), "Play a mod");
  ImGui::TextWrapped("%s", i18n::tr("Choose a patch (.xdelta) or a mod package (.sdmod), or drop it on this window: "
                                    "Silver Dawn makes the mod from your ROM with it, sets it up and plays it."));
  ImGui::BeginDisabled(!rom_check_.ok || dialog_open() || building() || rebuilding());
  if (button("Choose a patch...")) choose_file(true);
  ImGui::EndDisabled();
  explain("Choose a mod's patch (.xdelta) or its package (.sdmod, with the patches for the European and the American "
          "ROM): the one for your ROM is taken.");
  if (!patch_result_.empty()) menu::result(look(), !patch_failed_, patch_result_);
  draw_patch_rom_button();
  menu::end_card(look());
  ImGui::EndChild();
  if (beside) ImGui::SameLine(0.0f, em);

  ImGui::BeginChild("make a mod", ImVec2(width, 0), flags, window);
  menu::begin_card(look(), menu::Card::Paper);
  menu::title(look(), "Make a mod");
  ImGui::TextWrapped("%s", i18n::tr("Opens Silver Dusk's mod kit with your ROM: towns, places, people, missions. The ROM "
                                    "of the finished mod is taken here by itself, set up and played."));
  if (!town_builder_) {
    if (program_.empty())
      menu::result(look(), false, "Silver Dusk's mod kit was not found: put SilverDusk.exe next to the program.");
    else
      menu::result(look(), false,
                   i18n::trf("Silver Dusk's mod kit was not found: put SilverDusk.exe next to the program ({0}).",
                             {utf8(program_.parent_path())}));
  } else {
    const bool running = town_process_ && town_process_->running();
    ImGui::BeginDisabled(!rom_check_.ok || running || building() || rebuilding());
    if (button(running ? "Silver Dusk is open" : "Open in the mod kit")) start_town_builder(false);
    explain("Open this ROM in Silver Dusk's mod kit. The ROM it writes is taken here, set up for this computer, "
            "and then played.");
    {
      const float next = ImGui::CalcTextSize(i18n::tr("Open the editors")).x + em * 2.2f;
      ImGui::SameLine();
      if (ImGui::GetContentRegionAvail().x < next) ImGui::NewLine();
    }
    if (button("Open the editors")) start_town_builder(true);
    explain("Open this ROM straight in Silver Dusk's editors. The ROM they write is taken here as the mod kit's is.");
    if (story_patch_) {
      if (button("Open the Story Patch")) start_town_builder(false, true);
      explain("Open Silver Dawn Story Patch, the story builder, with your unchanged ROM: scenes, people and items for "
              "Dark Dawn's places, played on from your save of the original game.");
    }
    ImGui::EndDisabled();
    if (town_rom_)
      menu::result(look(), true, i18n::trf("The mod kit wrote {0}: it is the chosen game now.", {utf8(town_rom_->filename())}));
    menu::small_text(look(), "The mod's ROM is looked for in your downloads, next to the ROM and next to Silver Dusk. "
                             "One saved anywhere else can be dropped on this window instead.");
  }
  menu::end_card(look());
  ImGui::EndChild();

  if (!installed_mods_.empty()) {
    menu::begin_card(look(), menu::Card::Paper);
    menu::title(look(), "Installed mods");
    draw_installed_mods();
    menu::end_card(look());
  }

  menu::begin_card(look(), menu::Card::Paper);
  menu::title(look(), "My games");
  draw_known_games();
  menu::end_card(look());
}

void Launcher::draw_installed_mods() {
  const ModUpdateCheck& check = app_.mod_update;
  int index = 0;
  for (const ui::InstalledMod& mod : installed_mods_) {
    ImGui::PushID(index++);
    menu::label(look(), i18n::trf("{0} {1} (for the {2} ROM)", {mod.name, mod.version, mod.release}).c_str());
    const bool updating = mod_updating_ && mod_updating_->installed.id == mod.id && mod_updating_->installed.release == mod.release;
    if (updating) {
      // Its Update button, turned into the bar.
      menu::Running run;
      run.running = true;
      run.text = i18n::tr("Downloading...");
      menu::progress_button(look(), "Update", ImVec2(0, 0), run, 0.0f, menu::ButtonKind::Gold, true);
    } else if (const ui::ModUpdateFound* found = check.found_for(mod.id, mod.release)) {
      menu::small_text(look(), i18n::trf("Update for {0}: {1} to {2}", {mod.name, mod.version, found->manifest.version}).c_str());
      ImGui::BeginDisabled(app_.mod_download.busy() || building() || rebuilding());
      menu::Running run;
      run.failed = mod_update_failed_;
      if (menu::progress_button(look(), "Update", ImVec2(0, 0), run, 0.0f, menu::ButtonKind::Gold, true))
        start_mod_update(*found);
      ImGui::EndDisabled();
      explain("Downloads the mod's new version, applies it to your unchanged ROM and sets it up. Your save of the mod "
              "goes on with it; a copy of it is kept first.");
    }
    if (mod.kind == "story") {
      std::error_code ec;
      const std::filesystem::path own = mod_save_path(mod);
      const bool has_own = !own.empty() && std::filesystem::is_regular_file(own, ec);
      const bool original = std::filesystem::is_regular_file(original_save_path(mod.release), ec);
      ImGui::BeginDisabled(!original || own.empty() || building() || rebuilding());
      if (button(has_own ? "Start again from my save of the original game" : "Continue from my save of the original game"))
        continue_from_original(mod);
      ImGui::EndDisabled();
      explain(has_own ? "A story patch: its save becomes a copy of your save of the original game again; its own save is "
                        "copied aside first."
                      : "A story patch: it goes on from a copy of your save of the original game (never of a mod's). The "
                        "original keeps its own.");
      if (!original) menu::small_text(look(), "No save of the original game yet: play the original first.");
    }
    ImGui::PopID();
  }
  if (!save_result_.empty() && page_ == Page::Mods && installed_mods_.size() > 0 &&
      std::any_of(installed_mods_.begin(), installed_mods_.end(), [](const ui::InstalledMod& m) { return m.kind == "story"; }))
    menu::result(look(), !save_failed_, save_result_);
  if (!mod_update_result_.empty()) menu::result(look(), !mod_update_failed_, mod_update_result_);
  const bool sources = std::any_of(installed_mods_.begin(), installed_mods_.end(),
                                   [](const ui::InstalledMod& m) { return !m.update.empty(); });
  if (!sources) return;
  const bool checking = check.state() == ModUpdateCheck::State::Checking;
  if (menu::begin_handoff(look(), "mod answers", !checking, 1) && check.state() == ModUpdateCheck::State::Done) {
    if (check.found().empty()) menu::small_text(look(), "The mods are up to date.");
    if (!check.problems().empty())
      menu::small_text(look(), i18n::trf("{0} of them could not be asked (the log says why).",
                                         {std::to_string(check.problems().size())}).c_str());
  }
  menu::end_handoff();
  menu::Running run;
  run.running = checking;
  run.failed = check.state() == ModUpdateCheck::State::Done && !check.problems().empty();
  run.text = i18n::tr("Asking the mods' sources...");
  if (menu::progress_button(look(), "Check the mods for updates", ImVec2(0, 0), run))
    app_.mod_update.start(installed_mods_, app_.options.mod_test_local);
  explain("Ask the sources of the installed mods whether a newer version is out. Nothing is downloaded until you "
          "click Update.");
}

const ui::InstalledMod* Launcher::story_patch_of(const std::filesystem::path& rom) const {
  for (const ui::InstalledMod& mod : installed_mods_)
    if (mod.kind == "story" && mod.rom == rom) return &mod;
  return nullptr;
}

std::filesystem::path Launcher::original_save_path(const std::string& release) const {
  if (app_.user_data.empty()) return {};
  return app_.user_data / "saves" /
         (release == "US" ? save_file_name("BO5E", kAmericanReleaseCode) : save_file_name("BO5P", kReleaseCode));
}

std::filesystem::path Launcher::mod_save_path(const ui::InstalledMod& mod) const {
  if (app_.user_data.empty()) return {};
  for (const KnownGame& game : games_)
    if (game.rom == mod.rom)
      return app_.user_data / "saves" / game_save_file_name(game.game_code, game.code_id, game.mod, game.rom);
  return {};
}

void Launcher::continue_from_original(const ui::InstalledMod& mod) {
  const std::filesystem::path from = original_save_path(mod.release), to = mod_save_path(mod);
  const auto refuse = [&](const char* text, std::initializer_list<std::string_view> arguments) {
    save_failed_ = true;
    save_result_ = i18n::trf(text, arguments);
    log::warning("launcher", i18n::fill(text, arguments));
  };
  std::vector<std::uint8_t> bytes;
  {
    std::ifstream in(from, std::ios::binary);
    if (in) bytes.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  }
  if (to.empty() || bytes.empty()) {
    refuse("There is no save of the original game ({0}) to go on from yet: play the original first.", {mod.release});
    return;
  }
  if (const std::string problem = ui::original_save_problem(bytes); !problem.empty()) {
    refuse("The save of the original game cannot be taken for the story patch {0}: {1}. A story patch goes on only "
           "from a save of the unchanged game.",
           {mod.name, problem});
    return;
  }
  std::error_code ec;
  if (std::filesystem::exists(to, ec)) {
    std::string error;
    const std::size_t copied = back_up_mod_save(app_.user_data, utf8(to.filename()), mod.id, mod.version, error);
    log::info("launcher", std::to_string(copied) + " save files of " + mod.name + " copied aside" + (error.empty() ? "" : ": " + error));
    if (!error.empty()) {
      refuse("The save of {0} could not be copied aside: {1}.", {mod.name, error});
      return;
    }
  }
  std::filesystem::create_directories(to.parent_path(), ec);
  if (!std::filesystem::copy_file(from, to, std::filesystem::copy_options::overwrite_existing, ec) || ec) {
    refuse("The save of {0} could not be copied aside: {1}.", {mod.name, ec.message()});
    return;
  }
  // The keeper's copy of the patch's save of before is no longer its.
  std::filesystem::remove(to.string() + ".backup", ec);
  constexpr const char* kTaken = "The story patch {0} goes on from your save of the original game; the original keeps its own.";
  save_failed_ = false;
  save_result_ = i18n::trf(kTaken, {mod.name});
  log::info("launcher", i18n::fill(kTaken, {mod.name}) + " (" + utf8(from) + " to " + utf8(to) + ")");
  games_read_ = false;
  if (mod.rom == rom_) read_save(game_code_);
}

void Launcher::draw_known_games() {
  namespace colour = menu::colour;
  // The saves, read again when the page is opened and after a change.
  if (!games_read_) {
    game_saves_.clear();
    for (const KnownGame& game : games_) {
      std::error_code ec;
      if (!std::filesystem::is_regular_file(game.rom, ec)) continue;
      std::optional<ui::SaveSummary> summary;
      if (!app_.user_data.empty()) {
        std::ifstream in(app_.user_data / "saves" / game_save_file_name(game.game_code, game.code_id, game.mod, game.rom),
                         std::ios::binary);
        if (in) {
          const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
          summary = ui::read_save_summary(bytes);
        }
      }
      game_saves_[game.rom] = summary;
    }
    games_read_ = true;
  }
  const auto save_of = [&](const KnownGame& game) {
    return app_.user_data.empty() ? std::filesystem::path()
                                  : app_.user_data / "saves" / game_save_file_name(game.game_code, game.code_id, game.mod, game.rom);
  };
  const auto has_save = [&](const KnownGame& game) {
    const auto found = game_saves_.find(game.rom);
    return found != game_saves_.end() && found->second.has_value();
  };
  if (game_saves_.empty()) {
    menu::small_text(look(), "The games you choose are listed here, the original and each mod, each with a save of its own.");
    return;
  }
  const float em = ImGui::GetFontSize();
  for (std::size_t i = 0; i < games_.size(); ++i) {
    const KnownGame game = games_[i];
    if (!game_saves_.contains(game.rom)) continue;  // Its file is gone.
    ImGui::PushID(static_cast<int>(i));
    const bool chosen = rom_check_.ok && game.rom == rom_;
    menu::begin_card(look(), chosen ? menu::Card::ListChosen : menu::Card::List);
    // What can be done with it, on the right: taking a save over, choosing it.
    std::vector<const KnownGame*> others;
    if (!has_save(game))
      for (const KnownGame& other : games_)
        if (other.rom != game.rom && other.game_code == game.game_code && has_save(other)) others.push_back(&other);
    const char* take = i18n::tr("Take over a save from...");
    const char* choose = i18n::tr(chosen ? "chosen" : "Choose");
    const float pad = ImGui::GetStyle().FramePadding.x * 2 + em * 1.6f;
    const float buttons = ImGui::CalcTextSize(choose).x + pad + (others.empty() ? 0.0f : ImGui::CalcTextSize(take).x + pad + em * 0.5f);
    const float right = ImGui::GetContentRegionMax().x;
    const float text_room = std::max(em * 6, right - ImGui::GetCursorPosX() - buttons - em * 1.6f);
    if (look() != nullptr) {
      const ImVec2 at = ImGui::GetCursorScreenPos();
      menu::diamond(ImGui::GetWindowDrawList(), ImVec2(at.x + em * 0.4f, at.y + ImGui::GetTextLineHeight() * 0.75f),
                    em * 0.3f, ImGui::GetColorU32(chosen ? colour::kGold : colour::kPaperEdge));
      ImGui::Dummy(ImVec2(em * 0.8f, 0));
      ImGui::SameLine(0.0f, em * 0.6f);
    }
    ImGui::BeginGroup();
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + text_room);
    menu::label(look(), game_name(game).c_str());
    menu::small_text(look(), (save_line(game) + "   " + utf8(game.rom.filename())).c_str());
    ImGui::PopTextWrapPos();
    ImGui::EndGroup();
    const float row_middle = (ImGui::GetItemRectMin().y + ImGui::GetItemRectMax().y) / 2;
    ImGui::SameLine(std::max(ImGui::GetCursorPosX() + em, right - buttons));
    ImGui::SetCursorScreenPos(ImVec2(ImGui::GetCursorScreenPos().x, row_middle - ImGui::GetFrameHeight() / 2));
    ImGui::BeginDisabled(building() || rebuilding());
    // A game with no save yet can take one over from another of the same
    // game (a copy: that one keeps its own).
    if (!others.empty()) {
      if (menu::choice_button(look(), "Take over a save from...", false)) menu::open_popup("take over");
      explain("This game has no save yet: start it with a copy of another game's save. That game keeps its own.");
      if (menu::begin_popup("take over")) {
        for (const KnownGame* other : others) {
          if (!ImGui::Selectable((game_name(*other) + ": " + save_line(*other)).c_str())) continue;
          std::string error;
          const std::string from = game_name(*other);
          // A story patch goes on only from the original game's save.
          if (const ui::InstalledMod* story = story_patch_of(game.rom)) {
            const bool original = !other->mod && ((other->code_id == kReleaseCode && other->game_code == "BO5P") ||
                                                  (other->code_id == kAmericanReleaseCode && other->game_code == "BO5E"));
            if (!original) {
              save_failed_ = true;
              save_result_ = i18n::trf("The story patch {0} cannot go on from the save of {1}: that is a mod with places, "
                                       "missions and story flags of its own, which would collide with the patch's. Only a "
                                       "save of the original game can be taken.",
                                       {story->name, from});
              log::warning("launcher", "save not taken over: " + from + " is a mod, " + story->name + " a story patch");
              games_read_ = false;
              continue;
            }
            continue_from_original(*story);
            continue;
          }
          if (take_over_save_file(save_of(*other), save_of(game), error)) {
            save_failed_ = false;
            save_result_ = i18n::trf("The save of {0} is taken over; that game keeps its own as it was.", {from});
            log::info("launcher", "save taken over: " + utf8(save_of(*other)) + " to " + utf8(save_of(game)));
            if (game.rom == rom_) read_save(game_code_);
          } else {
            save_failed_ = true;
            save_result_ = i18n::trf("The save of {0} could not be taken over: {1}.", {from, error});
            log::warning("launcher", "save not taken over: " + error);
          }
          games_read_ = false;
        }
        menu::end_popup();
      }
      ImGui::SameLine(0.0f, em * 0.5f);
    }
    if (chosen) {
      ImGui::AlignTextToFramePadding();
      ImGui::PushFont(app_.gui.outlined_font(), 0.0f);
      ImGui::TextColored(look() != nullptr ? colour::kBlue : ImGui::GetStyleColorVec4(ImGuiCol_Text), "%s", choose);
      ImGui::PopFont();
    } else if (menu::choice_button(look(), "Choose", false)) {
      log::info("launcher", "chosen from the games known: " + utf8(game.rom));
      rom_asked_ = game.rom;
      games_read_ = false;
    }
    ImGui::EndDisabled();
    explain(chosen ? "The game chosen: Play starts it." : "Choose this game: Play then starts it, with its own save.");
    menu::end_card(look());
    ImGui::PopID();
  }
  if (!save_result_.empty()) menu::result(look(), !save_failed_, save_result_);
}

namespace {

// A step of the build as the builder names it, in the player's language.
std::string step_shown(const std::string& name) {
  constexpr std::string_view kCompiling = "Compiling it (", kFiles = " files)";
  if (name.size() > kCompiling.size() + kFiles.size() && name.starts_with(kCompiling) && name.ends_with(kFiles))
    return i18n::trf("Compiling it ({0} files)",
                     {std::string_view(name).substr(kCompiling.size(), name.size() - kCompiling.size() - kFiles.size())});
  return i18n::tr(name);
}

}  // namespace

void Launcher::draw_build_controls() {
  const bool running = building();
  const bool can = can_build();
  const float em = ImGui::GetFontSize();
  // The button turns into the setup's bar while it runs, with Stop beside
  // it; then a tick, or a shake when it failed.
  menu::Running run;
  run.running = running;
  run.failed = build_failed_;
  if (running) {
    const bool fetching = fetch_ != nullptr && build_ == nullptr;
    if (fetching) run.text = i18n::tr("Getting Python for the setup");
    else if (progress_.steps() == 0) run.text = i18n::tr("Starting");
    else {
      run.fraction = static_cast<float>(progress_.fraction());
      run.text = i18n::trf("Step {0} of {1}: {2}", {std::to_string(progress_.step()), std::to_string(progress_.steps()),
                                                   step_shown(progress_.step_name())}) +
                 "   " + std::to_string(static_cast<int>(run.fraction * 100.0f + 0.5f)) + " %";
    }
  }
  const char* label = built_state_ != BuiltState::None ? "Set it up again###build" : "Set up the game###build";
  const float stop_width = std::max(em * 10, button_width("Stopping..."));
  ImGui::BeginDisabled(!running && !can);
  const bool start = menu::progress_button(look(), label, ImVec2(std::max(em * 10, button_width(label)), em * 2.2f), run,
                                           -(stop_width + ImGui::GetStyle().ItemSpacing.x));
  ImGui::EndDisabled();
  if (start) start_build();
  if (!running) {
    explain(can ? "Translate the game's code to C++ and compile it for this computer: some minutes."
                : "What the setup needs is not all here yet.");
    // What is missing, when it is not the ROM (that is said above).
    if (rom_check_.ok && !can) {
      if (!builder_) coloured(false, "The builder's files were not found: they come with Silver Dawn, in the folder "
                                     "\"builder\" next to the program.");
      else if (!python_.found && !python_download())
        coloured(false, i18n::trf("{0}: install Python 3.10 or later.", {python_.problem}));
      else coloured(false, "There is no folder for the game set up on this computer.");
    }
  } else {
    ImGui::SameLine();
    ImGui::BeginDisabled(stopping_);
    if (button(stopping_ ? "Stopping..." : "Stop", ImVec2(stop_width, em * 2.2f))) stop_build();
    ImGui::EndDisabled();
    explain("Stop the setup. It starts from the beginning the next time.");
    const std::uint64_t seconds = (SDL_GetTicks() - build_started_at_) / 1000;
    ImGui::TextDisabled("%" PRIu64 " min %02" PRIu64 " s", seconds / 60, seconds % 60);
  }
  if (!build_result_.empty()) {
    coloured(!build_failed_, build_result_);
    if (!library_.empty())
      note(i18n::trf("Everything the setup printed is in {0}.", {utf8(library_.parent_path() / "build.log")}));
  }
}

void Launcher::draw_build_output() {
  // On the Game setup page, once the setup has printed something.
  if (output_.empty()) return;
  ImGui::Spacing();
  heading("Setup log");
  // What is left of the page, but at least a dozen lines: the page scrolls.
  draw_log(std::max(ImGui::GetContentRegionAvail().y, ImGui::GetTextLineHeightWithSpacing() * 12));
}

void Launcher::draw_log(float height) {
  ImGui::BeginChild("output", ImVec2(0, height), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar);
  if (output_.empty()) ImGui::TextDisabled("%s", i18n::tr("What the setup does is shown here."));
  ImGuiListClipper clipper;
  clipper.Begin(static_cast<int>(output_.size()));
  while (clipper.Step())
    for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i)
      ImGui::TextUnformatted(output_[static_cast<std::size_t>(i)].c_str());
  if (scroll_to_end_) {
    ImGui::SetScrollHereY(1.0f);
    scroll_to_end_ = false;
  }
  ImGui::EndChild();
}

void Launcher::draw_update_now() {
  // Update now, turned into its bar while it downloads and unpacks; where
  // this program cannot update itself, the release's page.
  if (can_update()) {
    const SelfUpdate& update = app_.self_update;
    menu::Running run;
    run.running = update.busy();
    run.failed = update.state() == SelfUpdate::State::Failed;
    if (run.running) {
      run.fraction = update.state() == SelfUpdate::State::Downloading ? update.fraction() : -1.0f;
      run.text = i18n::tr(update.state() == SelfUpdate::State::Downloading ? "Downloading..." : "Unpacking...");
    }
    const float em = ImGui::GetFontSize();
    if (menu::progress_button(look(), "Update now###update now",
                              ImVec2(std::max(em * 12, button_width("Update now") + em * 1.5f), std::floor(em * 2.3f)), run,
                              0.0f, menu::ButtonKind::Gold, true))
      start_update();
    explain("Downloads the new version from GitHub, puts it in place of this one and starts it. Your saves, settings "
            "and the game set up stay.");
    if (update.state() == SelfUpdate::State::Failed)
      menu::result(look(), false, i18n::trf("The update failed: {0}.", {update.error()}));
    return;
  }
  if (button("Open its page") && !SDL_OpenURL(app_.update.result().latest.page.c_str()))
    log::warning("update", std::string("cannot open the browser: ") + SDL_GetError());
  explain("Open the release's page on GitHub, with its notes and its downloads.");
}

void Launcher::draw_setup_card() {
  const bool first = first_start_;
  const float em = ImGui::GetFontSize();
  const bool running = building();
  const bool can = can_build();
  const SetupCause cause =
      setup_cause(built_state_ == BuiltState::OtherVersion || release_state_ == BuiltState::OtherVersion,
                  built_state_ == BuiltState::Broken || release_state_ == BuiltState::Broken, code_changed_,
                  code_id_ != release_code_of(game_code_));
  ImGui::PushID("setup card");
  menu::begin_card(look(), menu::Card::Paper);
  menu::title(look(), "Setup");
  // Why, in a line, while it runs and while it is still to be done; and a
  // few words under it.
  ImGui::PushFont(nullptr, em * 1.15f);
  switch (cause) {
    case SetupCause::NewVersion:
      menu::label(look(), running ? "The game is being set up for the new version..."
                                  : "The game is set up again for the new version");
      break;
    case SetupCause::ChangedMod:
      menu::label(look(), running ? "The game is being set up for the changed mod..."
                                  : "The game is set up again for the changed mod");
      break;
    case SetupCause::Damaged:
      menu::label(look(), running ? "The game is being set up again..." : "The game is set up again");
      break;
    case SetupCause::NotYet:
      menu::label(look(), running ? "The game is being set up for this computer..."
                                  : "The game is set up once for this computer");
      break;
  }
  ImGui::PopFont();
  switch (cause) {
    case SetupCause::NewVersion:
      menu::small_text(look(), "Silver Dawn was updated, and the game's setup with it: it is done once more from your "
                               "ROM. Your saves, settings and mods stay as they are.");
      break;
    case SetupCause::ChangedMod:
      menu::small_text(look(), "The mod's code changed since you played it last: the game is set up once more from "
                               "its ROM. Your save goes on with it.");
      break;
    case SetupCause::Damaged:
      menu::small_text(look(), "The game set up before cannot be used: it is set up once more from your ROM.");
      break;
    case SetupCause::NotYet:
      menu::small_text(look(), "Silver Dawn translates the game's code from your ROM and compiles it for this "
                               "computer: some minutes, once.");
      break;
  }
  ImGui::Dummy(ImVec2(0, em * 0.15f));
  // A newer version: it may be better to have it first (it may set the game
  // up anyway).
  if (update_found() && !running) {
    menu::result(look(), true, i18n::trf("Silver Dawn {0} is out: you may want it before you set up the game.",
                                          {app_.update.result().latest.tag}));
    draw_update_now();
  }
  if (running) {
    // The step and the share done, the bar, then the time and Stop.
    const bool fetching = fetch_ != nullptr && build_ == nullptr;
    const float fraction = fetching ? 0.0f : static_cast<float>(progress_.fraction());
    std::string step = fetching                 ? std::string(i18n::tr("Getting Python for the setup"))
                       : progress_.steps() == 0 ? std::string(i18n::tr("Starting"))
                                                : i18n::trf("Step {0} of {1}: {2}", {std::to_string(progress_.step()),
                                                                                    std::to_string(progress_.steps()),
                                                                                    step_shown(progress_.step_name())});
    if (stopping_) step = i18n::tr("Stopping...");
    char percent[16];
    std::snprintf(percent, sizeof percent, "%d %%", static_cast<int>(fraction * 100.0f + 0.5f));
    // Measured in the labels' bold font.
    ImGui::PushFont(app_.gui.outlined_font(), 0.0f);
    const float percent_width = ImGui::CalcTextSize("100 %").x + em;
    ImGui::PopFont();
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + std::max(em * 4, ImGui::GetContentRegionAvail().x - percent_width));
    menu::label(look(), step.c_str());
    ImGui::PopTextWrapPos();
    ImGui::SameLine(std::max(ImGui::GetCursorPosX(), ImGui::GetContentRegionMax().x - percent_width + em * 0.2f));
    ImGui::PushTextWrapPos(-1.0f);  // The share on one line.
    menu::label(look(), percent);
    ImGui::PopTextWrapPos();
    menu::progress(look(), fetching || progress_.steps() == 0 ? -1.0f : fraction, std::floor(em * 0.65f));
    const std::uint64_t seconds = (SDL_GetTicks() - build_started_at_) / 1000;
    char took[16];
    std::snprintf(took, sizeof took, "%02" PRIu64, seconds % 60);
    menu::small_text(look(), (i18n::trf("{0} min {1} s so far", {std::to_string(seconds / 60), took}) + "  ·  " +
                              i18n::tr("Play is possible once it is done. It takes some minutes, once."))
                                 .c_str());
    ImGui::BeginDisabled(stopping_);
    if (button(stopping_ ? "Stopping..." : "Stop")) stop_build();
    ImGui::EndDisabled();
    explain("Stop the setup. It starts from the beginning the next time.");
  } else {
    if (!build_result_.empty()) menu::result(look(), !build_failed_, build_result_);
    if (can) {
      const char* label = build_failed_ || built_state_ != BuiltState::None ? "Set it up again" : "Set up the game";
      if (menu::gold_button(look(), label, ImVec2(std::max(em * 13, button_width(label) + em * 1.5f), std::floor(em * 2.6f)), true))
        start_build();
      explain("Translate the game's code to C++ and compile it for this computer: some minutes.");
    } else if (!builder_) {
      menu::result(look(), false, i18n::tr("The builder's files were not found: they come with Silver Dawn, in the folder "
                                           "\"builder\" next to the program."));
    } else if (!python_.found && !python_download()) {
      menu::result(look(), false, i18n::trf("{0}: install Python 3.10 or later.", {python_.problem}));
    } else {
      menu::result(look(), false, i18n::tr("There is no folder for the game set up on this computer."));
    }
    if (!can) {
      if (small_button("Game setup")) page_ = Page::Setup;
      explain("The game's setup, under Help & Info: what it needs, and what it printed.");
    }
    // The music pack with the setup, where it can be had and is not here yet.
    if (first && !music_.busy() && music_.state() != MusicDownload::State::Done && ui::download_url(music_pack_link())) {
      menu::toggle_switch(i18n::tr("Download the music pack too"), &music_with_build_);
      explain("Download the music pack from Google Drive while the game is set up, into the music folder (not "
              "if it has music in it already). It can also be downloaded later, in Settings, Sound.");
    }
  }
  if (music_.busy())
    menu::small_text(look(), i18n::trf("The music pack is downloaded too: {0} MB so far.",
                                       {std::to_string(music_.received() / (1024 * 1024))})
                                 .c_str());
  else if (music_.state() == MusicDownload::State::Failed)
    menu::result(look(), false, i18n::trf("The music pack could not be downloaded: {0}.", {music_.error()}));
  // Everything the setup printed, behind Details.
  if (running || !output_.empty()) {
    if (running) ImGui::SameLine();
    if (small_button(show_log_ ? "Hide details" : "Details")) show_log_ = !show_log_;
    explain("Everything the setup prints, line by line.");
    if (show_log_) {
      draw_log(std::floor(ImGui::GetTextLineHeightWithSpacing() * 9));
      const std::filesystem::path log_file =
          (build_library_.empty() ? library_ : build_library_).parent_path() / "build.log";
      if (!library_.empty()) menu::small_text(look(), i18n::trf("Everything the setup printed is in {0}.", {utf8(log_file)}).c_str());
    }
  }
  menu::end_card(look());
  ImGui::PopID();
}

bool Launcher::update_found() const {
  return app_.update.state() == UpdateCheck::State::Done && app_.update.result().kind == ui::UpdateResult::Newer;
}

void Launcher::draw_help() {
  menu::begin_card(look(), menu::Card::Paper);
  heading("Version and updates");
  ImGui::TextWrapped(i18n::tr("This version: %s"), BD_VERSION);
  const ui::UpdateResult& result = app_.update.result();
  if (menu::begin_handoff(look(), "answer", app_.update.state() != UpdateCheck::State::Checking, 1)) switch (app_.update.state()) {
    case UpdateCheck::State::Idle: note("Not checked yet."); break;
    case UpdateCheck::State::Checking: break;
    case UpdateCheck::State::Failed: coloured(false, i18n::trf("The check failed: {0}.", {app_.update.error()})); break;
    case UpdateCheck::State::Done:
      switch (result.kind) {
        case ui::UpdateResult::Newer:
          coloured(true, i18n::trf("Silver Dawn {0} is out.", {result.latest.tag}));
          break;
        case ui::UpdateResult::UpToDate: coloured(true, "This is the newest version."); break;
        case ui::UpdateResult::NotRelease:
          note(i18n::trf("This is a build from the source tree, not a release. The newest release is {0}.", {result.latest.tag}));
          break;
        case ui::UpdateResult::NoRelease: note("No release is out yet."); break;
        case ui::UpdateResult::Unreadable: break;
      }
      break;
  }
  menu::end_handoff();
  note("Updating: the card under the pages, on the left.");
  if (!whats_new_view().sections.empty()) {
    if (button("Changes in this version")) page_ = Page::WhatsNew;
    explain("The list of what changed in this version, as shown after an update.");
  }
  const bool found = app_.update.state() == UpdateCheck::State::Done && result.kind != ui::UpdateResult::NoRelease &&
                     result.kind != ui::UpdateResult::Unreadable;
  if (found && result.kind != ui::UpdateResult::UpToDate) {
    draw_update_now();
    beside("Check now");
  }
  menu::Running check;
  check.running = app_.update.state() == UpdateCheck::State::Checking;
  check.failed = app_.update.state() == UpdateCheck::State::Failed;
  check.text = i18n::tr("Asking GitHub...");
  if (menu::progress_button(look(), "Check now", ImVec2(0, 0), check)) app_.update.start();
  explain("Ask GitHub now whether a newer version is out.");
  beside("All releases");
  if (button("All releases")) {
    if (!SDL_OpenURL(std::string(ui::kReleasesPage).c_str()))
      log::warning("update", std::string("cannot open the browser: ") + SDL_GetError());
  }
  explain("Open the list of Silver Dawn's releases on GitHub.");
  note("Whether it is asked at each start: Settings, Program, Check for updates.");
  menu::end_card(look());

  menu::begin_card(look(), menu::Card::Paper);
  heading("Problems");
  note("Each run writes a log of what happened; attach it when you report a problem.");
  if (button("Report a problem")) {
    const bool built = app_.translated_build ||
                       (built_state_ == BuiltState::Ready && app_.settings.toggle(ui::key::kPlayBuilt));
    app_.report.code = built ? "The built game" : "The interpreter";
    report_problem(app_);
  }
  explain("Open the form for a problem report on GitHub, filled in with this computer and version, and the "
          "log folder. Attach the log; never the ROM, saves or other game files.");
  const std::filesystem::path file = log::file_path();
  if (!file.empty()) {
    beside("Open the log folder");
    if (button("Open the log folder")) open_folder(file.parent_path());
    explain("Open the folder the logs are in. The newest log is this run's.");
    note(i18n::trf("This run's log: {0}", {utf8(file)}));
  } else {
    coloured(false, "This run has no log file.");
  }
  menu::end_card(look());

  menu::begin_card(look(), menu::Card::Paper);
  heading("Advanced");
  note("How the game is set up on this computer, and tools to find out what is slow or wrong.");
  if (!app_.translated_build) {
    if (button("Game setup")) page_ = Page::Setup;
    explain("What setting up the game needs, the game set up, and setting it up again.");
    beside("Debug");
  }
  if (button("Debug")) page_ = Page::Debug;
  explain("The frame log, the frame overlay and other tools to find out what is slow or wrong.");
  menu::end_card(look());
}

void Launcher::draw_whats_new() {
  const float em = ImGui::GetFontSize();
  const ui::WhatsNewPlan plan = whats_new_view();
  const bool listed = whats_new_listed();
  // The list on a card of parchment, scrolled; below it the button that
  // clicks the page away (after an update) or goes back to Help & Info.
  const float button_height = std::floor(em * 2.6f);
  const float list_height = std::max(em * 6, ImGui::GetContentRegionAvail().y - button_height - em * 0.6f -
                                                 ImGui::GetStyle().ItemSpacing.y * 2);
  ImGui::BeginChild("whats new", ImVec2(0, list_height), ImGuiChildFlags_NavFlattened,
                    ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
  begin_paper("changes");
  menu::title(look(), "What's new");
  ImGui::PushFont(nullptr, em * 1.3f);
  menu::label(look(), i18n::trf("Silver Dawn {0}", {ui::shown_version(BD_VERSION)}).c_str());
  ImGui::PopFont();
  const std::string& before = app_.whats_new.before;
  if (app_.whats_new.plan.show && !before.empty() && plan.sections.size() > 1)
    menu::small_text(look(), i18n::trf("Everything that changed since {0}, the version you had before ({1} versions).",
                                       {ui::shown_version(before), std::to_string(plan.sections.size())}).c_str());
  else if (app_.whats_new.plan.show && !before.empty())
    menu::small_text(look(), i18n::trf("What changed since {0}, the version you had before.",
                                       {ui::shown_version(before)}).c_str());
  else
    menu::small_text(look(), "What changed in this version.");
  // The notes written for players, in the player's language where there
  // are some; what has none in it is in English, and the page says so.
  const i18n::Language shown = i18n::language();
  const char* code = shown == i18n::Language::German    ? "de"
                     : shown == i18n::Language::Italian ? "it"
                     : shown == i18n::Language::French  ? "fr"
                     : shown == i18n::Language::Spanish ? "es"
                                                        : "en";
  const std::vector<std::string> languages = ui::notes_languages(
      code, i18n::system_languages(), app_.settings.choice(ui::key::kProgramLanguage) == "auto");
  if (shown != i18n::Language::English && plan.some_in_english(languages))
    menu::small_text(look(), "Changes without a text in your language are listed in English.");
  const struct {
    ui::ChangeKind kind;
    const char* name;
  } groups[] = {{ui::ChangeKind::New, "New"}, {ui::ChangeKind::Better, "Better"}, {ui::ChangeKind::Fixed, "Fixed"}};
  const ImU32 mark = ImGui::GetColorU32(menu::colour::kPaperEdge);
  for (const auto& group : groups) {
    const std::vector<ui::Change> changes = plan.changes(group.kind, languages);
    if (changes.empty()) continue;
    ImGui::Dummy(ImVec2(0, em * 0.35f));
    menu::title(look(), group.name);
    for (const ui::Change& change : changes) {
      // A ◆ before each, the text wrapped beside it.
      const ImVec2 at = ImGui::GetCursorScreenPos();
      menu::diamond(ImGui::GetWindowDrawList(), ImVec2(at.x + em * 0.45f, at.y + em * 0.55f), em * 0.22f, mark);
      ImGui::SetCursorScreenPos(ImVec2(at.x + em * 1.1f, at.y));
      ImGui::PushTextWrapPos(0.0f);
      ImGui::PushStyleColor(ImGuiCol_Text, look() != nullptr ? menu::colour::kInk : ImGui::GetStyleColorVec4(ImGuiCol_Text));
      ImGui::TextUnformatted(change.text);
      ImGui::PopStyleColor();
      ImGui::PopTextWrapPos();
    }
  }
  if (plan.sections.empty()) note("This version has no list of its changes.");
  end_paper();
  ImGui::EndChild();
  ImGui::Dummy(ImVec2(0, em * 0.1f));
  if (listed) {
    // Got it: the page is gone for this run, and the game is on the Play page.
    if (menu::gold_button(look(), "Got it", ImVec2(em * 10, button_height), false)) {
      log::info("whats new", "clicked away");
      app_.whats_new.dismissed = true;
      page_ = Page::Play;
    }
    explain("Closes this list and goes on to the Play page; Help & Info shows it again.");
    ImGui::SameLine();
  } else {
    if (button("Back", ImVec2(0, button_height))) page_ = Page::Help;
    explain("Back to Help & Info.");
    ImGui::SameLine();
  }
  if (button("All releases", ImVec2(0, button_height))) {
    if (!SDL_OpenURL(std::string(ui::kReleasesPage).c_str()))
      log::warning("update", std::string("cannot open the browser: ") + SDL_GetError());
  }
  explain("Open the list of Silver Dawn's releases on GitHub.");
}

void Launcher::draw_toggle(std::string_view key, std::initializer_list<std::string_view> columns) {
  const platform::SettingDef* def = app_.settings.find(key);
  if (def == nullptr) return;
  ImGui::PushID(def->key.c_str());
  bool on = app_.settings.toggle(key);
  bool clicked = false;
  if (look() != nullptr) {
    ImGui::AlignTextToFramePadding();
    menu::label(look(), def->label.c_str());
    explain(def->help.c_str());
    // The buttons of each switch one under the other, unless its label is longer.
    // The buttons of the page's switches one under the other, after the
    // longest label (drawn in the outlined font).
    ImGui::PushFont(app_.gui.outlined_font(), 0.0f);
    float widest = 0.0f;
    for (std::string_view k : columns) {
      if (const platform::SettingDef* d = app_.settings.find(k)) widest = std::max(widest, ImGui::CalcTextSize(i18n::tr(d->label.c_str())).x);
    }
    // On and Off (in the bold font, as chosen) must fit before the card's
    // edge: with a longer translation the column moves left, and a label
    // that reaches past it has its buttons on the next line.
    const float em = ImGui::GetFontSize();
    const float buttons = ImGui::CalcTextSize(i18n::tr("On")).x + ImGui::CalcTextSize(i18n::tr("Off")).x + em * 3.0f +
                          ImGui::GetStyle().ItemSpacing.x;
    ImGui::PopFont();
    const float label_end = ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x + ImGui::GetScrollX();
    const float column = std::min(std::max(em * 9, ImGui::GetCursorStartPos().x + widest + ImGui::GetStyle().ItemSpacing.x * 2),
                                  ImGui::GetWindowContentRegionMax().x - buttons);
    ImGui::SameLine(column);
    if (const float x = ImGui::GetCursorPosX(); label_end + ImGui::GetStyle().ItemSpacing.x > x) {
      ImGui::NewLine();
      ImGui::SetCursorPosX(x);
    }
    menu::begin_glide(look(), "switch", true);
    if (menu::choice_button(look(), "On", on) && !on) clicked = true;
    explain(def->help.c_str());
    ImGui::SameLine();
    if (menu::choice_button(look(), "Off", !on) && on) clicked = true;
    explain(def->help.c_str());
    menu::end_glide();
  } else {
    clicked = menu::toggle_switch(i18n::tr(def->label.c_str()), &on);
    note(def->help);
    on = !on;  // As it was before the click.
  }
  if (clicked) app_.set_setting(key, on ? "off" : "on");
  ImGui::PopID();
}

void Launcher::draw_choice(std::string_view key, std::initializer_list<std::string_view> columns) {
  const platform::SettingDef* def = app_.settings.find(key);
  if (def == nullptr) return;
  ImGui::PushID(def->key.c_str());
  const std::string value = app_.settings.value(key);
  std::string chosen = value;
  if (look() != nullptr) {
    ImGui::AlignTextToFramePadding();
    menu::label(look(), def->label.c_str());
    explain(def->help.c_str());
    ImGui::PushFont(app_.gui.outlined_font(), 0.0f);
    float widest = 0.0f;
    for (std::string_view k : columns) {
      if (const platform::SettingDef* d = app_.settings.find(k)) widest = std::max(widest, ImGui::CalcTextSize(i18n::tr(d->label.c_str())).x);
    }
    ImGui::PopFont();
    const float column = std::max(ImGui::GetFontSize() * 9, ImGui::GetCursorStartPos().x + widest + ImGui::GetStyle().ItemSpacing.x * 2);
    ImGui::SameLine(column);
    // The buttons in a row, going on under the first where the page ends.
    const float right = ImGui::GetWindowContentRegionMax().x;
    bool first = true;
    menu::begin_glide(look(), "choices");
    for (const platform::SettingChoice& c : def->choices) {
      if (!first) {
        const float width = ImGui::CalcTextSize(i18n::tr(c.label.c_str())).x + ImGui::GetStyle().FramePadding.x * 2;
        ImGui::SameLine();
        if (ImGui::GetCursorPosX() + width > right) {
          ImGui::NewLine();
          ImGui::SetCursorPosX(column);
        }
      }
      first = false;
      if (menu::choice_button(look(), c.label.c_str(), value == c.value)) chosen = c.value;
      explain(def->help.c_str());
    }
    menu::end_glide();
  } else {
    ImGui::TextUnformatted(i18n::tr(def->label.c_str()));
    for (const platform::SettingChoice& c : def->choices) {
      ImGui::SameLine();
      if (ImGui::RadioButton(i18n::tr(c.label.c_str()), value == c.value)) chosen = c.value;
    }
    note(def->help);
  }
  if (chosen != value) app_.set_setting(key, chosen);
  ImGui::PopID();
}

void Launcher::draw_debug() {
  const std::initializer_list<std::string_view> all = {ui::key::kFrameLog, ui::key::kFrameLogSync, ui::key::kProcessor2D, ui::key::kPauseStep, ui::key::kFrameOverlay, ui::key::kCaptureHotkey, ui::key::kPerfReport, ui::key::kGpuWorkarounds, ui::key::kDumpAssets};
  if (small_button("Back")) page_ = Page::Help;
  explain("Back to Help & Info.");
  heading("Debug");
  note("The frame log writes what each frame of the game costs, part by part, a line a frame; at its end, the "
       "average and the 95th percentile of each part. It starts with the game, the next time the game starts.");
  ImGui::Spacing();
  draw_toggle(ui::key::kFrameLog, all);
  ImGui::Spacing();
  draw_toggle(ui::key::kFrameLogSync, all);
  ImGui::Spacing();
  draw_toggle(ui::key::kProcessor2D, all);
  ImGui::Spacing();
  draw_toggle(ui::key::kPauseStep, all);
  ImGui::Spacing();
  draw_toggle(ui::key::kFrameOverlay, all);
  ImGui::Spacing();
  draw_toggle(ui::key::kCaptureHotkey, all);
  ImGui::Spacing();
  draw_toggle(ui::key::kPerfReport, all);
  ImGui::Spacing();
  draw_toggle(ui::key::kGpuWorkarounds, all);
  ImGui::Spacing();
  draw_choice(ui::key::kDumpAssets, all);
  const std::filesystem::path dumps = debug::dump_folder(app_.user_data);
  if (!dumps.empty()) {
    ImGui::TextWrapped(i18n::tr("The dumps: %s"), utf8(dumps).c_str());
    if (button("Open the dump folder")) {
      std::error_code made;
      std::filesystem::create_directories(dumps, made);
      open_folder(dumps);
    }
    explain("Open the folder the dumped textures (textures), sounds (sounds) and music (music) are written to. "
            "They are made from your ROM: keep them to yourself, and do not attach them to an issue.");
  }
  ImGui::Spacing();
  const std::filesystem::path file = frame_log_path();
  ImGui::TextWrapped(i18n::tr("The frame log: %s"), utf8(file).c_str());
  std::error_code ec;
  if (!std::filesystem::exists(file, ec)) note("There is none yet.");
  if (button("Open the frame log's folder")) open_folder(file.parent_path());
  explain("Open the folder the frame log is in, next to the program. Send silver-dawn-frames.csv with a report "
          "on how the game runs.");
  ImGui::TextWrapped(i18n::tr("The performance report: %s"), utf8(perf_report_path()).c_str());
  explain("Written when the game ends, with the performance report on. Paste it to Claude or attach it to an issue: "
          "it holds no ROM data, pictures, game text, names or paths.");
  if (const std::filesystem::path log_file = log::file_path(); !log_file.empty()) {
    if (button("Open the log folder")) open_folder(log_file.parent_path());
    explain("Open the folder the run logs are in. The newest log is this run's.");
  }
}

}  // namespace bd::app
