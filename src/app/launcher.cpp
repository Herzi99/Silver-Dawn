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
#include "game_library_host.h"
#include "nds/program.h"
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

// Good and bad news: on the program's dark pages, and on parchment.
const ImVec4 kGood(0.55f, 0.82f, 0.45f, 1.0f);
const ImVec4 kBad(0.93f, 0.45f, 0.38f, 1.0f);
const ImVec4 kGoodOnPaper(0.12f, 0.40f, 0.08f, 1.0f);
const ImVec4 kBadOnPaper(0.66f, 0.12f, 0.06f, 1.0f);

constexpr ImGuiWindowFlags kWholeWindow = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                          ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus;

}  // namespace

Launcher::Launcher(App& app) : app_(app) {
  look_ = menu::Look{&skin_, app_.renderer, &app_.gui};
  book_.set_music_folder(music_folder(app_.user_data));
  book_.set_music_pack(&music_, music_pack_link(), app_.user_data);
  if (!app_.user_data.empty()) library_ = game_library_path(app_.user_data);
  if (Result<std::filesystem::path> self = platform::executable_path(); self) program_ = self.value();
  // Read before a ROM is chosen, which puts it first in the list.
  games_ = read_known_games(known_games_file(app_.user_data));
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
  }
  check_town_rom();  // The remembered ROM, now that the town builder is known.
  check_built_game();
  setup_ = needs_setup();
  // The game set up for games no longer known (a mod changed again in
  // Silver Dusk has a new code each time), removed: tens of MB each.
  if (!games_.empty() && !app_.user_data.empty()) {
    std::vector<std::uint32_t> keep;
    for (const KnownGame& g : games_) keep.push_back(g.code_id);
    keep.push_back(code_id_);
    if (const std::size_t removed = remove_stale_game_files(app_.user_data / "game", keep); removed > 0)
      log::info("launcher", "removed " + std::to_string(removed) + " files of games set up before that are no longer known");
  }
  // A newer version: asked of GitHub once a start, when the launcher first
  // shows, for a release only (a build from the source tree is no release
  // to compare). curl asks in a process of its own: the launcher does not
  // wait for it, and without a network the check fails with a line in the
  // log only.
  if (app_.update.state() == UpdateCheck::State::Idle && app_.settings.toggle(ui::key::kCheckUpdates) &&
      ui::parse_release_version(BD_VERSION))
    app_.update.start();
  if (const std::string& wanted = app_.options.launcher_page; !wanted.empty()) {
    setup_ = false;
    page_ = wanted == "mods"       ? Page::Mods
            : wanted == "settings" ? Page::Settings
            : wanted == "help"     ? Page::Help
            : wanted == "setup"    ? Page::Setup
            : wanted == "debug"    ? Page::Debug
                                   : Page::Play;
  }
  if (setup_) {
    log::info("launcher", built_state_ == BuiltState::None ? "the setup: the game is not built yet"
                                                           : "the setup: the game built before cannot be used");
    check_tools();
  }
}

bool Launcher::needs_setup() const { return !app_.translated_build && built_state_ != BuiltState::Ready; }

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
    read_save(title->game_code);
    mod_ = is_silver_dusk_rom(path) || (!variant.empty() && code_id_ != kAmericanReleaseCode);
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
  if (rom_check_.ok) read_menu_art(rom.value());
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
  games_ = with_known_game(games_, game);
  games_read_ = false;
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
  patch_result_.clear();
  choose_rom(path);
  build_if_needed();
}

void Launcher::build_if_needed() {
  if (app_.translated_build || !rom_check_.ok || built_state_ == BuiltState::Ready || building()) return;
  if (!tools_checked_) check_tools();
  if (!can_build()) {
    page_ = Page::Setup;  // Where it says what is missing.
    return;
  }
  log::info("launcher", "the game of this ROM is not set up yet: setting it up");
  // The Play page shows how it goes.
  if (page_ != Page::Mods) page_ = Page::Play;
  start_build();
}

void Launcher::apply_patch(const std::filesystem::path& patch) {
  patch_failed_ = true;
  if (!rom_check_.ok) {
    constexpr const char* kText = "Choose the ROM first: the patch {0} is applied to it.";
    patch_result_ = i18n::trf(kText, {utf8(patch.filename())});
    log::warning("launcher", i18n::fill(kText, {utf8(patch.filename())}));
    return;
  }
  if (const std::string problem = patch_base_problem(game_code_, code_id_); !problem.empty()) {
    constexpr const char* kText = "The patch {0} was not applied: {1}.";
    patch_result_ = i18n::trf(kText, {utf8(patch.filename()), problem});
    log::warning("launcher", i18n::fill(kText, {utf8(patch.filename()), problem}));
    return;
  }
  std::filesystem::path written;
  std::string error;
  if (!write_patched_rom(rom_, patch, written, error)) {
    constexpr const char* kText = "The patch {0} could not be applied: {1}.";
    patch_result_ = i18n::trf(kText, {utf8(patch.filename()), error});
    log::warning("launcher", i18n::fill(kText, {utf8(patch.filename()), error}));
    return;
  }
  patch_failed_ = false;
  constexpr const char* kApplied = "The patch {0} is applied: {1}.";
  patch_result_ = i18n::trf(kApplied, {utf8(patch.filename()), utf8(written.filename())});
  log::info("launcher", i18n::fill(kApplied, {utf8(patch.filename()), utf8(written.filename())}));
  choose_rom(written);
  build_if_needed();
}

std::filesystem::path Launcher::save_path(std::uint32_t code_id) const {
  if (app_.user_data.empty() || game_code_.empty()) return {};
  return app_.user_data / "saves" / save_file_name(game_code_, code_id);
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
  const std::filesystem::path file = app_.user_data / "saves" / save_file_name(game_code, code_id_);
  std::ifstream in(file, std::ios::binary);
  if (!in) return;
  const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  save_ = ui::read_save_summary(bytes);
  log::info("launcher", save_ ? "the save: " + save_->name + ", level " + std::to_string(save_->level) + ", " +
                                    ui::play_time(save_->frames_played) + " played"
                              : "the save file holds no saved game yet");
}

void Launcher::read_menu_art(const rom::Rom& rom) {
  skin_.read(rom);
  skin_changed_ = true;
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
  if (app_.translated_build || library_.empty()) return;
  std::error_code ec;
  if (!std::filesystem::is_regular_file(library_, ec)) return;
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

void Launcher::start_build() {
  if (building()) return;
  begin_build_output();
  if (setup_ && music_with_build_ && !music_.busy() && ui::download_url(music_pack_link()) &&
      ui::music_files(music_folder(app_.user_data)) == 0) {
    add_output("Downloading the music pack too, into the music folder.");
    start_music_download();
  }
  if (python_.found) {
    start_builder(python_.command);
    return;
  }
  // No Python here: one is fetched for this build, and removed after it.
  const std::optional<Download> download = python_download();
  if (!download) {
    finish_build(false, "{0}: install Python 3.10 or later", {python_.problem});
    return;
  }
  fetch_ = std::make_unique<Fetch>();
  std::string error;
  add_output("Getting " + download->what + " for the build (" + std::to_string(download->size / (1024 * 1024)) +
             " MB), from " + download->url);
  if (!fetch_->start(*download, error)) {
    fetch_.reset();
    finish_build(false, "{0} could not be fetched: {1}", {download->what, error});
  }
}

void Launcher::start_builder(const std::vector<std::string>& python) {
  std::vector<std::string> args = python;
  args.push_back(utf8(*builder_ / "tools" / "gamebuilder" / "build_game.py"));
  args.push_back(utf8(rom_));
  args.push_back("--program");
  args.push_back(utf8(program_));
  args.push_back("--out");
  args.push_back(utf8(library_));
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
  // Python fetched for the build goes with it.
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
    if (chosen) take_file(from_utf8(*chosen));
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
    music_.poll();
    // A newer version: downloaded by itself when the player wants that
    // (once a run), and, once it is ready, put in place and started, when
    // asked or, by itself, while the first page is shown and nothing runs.
    if (can_update() && app_.self_update.state() == SelfUpdate::State::Idle && app_.settings.toggle(ui::key::kAutoUpdate) &&
        !ui::skipped(app_.update.result().latest, app_.settings.value(ui::key::kSkippedVersion))) {
      log::info("update", "updating by itself to " + app_.update.result().latest.tag);
      app_.self_update.start(app_.update.result().latest, program_);
    }
    if (app_.self_update.state() == SelfUpdate::State::Ready &&
        (update_asked_ || (page_ == Page::Play && !setup_ && !building() && !rebuilding() && !update_popup_)) &&
        !building() && !(town_process_ && town_process_->running())) {
      if (app_.self_update.install_and_start()) {
        log::info("launcher", "closed for the new version");
        choice.kind = LauncherChoice::Quit;
        done = true;
      }
      update_asked_ = false;
    }
    if (done) break;
    // The game's menus, read from a ROM just chosen: their font from now on,
    // once the setup is done (the setup shows nothing of the game).
    const bool dressed = skin_.ready() && !setup_;
    if (skin_changed_ || dressed != font_dressed_) {
      skin_changed_ = false;
      font_dressed_ = dressed;
      app_.gui.set_game_font(dressed ? skin_.font() : nullptr);
    }
    app_.gui.set_game_look(look() != nullptr);
    book_.set_look(look());
    SDL_SetRenderDrawColor(app_.renderer, 0, 0, 0, 255);
    SDL_RenderClear(app_.renderer);
    if (look() != nullptr) skin_.draw_background(app_.renderer);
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
  app_.gui.set_game_font(nullptr);
  skin_.release();
  return choice;
}

void Launcher::draw(LauncherChoice& choice, bool& done) {
  hint_.clear();
  if (setup_) {
    draw_setup();
    return;
  }
  // Escape goes between the first page and the others, unless the settings
  // wait for a key to bind.
  if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) && !ImGui::GetIO().WantTextInput && !book_.waiting_for_input() &&
      !update_popup_)
    page_ = page_ == Page::Play ? Page::Settings : Page::Play;
  // A page just opened: what it shows is looked at again.
  if (page_ != shown_page_) {
    shown_page_ = page_;
    if (page_ == Page::Mods) games_read_ = false;
    if ((page_ == Page::Setup || page_ == Page::Mods) && !tools_checked_) check_tools();
  }
  if (look() != nullptr) {
    draw_dressed(choice, done);
    return;
  }
  const ImGuiViewport* view = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(view->Pos);
  ImGui::SetNextWindowSize(view->Size);
  ImGui::Begin("Silver Dawn", nullptr, kWholeWindow);
  // The title on a panel of its own.
  ImGui::BeginChild("title", ImVec2(0, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);
  ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.8f);
  ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_CheckMark));
  ImGui::TextUnformatted("Silver Dawn");
  ImGui::PopStyleColor();
  ImGui::PopFont();
  ImGui::EndChild();
  ImGui::BeginChild("pages", ImVec2(ImGui::GetFontSize() * 11, 0), ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar);
  draw_page_list();
  ImGui::EndChild();
  ImGui::SameLine();
  draw_page(choice, done);
  ImGui::End();
}

void Launcher::draw_setup() {
  // In the program's own look: nothing of the game is shown before it is set up.
  const ImGuiViewport* view = ImGui::GetMainViewport();
  const float em = ImGui::GetFontSize();
  ImGui::SetNextWindowPos(view->Pos);
  ImGui::SetNextWindowSize(view->Size);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(em * 1.5f, em * 1.2f));
  ImGui::Begin("Setup", nullptr, kWholeWindow);
  ImGui::PopStyleVar();
  ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.25f);
  ImGui::TextWrapped("%s", i18n::tr("Before you start playing, the game is set up once for this computer."));
  ImGui::PopFont();
  if (built_state_ == BuiltState::OtherVersion || built_state_ == BuiltState::Broken)
    note(i18n::trf("The game set up before cannot be used ({0}): set it up again for this version.", {built_detail_}));
  if (update_found()) {
    coloured(true, i18n::trf("Silver Dawn {0} is out: you may want it before you set up the game.",
                             {app_.update.result().latest.tag}));
    if (small_button("Open its page") && !SDL_OpenURL(app_.update.result().latest.page.c_str()))
      log::warning("update", std::string("cannot open the browser: ") + SDL_GetError());
  }
  ImGui::Spacing();
  draw_rom_chooser();
  ImGui::Spacing();
  draw_build_controls();
  // The music pack with the setup, where it can be had and is not here yet.
  if (!building() && !music_.busy() && music_.state() != MusicDownload::State::Done &&
      ui::download_url(music_pack_link())) {
    ImGui::Checkbox(i18n::tr("Download the music pack too"), &music_with_build_);
    explain("Download the music pack from Google Drive while the game is set up, into the music folder (not "
            "if it has music in it already). It can also be downloaded later, in Settings, Sound.");
  }
  if (!building() && built_state_ == BuiltState::Ready) {
    const bool go_on = button("Go on to the launcher", ImVec2(em * 14, em * 2.2f));
    if (go_on) {
      log::info("launcher", "the setup is done");
      setup_ = false;
      page_ = Page::Play;
    }
  }
  ImGui::Spacing();
  draw_music_pack();
  draw_build_output();
  ImGui::End();
}

void Launcher::draw_dressed(LauncherChoice& choice, bool& done) {
  SDL_Renderer* renderer = app_.renderer;
  const ImGuiViewport* view = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(view->Pos);
  ImGui::SetNextWindowSize(view->Size);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
  ImGui::Begin("Silver Dawn", nullptr,
               kWholeWindow | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar |
                   ImGuiWindowFlags_NoScrollWithMouse);
  ImGui::PopStyleVar();
  ImDrawList* list = ImGui::GetWindowDrawList();
  const float em = ImGui::GetFontSize();
  const float scale = skin_.picture_scale(renderer);

  // The title on its ribbon, in the sky between the upper gears.
  const char* title = "Silver Dawn";
  const float ribbon_height = 20.0f * scale;
  ImFont* outlined = app_.gui.outlined_font();
  const float title_size = app_.gui.sharp_size(std::max(em, ribbon_height * 0.5f));
  const ImVec2 title_extent = outlined->CalcTextSizeA(title_size, FLT_MAX, 0.0f, title);
  const ImRect band = skin_.draw_ribbon(list, renderer, skin_.at(renderer, 128.0f, skin::kTitleY), ribbon_height,
                                        title_extent.x);
  list->AddText(outlined, title_size,
                ImVec2(std::floor(band.GetCenter().x - title_extent.x / 2),
                       std::floor(band.GetCenter().y - title_extent.y / 2)),
                ImGui::GetColorU32(skin::kText), title);

  // The list of pages and the page chosen, on the board. The keys and a
  // controller go between the list, the page and the message bar as if they
  // were one window.
  const ImRect board = skin_.board(renderer);
  const float inset = std::max(em * 0.5f, 5.0f * scale);
  if (page_ != Page::Play) play_shown_ = false;
  ImGui::SetCursorScreenPos(ImVec2(board.Min.x + inset, board.Min.y + inset));
  ImGui::BeginChild("board", ImVec2(std::max(1.0f, board.GetWidth() - 2 * inset), std::max(1.0f, board.GetHeight() - 2 * inset)),
                    ImGuiChildFlags_NavFlattened, ImGuiWindowFlags_NoBackground);
  ImGui::BeginChild("pages", ImVec2(em * 8.5f, 0), ImGuiChildFlags_NavFlattened, ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar);
  draw_page_list();
  ImGui::EndChild();
  ImGui::SameLine(0.0f, em * 0.6f);
  draw_page(choice, done);
  ImGui::EndChild();

  // The message bar: what is under the pointer, or what to do. On the first
  // page, a click on it goes to Help & Info when a newer version is out,
  // else to the settings.
  const ImRect bar = skin_.area(renderer, skin::kMessageLeft, skin::kMessageTop, skin::kMessageRight, skin::kMessageBottom);
  if (page_ == Page::Play) {
    ImGui::SetCursorScreenPos(bar.Min);
    if (ImGui::InvisibleButton("other pages", bar.GetSize(), ImGuiButtonFlags_EnableNav))
      page_ = update_found() ? Page::Help : Page::Settings;
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    explain(update_found() ? "Help & Info: what is new, and where to download it." : "The settings.");
    draw_update_popup();
  }
  menu::message_bar(look(), list, bar, hint_.empty() ? standing_hint() : hint_);
  ImGui::End();
}

void Launcher::draw_page_list() {
  const float em = ImGui::GetFontSize();
  const struct {
    Page page;
    const char* name;
    const char* hint;
  } pages[] = {{Page::Play, "Play", "Your save, the game chosen, and the Play button."},
               {Page::Mods, "Mods", "Play a mod, make one with Silver Dusk, and your games with their saves."},
               {Page::Settings, "Settings", "How the game is shown, sounds and is played."},
               {Page::Help, "Help & Info", "The version and updates, reporting a problem, and the game's setup."}};
  for (const auto& p : pages) {
    const bool chosen = listed(page_) == p.page;
    const bool clicked = look() != nullptr ? menu::choice_button(look(), p.name, chosen, ImVec2(-1.0f, em * 1.7f))
                                           : ImGui::Selectable(i18n::tr(p.name), chosen);
    if (clicked) page_ = p.page;
    explain(p.hint);
  }
  // A newer version: its card, with the button that updates.
  if (update_found()) {
    ImGui::Dummy(ImVec2(0, em * 0.4f));
    draw_update_card(true);
  }
  // The version at the bottom of the list; a click on it opens Help & Info.
  std::string version = i18n::trf("Version {0}", {BD_VERSION});
  if (update_found()) version += i18n::tr(": update available");
  else if (app_.update.state() == UpdateCheck::State::Done && app_.update.result().kind == ui::UpdateResult::UpToDate)
    version += i18n::tr(": up to date");
  if (app_.translated_build) version += i18n::tr(", the built game");
  // As far down as its lines (wrapped) leave room for.
  const float height = ImGui::CalcTextSize(version.c_str(), nullptr, false, ImGui::GetContentRegionAvail().x).y +
                       ImGui::GetStyle().WindowPadding.y + ImGui::GetStyle().ItemSpacing.y;
  ImGui::SetCursorPosY(std::max(ImGui::GetCursorPosY() + em, ImGui::GetWindowHeight() - height));
  ImGui::PushTextWrapPos(0.0f);
  menu::label(look(), version.c_str());
  ImGui::PopTextWrapPos();
  if (ImGui::IsItemClicked()) page_ = Page::Help;
  explain(update_found() ? "A newer version is out: Help & Info tells more." : "The version of Silver Dawn you have.");
}

void Launcher::draw_page(LauncherChoice& choice, bool& done) {
  if (page_ == Page::Play) {
    // Its strips of parchment on the wood itself, as the settings' are.
    ImGui::BeginChild("page", ImVec2(0, 0), ImGuiChildFlags_NavFlattened, ImGuiWindowFlags_NoBackground);
    draw_play(choice, done);
    ImGui::EndChild();
    return;
  }
  if (page_ == Page::Settings) {
    // The settings book lays its strips of parchment on the wood itself.
    ImGui::BeginChild("page", ImVec2(0, 0));
    app_.settings_changed(book_.draw(app_.settings));
    ImGui::EndChild();
    if (!book_.hovered_help().empty()) hint_ = book_.hovered_help();
    return;
  }
  begin_paper("page");
  switch (page_) {
    case Page::Play: break;
    case Page::Settings: break;
    case Page::Mods: draw_mods(); break;
    case Page::Help: draw_help(); break;
    case Page::Setup: draw_game_setup(); break;
    case Page::Debug: draw_debug(); break;
  }
  end_paper();
}

void Launcher::draw_play(LauncherChoice& choice, bool& done) {
  const float em = ImGui::GetFontSize();
  const ImVec2 room = ImGui::GetContentRegionAvail();
  const float button_height = em * 2.6f;
  // What is above the Play button scrolls, where there is not room for it.
  ImGui::BeginChild("above", ImVec2(0, std::max(em * 4, room.y - button_height - ImGui::GetStyle().ItemSpacing.y * 2)),
                    ImGuiChildFlags_NavFlattened, ImGuiWindowFlags_NoBackground);
  // The save, as the game's list of saves shows one: whose game and how
  // far, then how long played and the coins.
  ImGui::PushTextWrapPos(0.0f);
  menu::label(look(), "Your save");
  menu::begin_strip(look());
  if (!rom_check_.ok) {
    menu::label(look(), "No game chosen yet");
    menu::small_text(look(), "Choose your ROM below: your own copy of Golden Sun: Dark Dawn.");
  } else if (!save_) {
    menu::label(look(), "No saved game yet");
    menu::small_text(look(), "Play starts a new game.");
  } else {
    menu::label(look(), (save_->name + "   " + i18n::trf("Lv. {0}", {std::to_string(save_->level)})).c_str());
    menu::small_text(look(), (i18n::trf("{0} played", {ui::play_time(save_->frames_played)}) + "   " +
                              i18n::trf("{0} coins", {std::to_string(save_->coins)}))
                                 .c_str());
  }
  if (menu::end_strip(look()))
    hint_ = i18n::tr(save_ ? "Your saved game, as the game's own list of saves shows it."
                           : "Your saved game shows here once the game has saved.");
  ImGui::Spacing();

  // The game chosen: the original or a mod, and the ways to another.
  menu::label(look(), "Chosen game");
  menu::begin_strip(look());
  if (rom_check_.ok) {
    menu::label(look(), game_name({rom_, game_code_, code_id_, mod_}).c_str());
    menu::small_text(look(), rom_check_.shown.c_str());
  } else {
    menu::label(look(), "None chosen yet");
    if (!rom_.empty()) coloured(false, rom_check_.shown);
  }
  ImGui::BeginDisabled(dialog_open() || building() || rebuilding());
  if (button(rom_check_.ok ? "Choose another game..." : "Choose your ROM...")) choose_file(false);
  explain("Choose your own copy of Golden Sun: Dark Dawn, or a mod's ROM: a .nds file. It can also be dropped on "
          "this window.");
  ImGui::SameLine();
  ImGui::BeginDisabled(!rom_check_.ok);
  if (button("Add a mod (patch)...")) choose_file(true);
  explain("Choose a mod's patch (.xdelta): the mod is made from your ROM, set up and played.");
  ImGui::EndDisabled();
  ImGui::EndDisabled();
  if (!patch_result_.empty()) coloured(!patch_failed_, patch_result_);
  if (!save_result_.empty()) coloured(!save_failed_, save_result_);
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
  menu::end_strip(look());
  ImGui::Spacing();
  draw_status();
  ImGui::PopTextWrapPos();
  ImGui::EndChild();

  // The Play button at the bottom right, and how the settings are reached;
  // the keys and a controller start on it.
  const float width = std::max(em * 10, room.x * 0.42f);
  const char* escape = i18n::tr("Escape: settings");
  ImGui::SetCursorPosY(ImGui::GetCursorPosY() + ImGui::GetStyle().ItemSpacing.y);
  const float row_y = ImGui::GetCursorPosY();
  ImGui::SetCursorPos(ImVec2(std::max(0.0f, room.x - width - ImGui::CalcTextSize(escape).x - em),
                             row_y + (button_height - ImGui::GetTextLineHeight()) / 2));
  menu::label(look(), escape);
  ImGui::SetCursorPos(ImVec2(std::max(0.0f, room.x - width), row_y));
  play_button(choice, done, ImVec2(width, button_height));
  ImGui::SetItemDefaultFocus();
  if (play_shown_) return;
  // Just shown: the keys and a controller start on Play (without showing
  // their frame until they are used).
  play_shown_ = true;
  ImGui::SetFocusID(ImGui::GetItemID(), ImGui::GetCurrentWindow());
}

bool Launcher::can_update() const {
  return !app_.translated_build && update_found() && !program_.empty() &&
         ui::package_for(app_.update.result().latest, kPackageSystem) != nullptr;
}

void Launcher::start_update() {
  if (!can_update() || app_.self_update.busy()) return;
  update_asked_ = true;
  app_.self_update.start(app_.update.result().latest, program_);
}

void Launcher::draw_update_card(bool narrow) {
  const SelfUpdate& update = app_.self_update;
  const ui::Release& latest = app_.update.result().latest;
  const float em = ImGui::GetFontSize();
  ImGui::PushID("update");
  menu::begin_strip(look());
  ImGui::PushTextWrapPos(0.0f);
  menu::small_text(look(), "NEW VERSION");
  menu::label(look(), i18n::trf("Silver Dawn {0}", {latest.tag}).c_str());
  if (update.busy() || (update.state() == SelfUpdate::State::Ready && update.tag() == latest.tag)) {
    const bool unpacking = update.state() != SelfUpdate::State::Downloading;
    ImGui::ProgressBar(unpacking ? -0.3f * static_cast<float>(ImGui::GetTime()) : update.fraction(),
                       ImVec2(narrow ? -1.0f : em * 14, em * 0.7f), "");
    menu::small_text(look(), unpacking ? "Unpacking..." : "Downloading...");
  } else if (can_update()) {
    if (menu::choice_button(look(), "Update now", true, ImVec2(narrow ? -1.0f : 0.0f, em * 1.6f))) start_update();
    explain("Downloads the new version from GitHub, puts it in place of this one and starts it. Your saves, settings "
            "and the game set up stay.");
    menu::small_text(look(), "Downloads the new version from GitHub and starts again. Saves stay.");
    if (update.state() == SelfUpdate::State::Failed && update.tag() == latest.tag)
      coloured(false, i18n::trf("The update failed: {0}.", {update.error()}));
  } else {
    if (button("Open its page") && !SDL_OpenURL(latest.page.c_str()))
      log::warning("update", std::string("cannot open the browser: ") + SDL_GetError());
    explain("Open the release's page on GitHub, with its notes and its downloads.");
  }
  ImGui::PopTextWrapPos();
  menu::end_strip(look());
  ImGui::PopID();
}

bool Launcher::draw_status() {
  const float em = ImGui::GetFontSize();
  const bool setting_up = building();
  const bool adapting = rebuilding();
  const bool failed = !setting_up && build_failed_ && !build_result_.empty();
  if (!setting_up && !adapting && !failed && rebuild_result_.empty()) return false;
  menu::begin_strip(look());
  if (setting_up) {
    // How far it is: the bar and the share done.
    const bool fetching = fetch_ != nullptr && build_ == nullptr;
    const float fraction = fetching ? 0.0f : static_cast<float>(progress_.fraction());
    menu::label(look(), fetching ? "Setting up the game: getting Python..." : "Setting up the game...");
    char percent[16];
    std::snprintf(percent, sizeof percent, "%d %%", static_cast<int>(fraction * 100.0f + 0.5f));
    ImGui::SameLine(std::max(ImGui::GetCursorPosX(), ImGui::GetContentRegionMax().x - ImGui::CalcTextSize(percent).x - em));
    menu::label(look(), percent);
    ImGui::ProgressBar(fraction, ImVec2(-em * 0.6f, em * 0.6f), "");
    menu::small_text(look(), "Play is possible once it is done. It takes some minutes, once.");
    if (small_button("Details")) page_ = Page::Setup;
    explain("The game's setup, under Help & Info: what it needs, and what it prints.");
  } else if (adapting) {
    menu::label(look(), "The mod is being adapted to the new version of Silver Dusk...");
    // How long it takes, the mod kit does not say: the bar only moves.
    ImGui::ProgressBar(-0.3f * static_cast<float>(ImGui::GetTime()), ImVec2(-em * 0.6f, em * 0.6f), "");
    menu::small_text(look(), "Play is possible once it is done: about half a minute. Your save goes on with it.");
  } else {
    ImGui::PushTextWrapPos(0.0f);
    if (failed) coloured(false, build_result_);
    if (!rebuild_result_.empty()) coloured(!rebuild_failed_, rebuild_result_);
    ImGui::PopTextWrapPos();
    if (failed) {
      if (small_button("Details")) page_ = Page::Setup;
      explain("The game's setup, under Help & Info: what it needs, and what it printed.");
    }
  }
  menu::end_strip(look());
  return true;
}

void Launcher::draw_update_popup() {
  const ui::UpdateResult* found = update_found() ? &app_.update.result() : nullptr;
  if (app_.update_offer.due(found, app_.settings.value(ui::key::kSkippedVersion), page_ == Page::Play && !building())) {
    log::info("update", "the popup about " + found->latest.tag + " is shown");
    ImGui::OpenPopup("newer version");
  }
  update_popup_ = ImGui::IsPopupOpen("newer version");
  if (!update_popup_) return;
  const ui::Release& latest = app_.update.result().latest;
  const float em = ImGui::GetFontSize();
  const ImGuiViewport* view = ImGui::GetMainViewport();
  const float width = std::min(view->Size.x * 0.84f, em * 34);
  ImGui::SetNextWindowPos(view->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
  ImGui::SetNextWindowSizeConstraints(ImVec2(width, 0), ImVec2(width, view->Size.y * 0.9f));
  ImGui::PushStyleColor(ImGuiCol_ModalWindowDimBg, ImVec4(0.0f, 0.0f, 0.0f, 0.45f));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(em * 1.2f, em));
  const bool open = ImGui::BeginPopupModal("newer version", nullptr,
                                           ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove |
                                               ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
                                               (look() != nullptr ? ImGuiWindowFlags_NoBackground : 0));
  ImGui::PopStyleVar();
  ImGui::PopStyleColor();
  if (!open) return;
  if (look() != nullptr) {
    // On the journal's parchment, in the message bar's brown frame, as the
    // other pages are.
    const ImVec2 min = ImGui::GetWindowPos();
    const ImVec2 max(min.x + ImGui::GetWindowSize().x, min.y + ImGui::GetWindowSize().y);
    ImDrawList* list = ImGui::GetWindowDrawList();
    const float edge = std::max(2.0f, std::floor(em / 6));
    list->PushClipRectFullScreen();
    skin_.draw_paper(list, app_.renderer, min, max);
    list->AddRect(ImVec2(min.x + edge / 2, min.y + edge / 2), ImVec2(max.x - edge / 2, max.y - edge / 2),
                  ImGui::GetColorU32(skin::kMessageEdge), 0.0f, 0, edge);
    list->PopClipRect();
  }
  heading(i18n::trf("Silver Dawn {0} is out", {latest.tag}).c_str());
  note(i18n::trf("You have {0}.", {BD_VERSION}));
  ImGui::Spacing();
  const std::string notes = ui::notes_start(latest.notes, 6, 64);
  if (!notes.empty()) {
    ImGui::PushStyleColor(ImGuiCol_Text, look() != nullptr ? skin::kInk : ImGui::GetStyleColorVec4(ImGuiCol_Text));
    ImGui::TextWrapped("%s", notes.c_str());
    ImGui::PopStyleColor();
  } else {
    note("Its page tells what is new.");
  }
  ImGui::Spacing();
  ImGui::Spacing();
  enum class Answer { None, Open, Later, Skip } answer = Answer::None;
  const float height = em * 1.9f;
  if (button("Open the download page", ImVec2(0, height))) answer = Answer::Open;
  ImGui::SetItemDefaultFocus();
  explain("Opens the new version's page on GitHub in your browser, to download it.");
  ImGui::SameLine();
  if (button("Later", ImVec2(0, height))) answer = Answer::Later;
  explain("Closes this. The next start asks again.");
  ImGui::SameLine();
  if (button("Skip this version", ImVec2(0, height))) answer = Answer::Skip;
  explain("Does not show this again for this version; a newer one is shown.");
  // Escape, or a controller's back button: later.
  if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false))
    answer = Answer::Later;
  switch (answer) {
    case Answer::None: break;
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
  ImGui::EndPopup();
}


void Launcher::begin_paper(const char* id) {
  const float em = ImGui::GetFontSize();
  const ImVec2 size = ImGui::GetContentRegionAvail();
  if (look() == nullptr) {
    ImGui::BeginChild(id, size, ImGuiChildFlags_Borders);
    return;
  }
  const ImVec2 min = ImGui::GetCursorScreenPos();
  const ImVec2 max(min.x + size.x, min.y + size.y);
  ImDrawList* list = ImGui::GetWindowDrawList();
  skin_.draw_paper(list, app_.renderer, min, max);
  list->AddRect(min, max, ImGui::GetColorU32(skin::kMessageEdge), 0.0f, 0, std::max(2.0f, em / 10));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(em, em * 0.8f));
  ImGui::BeginChild(id, size, ImGuiChildFlags_AlwaysUseWindowPadding);
  ImGui::PopStyleVar();
}

void Launcher::end_paper() { ImGui::EndChild(); }

void Launcher::heading(const char* text) const {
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
  if (look() != nullptr) return good ? kGoodOnPaper : kBadOnPaper;
  return good ? kGood : kBad;
}

void Launcher::coloured(bool good, const std::string& text) const {
  ImGui::PushStyleColor(ImGuiCol_Text, colour(good));
  ImGui::TextWrapped("%s", i18n::tr(text.c_str()));
  ImGui::PopStyleColor();
}

bool Launcher::button(const char* label, ImVec2 size) const { return menu::action_button(look(), label, size); }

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
      return i18n::tr("Choose a page on the left; Escape goes to the settings.");
    case Page::Mods: return i18n::tr("A mod changes the game; each game keeps a save of its own.");
    case Page::Settings: return i18n::tr("Point at a setting to see what it does.");
    case Page::Help: return name + (update_found() ? i18n::tr(": a newer version is out.") : ".");
    case Page::Setup: return i18n::tr("The game is set up from your ROM, and its code then runs natively.");
    case Page::Debug: return i18n::tr("Point at a switch to see what it does.");
  }
  return name;
}

void Launcher::draw_rom_chooser() {
  heading("Your ROM");
  note("Your own copy of Golden Sun: Dark Dawn, a .nds file. Drop it on this window, or a patch (.xdelta) for it "
       "after it: the patched game is made, set up and played.");
  if (!patch_result_.empty()) coloured(!patch_failed_, patch_result_);
  if (!save_result_.empty()) coloured(!save_failed_, save_result_);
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
  // The path: typed or pasted (Enter or "Use this"), or chosen in a dialog.
  const float em = ImGui::GetFontSize();
  char buffer[2048];
  std::snprintf(buffer, sizeof buffer, "%s", rom_typed_.c_str());
  ImGui::SetNextItemWidth(-em * 13);
  if (ImGui::InputTextWithHint("##path", i18n::tr("the path of your ROM"), buffer, sizeof buffer,
                               ImGuiInputTextFlags_EnterReturnsTrue)) {
    rom_typed_ = buffer;
    rom_asked_ = from_utf8(rom_typed_);
  } else {
    rom_typed_ = buffer;
  }
  ImGui::SameLine();
  if (button("Use this")) rom_asked_ = from_utf8(rom_typed_);
  explain("Use the ROM at the path typed beside this.");
  ImGui::SameLine();
  ImGui::BeginDisabled(dialog_open());
  if (button("Choose...")) choose_file(false);
  explain("Choose your own copy of Golden Sun: Dark Dawn: a .nds file.");
  ImGui::EndDisabled();
  if (!rom_.empty()) coloured(rom_check_.ok, rom_check_.shown);
}

bool Launcher::play_button(LauncherChoice& choice, bool& done, ImVec2 size) {
  const std::string blocked = play_blocked();
  ImGui::BeginDisabled(!blocked.empty());
  const bool pressed = button("Play", size);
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
  static const SDL_DialogFileFilter patches[] = {{"Patch", "xdelta;vcdiff;delta"}, {"All files", "*"}};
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
    requirement(true, i18n::trf("Python: {0} is fetched for the setup, and removed after it", {python->what}),
                i18n::trf("{0} on this computer.", {python_.problem}));
  } else {
    requirement(false, python_.problem,
                "Install Python 3.10 or later, then check again.");
  }
  ImGui::Bullet();
  if (const std::string compiler = app_.settings.value(ui::key::kBuildCompiler); compiler.empty())
    ImGui::TextWrapped("%s", i18n::tr("The compiler: Zig, about 95 MB, fetched for the setup and removed after it."));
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

void Launcher::draw_music_pack() {
  heading("Music pack");
  note("Music of higher quality in place of the game's own, downloaded into the music folder in the user data "
       "folder. It plays from the next start of the game; Settings, Sound, Replacement music switches it off.");
  const std::filesystem::path music = music_folder(app_.user_data);
  const std::optional<std::string> url = ui::download_url(music_pack_link());
  const float em = ImGui::GetFontSize();
  if (music_.busy()) {
    if (button("Stop##music", ImVec2(em * 10, em * 2.2f))) music_.stop();
    explain("Stop the music pack's download. What was downloaded is removed.");
    char label[96];
    const double megabytes = static_cast<double>(music_.received()) / (1024.0 * 1024.0);
    if (music_.state() == MusicDownload::State::Downloading)
      std::snprintf(label, sizeof label, i18n::tr("Downloading: %.1f MB"), megabytes);
    else
      std::snprintf(label, sizeof label, "%s", i18n::tr("Unpacking"));
    // How large the pack is, the download does not say: the bar only moves.
    ImGui::ProgressBar(-0.3f * static_cast<float>(ImGui::GetTime()), ImVec2(-1, 0), label);
  } else {
    ImGui::BeginDisabled(!url || music.empty());
    const bool done = music_.state() == MusicDownload::State::Done;
    if (button(done ? "Download it again" : "Download the music pack", ImVec2(em * 14, em * 2.2f)))
      start_music_download();
    ImGui::EndDisabled();
    explain(url ? "Download the music pack from Google Drive and put it in the music folder."
                : "The music pack is not available yet.");
    if (!url) note("The music pack is not available yet: its link is still to come.");
  }
  if (music_.state() == MusicDownload::State::Done) coloured(true, music_.result());
  if (music_.state() == MusicDownload::State::Failed)
    coloured(false, i18n::trf("The music pack could not be downloaded: {0}.", {music_.error()}));
  if (!music.empty()) {
    // Counted again once a second, and as soon as a download is done.
    const std::uint64_t now = SDL_GetTicks();
    if (music_counted_at_ == 0 || now - music_counted_at_ > 1000 || music_.state() != music_counted_state_) {
      music_count_ = ui::music_files(music);
      music_counted_at_ = now;
      music_counted_state_ = music_.state();
    }
    const std::size_t pieces = music_count_;
    ImGui::TextWrapped(i18n::tr("In the music folder now: %s"), pieces == 0 ? i18n::tr("no music")
                                                     : i18n::trf(pieces == 1 ? "{0} piece" : "{0} pieces", {std::to_string(pieces)})
                                                           .c_str());
    ImGui::SameLine();
    if (small_button("Open the folder##music")) open_folder(music);
    explain("Open the music folder. Your own Ogg Vorbis files can go there too (SEQ_MAP1.ogg).");
  }
}

bool Launcher::can_build() const {
  return rom_check_.ok && builder_ && (python_.found || python_download()) && !library_.empty() && !program_.empty();
}

void Launcher::start_town_builder(bool editors) {
  if (!town_builder_ || !rom_check_.ok || (town_process_ && town_process_->running())) return;
  town_process_ = std::make_unique<ChildProcess>();
  std::string error;
  town_started_ = std::filesystem::file_time_type::clock::now();
  town_rom_.reset();
  town_source_ = rom_;
  town_source_code_ = code_id_;
  // The town builder saves the ROM it writes as a browser download, or next
  // to the ROM it opened.
  town_folders_ = {rom_.parent_path(), town_builder_->parent_path()};
  if (const char* downloads = SDL_GetUserFolder(SDL_FOLDER_DOWNLOADS); downloads != nullptr)
    town_folders_.push_back(from_utf8(downloads));
  // In the program's language (Silver Dusk knows German and English). For
  // the mod kit, after the ROM: a Silver Dusk that does not know --lang yet
  // opens the ROM all the same (one that is locked takes a first argument
  // with "--" for a tool of its own). The editors are asked for as Silver
  // Dusk takes them: --editor --lang <de|en> <rom>.
  const char* lang = i18n::language() == i18n::Language::German ? "de" : "en";
  const std::vector<std::string> args =
      editors ? std::vector<std::string>{utf8(*town_builder_), "--editor", "--lang", lang, utf8(rom_)}
              : std::vector<std::string>{utf8(*town_builder_), utf8(rom_), "--lang", lang};
  if (!town_process_->start(args, false, error)) {
    town_process_.reset();
    log::warning("launcher", "Silver Dusk could not be started: " + error);
    return;
  }
  log::info("launcher", std::string("Silver Dusk started with ") + utf8(rom_) + (editors ? ", its editors" : ", its mod kit") +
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
  const ImVec2 big(em * 12, em * 2.2f);
  rom_line();
  heading("Play a mod");
  note("Choose a patch (.xdelta), or drop it on this window: Silver Dawn makes the mod from your ROM with it, "
       "sets it up and plays it.");
  ImGui::BeginDisabled(!rom_check_.ok || dialog_open() || building() || rebuilding());
  if (button("Choose a patch...", big)) choose_file(true);
  ImGui::EndDisabled();
  explain("Choose a mod's patch: an .xdelta file, made by Silver Dusk from the European or American ROM.");
  if (!patch_result_.empty()) coloured(!patch_failed_, patch_result_);

  ImGui::Spacing();
  heading("Make a mod");
  note("Opens Silver Dusk's mod kit with your ROM: towns, places, people, missions. The ROM of the finished mod is "
       "taken here by itself, set up and played.");
  if (!town_builder_) {
    if (program_.empty())
      coloured(false, "Silver Dusk's mod kit was not found: put SilverDusk.exe next to the program.");
    else
      coloured(false, i18n::trf("Silver Dusk's mod kit was not found: put SilverDusk.exe next to the program ({0}).",
                                {utf8(program_.parent_path())}));
  } else {
    const bool running = town_process_ && town_process_->running();
    ImGui::BeginDisabled(!rom_check_.ok || running || building() || rebuilding());
    if (button(running ? "Silver Dusk is open" : "Open in the mod kit", big)) start_town_builder(false);
    explain("Open this ROM in Silver Dusk's mod kit. The ROM it writes is taken here, set up for this computer, "
            "and then played.");
    ImGui::SameLine();
    if (button("Open the editors", big)) start_town_builder(true);
    explain("Open this ROM straight in Silver Dusk's editors. The ROM they write is taken here as the mod kit's is.");
    ImGui::EndDisabled();
    if (town_rom_)
      coloured(true, i18n::trf("The mod kit wrote {0}: it is the chosen game now.", {utf8(town_rom_->filename())}));
    note("The mod's ROM is looked for in your downloads, next to the ROM and next to Silver Dusk. One saved anywhere "
         "else can be dropped on this window instead.");
  }

  ImGui::Spacing();
  heading("My games");
  draw_known_games();
}

void Launcher::draw_known_games() {
  // The saves, read again when the page is opened and after a change.
  if (!games_read_) {
    game_saves_.clear();
    for (const KnownGame& game : games_) {
      std::error_code ec;
      if (!std::filesystem::is_regular_file(game.rom, ec)) continue;
      std::optional<ui::SaveSummary> summary;
      if (!app_.user_data.empty()) {
        std::ifstream in(app_.user_data / "saves" / save_file_name(game.game_code, game.code_id), std::ios::binary);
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
                                  : app_.user_data / "saves" / save_file_name(game.game_code, game.code_id);
  };
  const auto has_save = [&](const KnownGame& game) {
    const auto found = game_saves_.find(game.rom);
    return found != game_saves_.end() && found->second.has_value();
  };
  if (game_saves_.empty()) {
    note("The games you choose are listed here, the original and each mod, each with a save of its own.");
    return;
  }
  const float em = ImGui::GetFontSize();
  for (std::size_t i = 0; i < games_.size(); ++i) {
    const KnownGame game = games_[i];
    if (!game_saves_.contains(game.rom)) continue;  // Its file is gone.
    ImGui::PushID(static_cast<int>(i));
    menu::begin_strip(look());
    ImGui::BeginGroup();
    menu::label(look(), game_name(game).c_str());
    menu::small_text(look(), (save_line(game) + "   " + utf8(game.rom.filename())).c_str());
    ImGui::EndGroup();
    const bool chosen = rom_check_.ok && game.rom == rom_;
    const char* choose = chosen ? "Chosen" : "Choose";
    ImGui::SameLine(std::max(ImGui::GetCursorPosX() + em,
                             ImGui::GetContentRegionMax().x - ImGui::CalcTextSize(i18n::tr(choose)).x - em * 1.6f));
    ImGui::BeginDisabled(building() || rebuilding());
    if (menu::choice_button(look(), choose, chosen) && !chosen) {
      log::info("launcher", "chosen from the games known: " + utf8(game.rom));
      rom_asked_ = game.rom;
      games_read_ = false;
    }
    ImGui::EndDisabled();
    explain(chosen ? "The game chosen: Play starts it." : "Choose this game: Play then starts it, with its own save.");
    // A game with no save yet can take one over from another of the same
    // game (a copy: that one keeps its own).
    if (!has_save(game)) {
      std::vector<const KnownGame*> others;
      for (const KnownGame& other : games_)
        if (other.rom != game.rom && other.game_code == game.game_code && has_save(other)) others.push_back(&other);
      if (!others.empty()) {
        if (small_button("Take over a save from...")) ImGui::OpenPopup("take over");
        explain("This game has no save yet: start it with a copy of another game's save. That game keeps its own.");
        if (ImGui::BeginPopup("take over")) {
          for (const KnownGame* other : others) {
            if (!ImGui::Selectable((game_name(*other) + ": " + save_line(*other)).c_str())) continue;
            std::string error;
            const std::string from = game_name(*other);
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
          ImGui::EndPopup();
        }
      }
    }
    menu::end_strip(look());
    ImGui::PopID();
  }
  if (!save_result_.empty()) coloured(!save_failed_, save_result_);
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
  if (!running) {
    ImGui::BeginDisabled(!can);
    if (button(built_state_ != BuiltState::None ? "Set it up again" : "Set up the game",
               ImVec2(ImGui::GetFontSize() * 10, ImGui::GetFontSize() * 2.2f)))
      start_build();
    ImGui::EndDisabled();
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
    ImGui::BeginDisabled(stopping_);
    if (button(stopping_ ? "Stopping..." : "Stop", ImVec2(ImGui::GetFontSize() * 10, ImGui::GetFontSize() * 2.2f)))
      stop_build();
    ImGui::EndDisabled();
    explain("Stop the setup. It starts from the beginning the next time.");
    char label[160];
    if (fetch_ != nullptr && build_ == nullptr)
      std::snprintf(label, sizeof label, "%s", i18n::tr("Getting Python for the setup"));
    else if (progress_.steps() == 0)
      std::snprintf(label, sizeof label, "%s", i18n::tr("Starting"));
    else
      std::snprintf(label, sizeof label, "%s",
                    i18n::trf("Step {0} of {1}: {2}", {std::to_string(progress_.step()), std::to_string(progress_.steps()),
                                                       step_shown(progress_.step_name())})
                        .c_str());
    ImGui::ProgressBar(static_cast<float>(progress_.fraction()), ImVec2(-1, 0), label);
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
  // The first setup always has its place for the log; the Game setup page once there is one.
  if (setup_ || !output_.empty()) {
    ImGui::Spacing();
    heading("Setup log");
    // What is left of the page, but at least a dozen lines: the page scrolls.
    const float least = ImGui::GetTextLineHeightWithSpacing() * (setup_ ? 6 : 12);
    const float height = std::max(ImGui::GetContentRegionAvail().y, least);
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
}


bool Launcher::update_found() const {
  return app_.update.state() == UpdateCheck::State::Done && app_.update.result().kind == ui::UpdateResult::Newer;
}

void Launcher::draw_help() {
  heading("Version and updates");
  ImGui::TextWrapped(i18n::tr("This version: %s"), BD_VERSION);
  const ui::UpdateResult& result = app_.update.result();
  switch (app_.update.state()) {
    case UpdateCheck::State::Idle: note("Not checked yet."); break;
    case UpdateCheck::State::Checking: note("Asking GitHub..."); break;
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
  if (update_found()) draw_update_card(false);
  const bool found = app_.update.state() == UpdateCheck::State::Done && result.kind != ui::UpdateResult::NoRelease &&
                     result.kind != ui::UpdateResult::Unreadable;
  if (found && result.kind != ui::UpdateResult::UpToDate) {
    if (button("Open its page")) {
      if (!SDL_OpenURL(result.latest.page.c_str()))
        log::warning("update", std::string("cannot open the browser: ") + SDL_GetError());
    }
    explain("Open the release's page on GitHub, with its notes and its downloads.");
    ImGui::SameLine();
  }
  ImGui::BeginDisabled(app_.update.state() == UpdateCheck::State::Checking);
  if (button("Check now")) app_.update.start();
  ImGui::EndDisabled();
  explain("Ask GitHub now whether a newer version is out.");
  ImGui::SameLine();
  if (button("All releases")) {
    if (!SDL_OpenURL(std::string(ui::kReleasesPage).c_str()))
      log::warning("update", std::string("cannot open the browser: ") + SDL_GetError());
  }
  explain("Open the list of Silver Dawn's releases on GitHub.");
  note("Whether it is asked at each start: Settings, Program, Check for updates.");

  ImGui::Spacing();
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
    ImGui::SameLine();
    if (button("Open the log folder")) open_folder(file.parent_path());
    explain("Open the folder the logs are in. The newest log is this run's.");
    note(i18n::trf("This run's log: {0}", {utf8(file)}));
  } else {
    coloured(false, "This run has no log file.");
  }

  ImGui::Spacing();
  heading("Advanced");
  note("How the game is set up on this computer, and tools to find out what is slow or wrong.");
  if (!app_.translated_build) {
    if (button("Game setup")) page_ = Page::Setup;
    explain("What setting up the game needs, the game set up, and setting it up again.");
    ImGui::SameLine();
  }
  if (button("Debug")) page_ = Page::Debug;
  explain("The frame log, the frame overlay and other tools to find out what is slow or wrong.");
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
    ImGui::PopFont();
    ImGui::SameLine(std::max(ImGui::GetFontSize() * 9, ImGui::GetCursorStartPos().x + widest + ImGui::GetStyle().ItemSpacing.x * 2));
    if (menu::choice_button(look(), "On", on) && !on) clicked = true;
    explain(def->help.c_str());
    ImGui::SameLine();
    if (menu::choice_button(look(), "Off", !on) && on) clicked = true;
    explain(def->help.c_str());
  } else {
    clicked = ImGui::Checkbox(i18n::tr(def->label.c_str()), &on);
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
