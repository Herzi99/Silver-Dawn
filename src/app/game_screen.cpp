#include "assets/screen_picture.h"
#include "app/game_screen.h"
#include "app/frame_overlay.h"
#include "app/system_info.h"
#include "app/menu_widgets.h"
#include "app/message_dialog.h"
#include "app/tracker_look.h"
#include "ui/motion.h"

#include <algorithm>
#include <bit>
#include <cinttypes>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <limits>
#include <optional>
#include <string>
#include <system_error>
#include <thread>

#include "core/i18n.h"
#include "core/log.h"
#include "core/version.h"
#include "debug/frame_log.h"
#include "game/r_shortcut.h"
#include "gfx/png_file.h"
#include "gfx/screen_image.h"
#include "imgui.h"
#include "nds/scene_blend.h"
#include "nds/scene_dump.h"
#include "ui/game_settings.h"
#include "ui/party_view.h"
#include "ui/recommended_settings.h"

namespace bd::app {

namespace key = ui::key;

static_assert(input::bit(input::DsButton::A) == game::OpeningSkip::kA &&
              input::bit(input::DsButton::B) == game::OpeningSkip::kB &&
              input::bit(input::DsButton::Start) == game::OpeningSkip::kStart);

namespace {

// The screen filter's name, for the log and the reports.
const char* filter_name(gfx::ScreenFilter filter) {
  switch (filter) {
    case gfx::ScreenFilter::SharpSmoothEdges: return "sharp pixels, smooth edges";
    case gfx::ScreenFilter::Smooth: return "smooth";
    case gfx::ScreenFilter::Sharp: return "sharp";
  }
  return "sharp";
}

// The console's main memory, for the skip of the opening and the stick's
// walk.
class ConsoleMemory : public game::GuestMemory {
 public:
  explicit ConsoleMemory(nds::Console& console) : console_(console) {}
  std::uint32_t read32(std::uint32_t address) const override { return console_.bus().main_read(address, 4); }
  void write32(std::uint32_t address, std::uint32_t value) override {
    console_.bus().main_write(address, 4, value);
    console_.machine().note_memory_written(address, 4);
  }

 private:
  nds::Console& console_;
};

// The rest of the console's memory (its video memory, palettes, sprites and
// registers), through its bus, for game::QuickHealSlot.
class ConsoleVideo : public game::GuestMemory {
 public:
  explicit ConsoleVideo(nds::Console& console) : console_(console) {}
  std::uint32_t read32(std::uint32_t address) const override { return console_.bus().read32(address); }
  void write32(std::uint32_t address, std::uint32_t value) override { console_.bus().write32(address, value); }

 private:
  nds::Console& console_;
};

}  // namespace

GameScreen::GameScreen(App& app, nds::Console& console, bool can_go_back)
    : app_(app), console_(&console), can_go_back_(can_go_back) {
  book_.set_music_folder(music_folder(app_.user_data));
  if (!app_.user_data.empty()) book_.set_screenshot_folder(ui::screenshot_folder(app_.user_data));
  book_.set_app(&app_);
  menu_look_ = menu::Look{nullptr, app_.renderer, &app_.gui};
  book_.set_look(&menu_look_);
  connect_texture_pack();
  connect_party_follow();
}

void GameScreen::FieldHook::before(runtime::Machine& machine) {
  screen.party_follow_.before(machine);
  // The quick heal's sound, played by the game's own code on the field.
  if (screen.heal_sound_wanted_) {
    screen.heal_sound_wanted_ = false;
    if (!machine.call_guest_first(game::QuickHeal::play_sound(screen.hooked_release_),
                                  {game::QuickHeal::kHealSound, game::QuickHeal::kHealVolume, 0, 0}, nullptr))
      log::debug("game", "quick heal: its sound could not be played");
  }
}

void GameScreen::FieldHook::after(runtime::Machine& machine) { screen.party_follow_.after(machine); }

void GameScreen::connect_field_hook(game::Release release) {
  const game::PartyFollow::Addresses* at = game::PartyFollow::addresses(release);
  console_->machine().set_call_hook(at != nullptr ? at->hook : 0, at != nullptr ? &field_hook_ : nullptr);
}

void GameScreen::connect_party_follow() {
  hooked_release_ = game::release_of(console_->bus().main_read(game::kGameCodeAddress, 4),
                                     console_->bus().main_read(game::kVersionWord, 4));
  connect_field_hook(hooked_release_);
  // The quick heal's slot drawn again as each picture begins: the game
  // writes its sprites in the vertical blank, after apply_input.
  console_->on_first_line = [this] {
    ConsoleVideo video(*console_);
    heal_slot_.frame(video, slot_on_, slot_usable_, slot_cure_);
    // HD text (app/hd_text.h): the text of both screens found (bubbles,
    // menus, shops, battles) as the picture begins, the game's vertical
    // blank done (a battle changes its layers there each frame), and its
    // pixels left out of this picture where it is drawn again.
    hd_text_.frame(*console_, hd_text_on_);
  };
}

GameScreen::~GameScreen() {
  if (app_.options.check_2d)
    log::writef(log::Level::Info, "2d", "check: %" PRIu64 " of %" PRIu64 " 2D pictures drawn by the graphics hardware differ",
                differed_2d_, checked_2d_);
  write_perf_report();
  frame_log::set_enabled(false);
  frame_log::state().sync = false;
  detach();
  for (SDL_Gamepad* pad : gamepads_) SDL_CloseGamepad(pad);
  if (side_menu_texture_ != nullptr) SDL_DestroyTexture(side_menu_texture_);
  for (SDL_Texture* t : djinn_pictures_)
    if (t != nullptr) SDL_DestroyTexture(t);
  for (SDL_Texture* t : djinn_shapes_)
    if (t != nullptr) SDL_DestroyTexture(t);
  if (top_ != nullptr) SDL_DestroyTexture(top_);
  if (bottom_ != nullptr) SDL_DestroyTexture(bottom_);
  for (SDL_Texture* t : enlarged_)
    if (t != nullptr) SDL_DestroyTexture(t);
  for (SDL_Texture* t : rim_chain_)
    if (t != nullptr) SDL_DestroyTexture(t);
  wheel_view_.release();
  if (logo_texture_ != nullptr) SDL_DestroyTexture(logo_texture_);
  if (hand_cursor_ != nullptr) {
    SDL_SetCursor(SDL_GetDefaultCursor());
    SDL_DestroyCursor(hand_cursor_);
  }
}

void GameScreen::detach() {
  if (console_ != nullptr) {
    console_->sound_hardware().on_output = nullptr;
    console_->sound_hardware().on_channels = nullptr;
    console_->sound_driver().sequences().on_prepare = nullptr;
    console_->sound_driver().sequences().on_wave = nullptr;
    console_->polygon_renderer().on_new_texture = nullptr;
    console_->machine().set_call_hook(0, nullptr);
    console_->on_first_line = nullptr;
  }
  if (music_) music_->stop_all();
  if (dump_) dump_->finish_recordings();
  // The game ended (or starts anew): so does a clip, saved.
  if (clip_.recording() && clip_.stop(ClipRecorder::End::GameEnded).ok() && record_started_) record_status_ = Status{};
  console_ = nullptr;
}

void GameScreen::connect_sound() {
  console_->sound_hardware().on_output = [this](nds::SoundHardware::Output o) {
    // As Sound quality and Interpolation say (nds/sound_hardware.h).
    mixer_.add_console(o.fine_left, o.fine_right);
  };
  console_->sound_driver().sequences().on_prepare = [this](unsigned player, std::uint32_t starts, std::uint32_t data) {
    if (!nds::Arm9Bus::in_main_memory(data)) return false;
    const ByteSpan memory(console_->bus().main_memory(), nds::Arm9Bus::kMainRamSize);
    const std::size_t at = data & (nds::Arm9Bus::kMainRamSize - 1);
    const bool replaced = music_ && music_->prepared(player, starts, memory, at);
    if (dump_ && dump_->sounds())
      dump_->sequence(player, music_ ? music_->catalog().identify(memory, at) : std::string(), data, replaced);
    return replaced;
  };

}

void GameScreen::connect_dump() {
  if (console_ == nullptr) return;
  nds::SequencePlayer& sequences = console_->sound_driver().sequences();
  if (dump_ && dump_->textures()) {
    console_->polygon_renderer().on_new_texture = [this](int width, int height, const std::vector<std::uint32_t>& rgba) {
      dump_->texture(width, height, rgba);
    };
  } else {
    console_->polygon_renderer().on_new_texture = nullptr;
  }
  if (dump_ && dump_->sounds()) {
    sequences.on_wave = [this](std::uint32_t wave) {
      if (!nds::Arm9Bus::in_main_memory(wave)) return;
      dump_->wave(ByteSpan(console_->bus().main_memory(), nds::Arm9Bus::kMainRamSize),
                  wave & (nds::Arm9Bus::kMainRamSize - 1));
    };
    console_->sound_hardware().on_channels = [this, &sequences](const nds::SoundHardware::ChannelLevels& levels) {
      std::array<int, debug::AssetDump::kChannels> players{};
      for (unsigned c = 0; c < debug::AssetDump::kChannels; ++c) players[c] = sequences.channel_player(c);
      dump_->channels(levels, players);
    };
  } else {
    sequences.on_wave = nullptr;
    console_->sound_hardware().on_channels = nullptr;
  }
}

void GameScreen::set_music(std::unique_ptr<audio::MusicReplacer> music) { music_ = std::move(music); }

void GameScreen::watch_battle() {
  if (console_ == nullptr) return;
  // A battle begins with its music (the game's battle themes are SEQ_SEN...)
  // and ends when the field is the scene again.
  // The game's own music counts too: the names of what was prepared.
  bool battle_music = false, battle_began = false;
  if (music_)
    for (unsigned p = 0; p < audio::MusicReplacer::kPlayers; ++p) {
      const bool sen = music_->heard(p).starts_with("SEQ_SEN");
      battle_music = battle_music || sen;
      if (sen && music_->begun(p) != battle_begun_[p]) battle_began = true;
      battle_begun_[p] = music_->begun(p);
    }
  const game::GameAddresses* game_at =
      game::game_addresses(game::release_of(console_->bus().main_read(game::kGameCodeAddress, 4),
                                            console_->bus().main_read(game::kVersionWord, 4)));
  const std::uint32_t scene = game_at != nullptr ? console_->bus().main_read(game_at->scene_pointer, 4) : 0;
  const bool field = ((scene >= 0x02000000u && scene < 0x02400000u) || (scene >= 0x02800000u && scene < 0x02E00000u)) &&
                     game_at->is_field_table(console_->bus().main_read(scene, 4));
  // Begun: its music started (not one still named from before), and the
  // field is gone; the music starts while the field is still shown.
  if (battle_began) battle_coming_ = true;
  if (!battle_music) battle_coming_ = false;
  battle_music_ = battle_music;
  if (!in_battle_ && battle_coming_ && !field) {
    battle_coming_ = false;
    in_battle_ = true;
    log::info("game", "a battle began");
  } else if (in_battle_ && field) {
    in_battle_ = false;
    party_follow_.battle_ended();
    log::info("game", "back on the field after the battle");
  }
  // Party following asks nothing of the game from the battle's music on.
  party_follow_.set_battle(battle_coming_ || in_battle_);
  const unsigned boost = in_battle_ ? battle_speed_ : 1;
  if (boost != battle_boost_.load()) {
    battle_boost_.store(boost);
    if (!pipe_) clock_.set_speed(speed_now());
  }
}

void GameScreen::update_music() {
  watch_battle();
  if (dump_ && console_ != nullptr) {
    std::uint32_t busy = 0;
    for (unsigned p = 0; p < nds::SequencePlayer::kPlayers; ++p) {
      const nds::SequencePlayer::PlayerInfo info = console_->sound_driver().sequences().player_info(p);
      if (info.prepared || info.playing) busy |= 1u << p;
    }
    dump_->update(busy);
  }
  if (!music_ || console_ == nullptr) return;
  nds::SequencePlayer& sequences = console_->sound_driver().sequences();
  std::array<audio::PlayerState, audio::MusicReplacer::kPlayers> players{};
  for (unsigned p = 0; p < audio::MusicReplacer::kPlayers; ++p) {
    const nds::SequencePlayer::PlayerInfo info = sequences.player_info(p);
    players[p] = audio::PlayerState{info.prepared, info.playing, info.paused, info.starts, info.ends, info.decibels, info.skipped};
  }
  const auto master = static_cast<float>(console_->sound_hardware().read(nds::SoundHardware::kControl, 2) & 0x7F) / 127.0f;
  music_->update(players, master, mixer_);
  for (std::uint32_t failed = music_->take_failed(); failed != 0; failed &= failed - 1)
    sequences.set_silent(static_cast<unsigned>(std::countr_zero(failed)), false);
}

void GameScreen::connect_texture_pack() {
  // Silver Dawn: the player's texture pack, in each renderer that makes
  // scenes for the graphics hardware.
  if (!app_.user_data.empty()) texture_pack_.scan(app_.user_data / "textures");
  if (!app_.user_data.empty()) {
    std::string error;
    if (figures_.load(app_.user_data / "characters", error))
      log::info("figures", std::to_string(figures_.size()) + " of the player's own");
    else if (!error.empty())
      log::warning("figures", error);
  }
  use_texture_pack();
}

void GameScreen::add_rom_textures(const std::filesystem::path& rom) {
  // Silver Dusk's placeholders: the full pictures beside the ROM, in a
  // folder named as it with ".textures" (Silver Dusk's texpack.go).
  std::filesystem::path folder = rom;
  folder.replace_extension(".textures");
  texture_pack_.scan(folder, true);
  use_texture_pack();
  // A model pack beside it (nds/figure_pack.h), named as it with ".models".
  std::filesystem::path models = rom;
  models.replace_extension(".models");
  auto pack = std::make_shared<nds::FigurePack>();
  std::string error;
  const auto read = [](const std::filesystem::path& file, int& width, int& height, std::vector<std::uint32_t>& rgba) {
    auto picture = gfx::read_png(file);
    if (!picture) return false;
    width = picture.value().width;
    height = picture.value().height;
    rgba = std::move(picture.value().rgba);
    return true;
  };
  if (pack->load(models, read, error)) {
    log::info("figures", std::to_string(pack->size()) + " figure(s) of the model pack " + models.filename().string());
    figure_pack_ = std::move(pack);
  } else {
    if (!error.empty()) log::warning("figures", error);
    figure_pack_ = nullptr;
  }
  for (nds::PolygonRenderer* r : {&console_->polygon_renderer(), &between_renderer_, &side_renderer_, &camera_renderer_})
    r->figure_pack = figure_pack_;
}

void GameScreen::use_texture_pack() {
  const auto find = [this](std::uint64_t hash, int width, int height) { return texture_pack_.find(hash, width, height); };
  // Smoothed backgrounds (nds/backdrop_smoothing.h): one smoother for all.
  for (nds::PolygonRenderer* r : {&console_->polygon_renderer(), &between_renderer_, &side_renderer_, &camera_renderer_})
    r->smoother = backdrop_smoother_;
  for (nds::PolygonRenderer* r : {&console_->polygon_renderer(), &between_renderer_, &side_renderer_, &camera_renderer_})
    r->find_replacement = texture_pack_.size() != 0 ? std::function<nds::PolygonRenderer::Replacement(std::uint64_t, int, int)>(find)
                                                    : nullptr;
}

void GameScreen::attach(nds::Console& console) {
  detach();
  console_ = &console;
  field_seen_.store(false);  // A game started anew: on its title.
  save_edits_ = console.save_memory().statistics().bytes_written + console.save_memory().statistics().sectors_erased;
  saved_at_frame_ = frames_run_;
  unsaved_frames_.store(0);
  connect_party_follow();
  connect_sound();
  connect_texture_pack();
  // What was kept of the console before: its captures are numbered anew.
  capture_kept_ = 0;
  shown_3d_ = {};
  hardware_.forget_captures();
  apply_settings(false);
  log_executed_ = console_->machine().executed();
  log_interpreted_ = console_->machine().statistics().interpreted_instructions;
}

bool GameScreen::open(std::string& error) {
  for (SDL_Texture** texture : {&top_, &bottom_}) {
    *texture = SDL_CreateTexture(app_.renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING,
                                 gfx::kScreenWidth, gfx::kScreenHeight);
    if (*texture == nullptr) {
      error = std::string("Cannot make a texture for the screens: ") + SDL_GetError();
      return false;
    }
    // Opaque: drawn over what is there, not blended.
    SDL_SetTextureBlendMode(*texture, SDL_BLENDMODE_NONE);
  }
  connect_sound();
  if (!app_.options.record_sound.empty()) {
    std::string why;
    if (mixer_.record(app_.options.record_sound, why))
      log::info("sound", "the game's sound is kept in " + app_.options.record_sound.string());
    else
      log::warning("sound", why);
  }
  largest_texture_ = static_cast<int>(SDL_GetNumberProperty(SDL_GetRendererProperties(app_.renderer),
                                                            SDL_PROP_RENDERER_MAX_TEXTURE_SIZE_NUMBER, 4096));
  // Controllers already there: the launcher saw them come.
  int count = 0;
  if (SDL_JoystickID* ids = SDL_GetGamepads(&count)) {
    for (int i = 0; i < count; ++i) add_gamepad(ids[i]);
    SDL_free(ids);
  }
  // Which code runs: linked in, the game built from the player's ROM, or
  // every instruction interpreted (play() decides and sets native_code).
  title_ = std::string("Silver Dawn ") + BD_VERSION +
           (!app_.native_code          ? " (interpreted)"
            : app_.translated_build    ? " (translated)"
                                       : " (built game)");
  SDL_SetWindowTitle(app_.window, title_.c_str());
  // The frame log (launcher, Debug page), when it is on: each frame from
  // here on is a row.
  if (app_.settings.toggle(ui::key::kFrameLog)) {
    const std::filesystem::path path = frame_log_path();
    frame_log_ = std::make_unique<frame_log::File>(path);
    if (frame_log_->is_open()) {
      frame_log::state().sync = app_.settings.toggle(ui::key::kFrameLogSync);
      frame_log::set_enabled(true);
      log::info("frames", "the frame log is written to " + utf8(path) +
                              (frame_log::state().sync ? " (sync mode)" : " (normal mode)"));
    } else {
      log::warning("frames", "the frame log cannot be written to " + utf8(path));
      frame_log_.reset();
    }
  }
  // The performance report (--perf-report FILE; launcher, Debug page).
  if (!app_.options.perf_report.empty()) perf_path_ = app_.options.perf_report;
  else if (app_.settings.toggle(ui::key::kPerfReport)) perf_path_ = perf_report_path();
  if (!perf_path_.empty()) {
    perf_ = std::make_unique<debug::PerfReport>();
    for (const std::string& note : app_.start_notes) perf_->note(0, "fallback", note);
    if (!frame_log_) frame_log::state().sync = app_.settings.toggle(ui::key::kFrameLogSync);
    log::info("frames", "the performance report is written at the end, to " + utf8(perf_path_));
  }
  // Frame by frame: --pause-at and --step-count.
  stepper_.script(app_.options.pause_at, app_.options.step_count);
  describe_gpu();
  apply_settings(true);
  // Worker threads: the game on a thread of its own, but where a debug
  // option needs both on one (each frame held, a frame's scene written,
  // the 2D checked against the processor's, each GPU pass waited for, the
  // performance report's frames).
  {
    const unsigned threads = ui::worker_threads(app_.settings, static_cast<unsigned>(std::max(SDL_GetNumLogicalCPUCores(), 1)));
    std::string why_not;
    if (threads <= 1) why_not = "Worker threads is Off";
    else if (pause_step_) why_not = "frame by frame (debug) is on";
    else if (!app_.options.dump_3d.empty()) why_not = "--dump-3d is given";
    else if (app_.options.check_2d) why_not = "--check-2d is given";
    else if (frame_log::state().sync) why_not = "the frame log is in sync mode";
    else if (perf_) why_not = "the performance report is on";
    pipelined_ = why_not.empty();
    if (pipelined_) pipe_ = std::make_unique<FramePipe<FramePacket>>(kPipeDepth);
    log::writef(log::Level::Info, "game", "worker threads: %u; %s", threads,
                pipelined_ ? "the game runs on a thread of its own, the main thread draws"
                           : ("everything on one thread: " + why_not).c_str());
  }
  if (frame_log::enabled()) {
    // From here the console runs the game's code until the first frame ends.
    frame_log::restart(frame_log::kArm9);
    log_executed_ = console_->machine().executed();
    log_interpreted_ = console_->machine().statistics().interpreted_instructions;
  }
  second_started_ = SDL_GetTicksNS();
  clock_.tick(second_started_);
  return true;
}

void GameScreen::apply_settings(bool first) {
  const platform::Settings& s = app_.settings;
  settings_seen_ = s.revision();
  // Worker threads: the processor's 3D lines split between them (the game
  // on a thread of its own is chosen as it starts, in open()).
  {
    // Rounder models (an experiment), in each renderer that makes scenes.
    const std::string smooth = s.choice(ui::key::kSmoothModels);
    const int levels = smooth == "2" ? 2 : smooth == "1" ? 1 : 0;
    for (nds::PolygonRenderer* r : {&console_->polygon_renderer(), &between_renderer_, &side_renderer_, &camera_renderer_})
      r->smooth_levels.store(levels);
    // Smoothed backgrounds (nds/backdrop_smoothing.h), one smoother for all.
    const bool backdrops = s.toggle(ui::key::kSmoothBackdrops);
    for (nds::PolygonRenderer* r : {&console_->polygon_renderer(), &between_renderer_, &side_renderer_, &camera_renderer_})
      r->smooth_backdrops.store(backdrops);
    hardware_.set_smooth_backdrops(backdrops);
  }
  console_->polygon_renderer().set_threads(
      ui::worker_threads(s, static_cast<unsigned>(std::max(SDL_GetNumLogicalCPUCores(), 1))));
  // The bindings (Settings, Controls), named as SDL names keys and
  // controller buttons. A name it does not know is reported once.
  keys_.clear();
  pad_buttons_.clear();
  for (const input::Binding& b : ui::keyboard_bindings(s)) {
    const SDL_Scancode code = SDL_GetScancodeFromName(b.control.c_str());
    if (code != SDL_SCANCODE_UNKNOWN) keys_.push_back({code, input::bit(b.button)});
    else if (unknown_controls_.insert(b.control).second) log::warning("input", "no key is called \"" + b.control + "\"");
  }
  for (const input::Binding& b : ui::controller_bindings(s)) {
    const SDL_GamepadButton button = SDL_GetGamepadButtonFromString(b.control.c_str());
    if (button != SDL_GAMEPAD_BUTTON_INVALID) pad_buttons_.push_back({button, input::bit(b.button)});
    else if (unknown_controls_.insert(b.control).second)
      log::warning("input", "no controller button is called \"" + b.control + "\"");
  }
  const std::string bottom_key = ui::hotkey_binding(s, ui::Hotkey::BottomScreenOnly, true);
  const std::string bottom_button = ui::hotkey_binding(s, ui::Hotkey::BottomScreenOnly, false);
  bottom_only_key_ = bottom_key.empty() ? SDL_SCANCODE_UNKNOWN : SDL_GetScancodeFromName(bottom_key.c_str());
  bottom_only_button_ =
      bottom_button.empty() ? SDL_GAMEPAD_BUTTON_INVALID : SDL_GetGamepadButtonFromString(bottom_button.c_str());
  window_keys_.clear();
  for (const ui::Hotkey h : {ui::Hotkey::FullScreen, ui::Hotkey::TopScreenPicture, ui::Hotkey::Scaling, ui::Hotkey::Screenshot,
                             ui::Hotkey::RecordClip}) {
    const std::string k = ui::hotkey_binding(s, h, true), b = ui::hotkey_binding(s, h, false);
    window_keys_.push_back({h, k.empty() ? SDL_SCANCODE_UNKNOWN : SDL_GetScancodeFromName(k.c_str()),
                            b.empty() ? SDL_GAMEPAD_BUTTON_INVALID : SDL_GetGamepadButtonFromString(b.c_str())});
  }
  // The debug hotkeys (launcher, Debug page), each while its setting is on.
  pause_step_ = s.toggle(key::kPauseStep) || app_.options.pause_at != 0;
  overlay_allowed_ = s.toggle(key::kFrameOverlay);
  if (first || !overlay_allowed_) overlay_shown_ = overlay_allowed_;
  capture_hotkey_ = s.toggle(key::kCaptureHotkey);
  debug_keys_.clear();
  for (const ui::Hotkey h : {ui::Hotkey::SpeedNormal, ui::Hotkey::SpeedTwice, ui::Hotkey::SpeedThrice}) {
    const std::string k = ui::hotkey_binding(s, h, true), b = ui::hotkey_binding(s, h, false);
    debug_keys_.push_back({h, k.empty() ? SDL_SCANCODE_UNKNOWN : SDL_GetScancodeFromName(k.c_str()),
                           b.empty() ? SDL_GAMEPAD_BUTTON_INVALID : SDL_GetGamepadButtonFromString(b.c_str())});
  }
  for (const ui::Hotkey h : {ui::Hotkey::PauseFrame, ui::Hotkey::StepFrame, ui::Hotkey::ResumeFrame, ui::Hotkey::FrameOverlay,
                             ui::Hotkey::CaptureFrame}) {
    const bool on = h == ui::Hotkey::FrameOverlay ? overlay_allowed_ : h == ui::Hotkey::CaptureFrame ? capture_hotkey_ : pause_step_;
    if (!on) continue;
    const std::string k = ui::hotkey_binding(s, h, true), b = ui::hotkey_binding(s, h, false);
    debug_keys_.push_back({h, k.empty() ? SDL_SCANCODE_UNKNOWN : SDL_GetScancodeFromName(k.c_str()),
                           b.empty() ? SDL_GAMEPAD_BUTTON_INVALID : SDL_GetGamepadButtonFromString(b.c_str())});
  }
  // The overlay and the capture hotkey use the frame log's rows: it runs
  // without its file.
  if ((overlay_allowed_ || capture_hotkey_ || perf_) && !frame_log::enabled()) {
    ticks_per_us_ = frame_log::measure_ticks_per_us();
    frame_log::set_enabled(true);
    frame_log::restart(frame_log::kArm9);
  }
  // The known GPU issues' workarounds (debug/gpu_info.h), unless switched
  // off on the Debug page.
  workarounds_ = 0;
  if (s.toggle(key::kGpuWorkarounds))
    for (const debug::GpuIssue* issue : gpu_issues_) workarounds_ |= issue->workarounds;
  layout_ = ui::layout_options(s);
  // Screen filtering (gfx::ScreenFilter). The screens' own textures are
  // scaled nearest, except for Smooth; for SharpSmoothEdges they are first
  // enlarged into render targets, which are then scaled bilinear. Both
  // steps are done by the graphics hardware as it draws.
  filter_ = ui::screen_filter(s);
  const std::string effect = s.choice(key::kScreenEffect);
  screen_effect_ = effect == "scanlines" ? ScreenEffect::Scanlines : effect == "grid" ? ScreenEffect::Grid : ScreenEffect::None;
  for (SDL_Texture* texture : {top_, bottom_})
    SDL_SetTextureScaleMode(texture, filter_ == gfx::ScreenFilter::Smooth ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST);
  enlarged_stale_ = {true, true};
  // The 3D scenes: by the graphics hardware where it can, else here.
  bool hardware = ui::hardware_3d(s) && (workarounds_ & debug::kWorkaroundProcessor3D) == 0;
  if (hardware && !hardware_tried_) {
    hardware_tried_ = true;
    std::string why;
    if (!hardware_.open(app_.renderer, why)) {
      log::warning("3d", "the graphics hardware cannot draw 3D scenes, so the processor draws them: " + why);
      hardware_problem_ = "the graphics hardware cannot draw 3D scenes: " + why;
      if (perf_) perf_->note(frames_run_, "gpu_error", hardware_problem_);
    }
  }
  const bool wanted = hardware;
  hardware = hardware && hardware_.is_open() && !hardware_failed_;
  if (wanted && !hardware) console_->display().hardware_3d_failed(hardware_problem_);
  else console_->display().set_hardware_3d(hardware);
  // The 2D pictures: by the graphics hardware too, unless asked otherwise.
  console_->display().set_hardware_2d(hardware && !s.toggle(key::kProcessor2D) &&
                                      (workarounds_ & debug::kWorkaroundProcessor2D) == 0);
  console_->display().set_check_2d(app_.options.check_2d);
  audio_.set(s.toggle(key::kSound), static_cast<int>(s.number(key::kVolume)));
  console_->sound_hardware().set_full_precision(s.value(key::kSoundQuality) != "original");
  console_->sound_hardware().set_interpolation(
      nds::interpolation_named(s.value(key::kInterpolation)).value_or(nds::Interpolation::kNone));
  const bool replace = s.toggle(key::kReplaceMusic);
  if (replace_music_ && !replace && music_) {
    // The game's own music again, from now on.
    music_->stop_all();
    for (unsigned p = 0; p < nds::SequencePlayer::kPlayers; ++p) console_->sound_driver().sequences().set_silent(p, false);
  }
  replace_music_ = replace;
  if (music_) {
    music_->set_enabled(replace);
    music_->set_volume(static_cast<float>(s.number(key::kMusicVolume)) / 100.0f);
  }
  // Dump assets (launcher, Debug).
  const std::string dump = s.value(key::kDumpAssets);
  const bool dump_textures = dump == "textures" || dump == "both", dump_sounds = dump == "sounds" || dump == "both";
  if ((dump_textures || dump_sounds) && !dump_ && !app_.user_data.empty()) {
    dump_ = std::make_unique<debug::AssetDump>(debug::dump_folder(app_.user_data));
    log::info("dump", "dumping " + dump + " to " + utf8(dump_->folder()));
  }
  if (dump_) dump_->set_kinds(dump_textures, dump_sounds);
  connect_dump();
  if (!hardware) shown_3d_ = {};
  // Widescreen: the main engine's screen wider (16:9 or 16:10), where the
  // graphics hardware draws.
  // Automatic (Silver Dawn): as wide as the window lets the touch screen
  // be in the arrangement, made anew as the window changes (settings_stale).
  const nds::WideAspect was_aspect = aspect_;
  wide_fills_ = hardware && ui::widescreen_fills(s);
  aspect_ = wide_fills_ ? fill_aspect() : hardware ? ui::widescreen(s) : nds::kNotWide;
  if (wide_fills_ && aspect_ != was_aspect)
    log::writef(log::Level::Info, "game", "widescreen to fill the window: %d DS pixels across", static_cast<int>(aspect_.ds_width()));
  wide_ = aspect_.wide();
  hardware_.set_wide(aspect_);
  hardware_.set_anti_aliasing(ui::msaa_samples(s));
  console_->geometry().set_wide(aspect_);
  console_->display().set_sides(wide_);
  // Only the touch screen is ever wide: the top screen stays 4:3, also
  // where it shows the main engine's wide picture (its middle).
  layout_.wide_screen = wide_ ? 1 : -1;
  layout_.wide_width = aspect_.ds_width();
  // The widescreen HUD: at the wide screen's edges, or centred as the game
  // puts it (nds::WideHud).
  wide_hud_ = wide_ && s.choice(key::kWidescreenHud) == "wide";
  // The title's logo on the touch screen too.
  title_logo_ = s.toggle(key::kTitleLogo);
  console_->geometry().set_wide_hud(wide_hud_);
  // Frame rate: the bottom screen's 3D drawn between the game's scenes,
  // with the graphics hardware. Original: as before, nothing recorded.
  // Silver Dawn: the second camera in the side column's panel, with the
  // graphics hardware; it needs the scenes' recordings.
  // Silver Dawn: with the graphics hardware, each scene is recorded, for
  // the field's camera turned by the player and the side column's second
  // camera.
  side_camera_ = hardware && layout_.arrangement == gfx::Arrangement::SideColumn;
  if (const char* e = std::getenv("SD_AO")) hardware_.set_depth_shading(static_cast<std::uint32_t>(std::atoi(e)));
  if (first)
    if (const char* e = std::getenv("SD_MENU_AT"))  // For tests: frames to open the menu at.
      for (const char* at = e; *at != 0;) {
        char* end = nullptr;
        const unsigned long long frame = std::strtoull(at, &end, 10);
        if (end == at) break;
        menu_at_.push_back(frame);
        at = *end == ',' ? end + 1 : end;
      }
  if (first)
    if (const char* e = std::getenv("SD_MENU_CLICK"))  // For tests: a click in that menu, at X,Y.
      menu_click_ = std::sscanf(e, "%f,%f", &menu_click_x_, &menu_click_y_) == 2;
  if (first)
    if (const char* e = std::getenv("SD_CLICKS")) {
      // For tests: KIND@FRAME[:X,Y[>X2,Y2]];... in the window: KIND left,
      // right, or drag (left, from X,Y to X2,Y2). Without X,Y at SD_CLICK_AT.
      const std::string list = e;
      for (std::size_t at = 0; at < list.size();) {
        const std::size_t end = std::min(list.find(';', at), list.size());
        const std::string one = list.substr(at, end - at);
        at = end + 1;
        ScriptedClick c;
        char kind[8] = {};
        unsigned long long frame = 0;
        const int read = std::sscanf(one.c_str(), "%7[a-z]@%llu:%f,%f>%f,%f", kind, &frame, &c.x, &c.y, &c.to_x, &c.to_y);
        const std::string k = kind;
        if (read < 2 || (k != "left" && k != "right" && k != "drag") || (k == "drag" && read < 6)) {
          log::warning("game", "SD_CLICKS: not understood: " + one);
          continue;
        }
        c.frame = frame;
        c.button = k == "right" ? SDL_BUTTON_RIGHT : SDL_BUTTON_LEFT;
        c.drag = k == "drag";
        if (read < 4) c.x = c.y = -1;  // At SD_CLICK_AT.
        scripted_clicks_.push_back(c);
      }
    }
  if (first)
    if (const char* e = std::getenv("SD_CLICK_AT"))  // For tests: where those clicks are, in the window.
      std::sscanf(e, "%f,%f", &scripted_click_x_, &scripted_click_y_);
  if (first)
    if (const char* e = std::getenv("SD_UNSAVED_QUIT"))  // For tests: the window closed at this frame, unsaved.
      test_unsaved_quit_ = std::strtoull(e, nullptr, 10);
  if (first)
    if (const char* e = std::getenv("SD_TEST_ENCOUNTER"))  // For tests: a battle from this frame on (apply_input).
      test_encounter_at_ = std::strtoull(e, nullptr, 10);
  if (first)
    if (const char* e = std::getenv("SD_CAMERA"))  // For tests: tilt,turn,back.
      std::sscanf(e, "%lf,%lf,%lf", &camera_.tilt, &camera_.turn, &camera_.back);
  if (hardware != scenes_recorded_) {
    scenes_recorded_ = hardware;
    console_->display().set_keep_scenes(hardware);
    console_->geometry().set_recording(hardware || (hardware ? ui::frame_rate(s) : 0) != 0);
  }
  const int rate = hardware ? ui::frame_rate(s) : 0;
  if (rate != frame_rate_) {
    frame_rate_ = rate;
    console_->geometry().set_recording(rate != 0 || scenes_recorded_);
    console_->display().set_blending(rate != 0);
    chain_ = Chain{};
    between_shown_ = false;
    between_cost_ns_ = 0;
    rate_paused_until_ = 0;
    rate_backoff_ = 0;
    rate_drops_seen_ = clock_.drops();
  }
  console_->polygon_renderer().set_edge_marking(ui::edge_marking(s));
  console_->polygon_renderer().keep_inputs(!app_.options.dump_3d.empty());
  using Filter = nds::PolygonRenderer::TextureFilter;
  const ui::TextureFilter textures = ui::texture_filter(s);
  console_->polygon_renderer().set_texture_filter(textures == ui::TextureFilter::Smooth       ? Filter::Bilinear
                                                  : textures == ui::TextureFilter::ThreePoint ? Filter::ThreePoint
                                                                                              : Filter::Nearest);
  // Vsync: adaptive where the system has it (a late picture is shown at
  // once rather than a whole refresh later), else plain. Without it the
  // window waits for the next step itself.
  const bool want_vsync = s.toggle(key::kVsync) || (workarounds_ & debug::kWorkaroundVsync) != 0;
  if (first || want_vsync != vsync_) {
    vsync_ = false;
    vsync_mode_ = "off";
    if (want_vsync && SDL_SetRenderVSync(app_.renderer, SDL_RENDERER_VSYNC_ADAPTIVE)) {
      vsync_ = true;
      vsync_mode_ = "adaptive";
    } else if (want_vsync && SDL_SetRenderVSync(app_.renderer, 1)) {
      vsync_ = true;
      vsync_mode_ = "every refresh";
    }
    if (!want_vsync) SDL_SetRenderVSync(app_.renderer, 0);
    log::info("window", std::string("vsync ") + (vsync_ ? "on" : want_vsync ? "asked for, but not available" : "off"));
  }
  const bool full = s.toggle(key::kFullscreen);
  if (first || full != fullscreen_applied_) {
    fullscreen_applied_ = full;
    if (!first || full) {
      SDL_SetWindowFullscreen(app_.window, full);
      // The change waits for the system (asynchronous on some): settled
      // before the window's size is looked at or set below.
      SDL_SyncWindow(app_.window);
      log::info("window", full ? "full screen" : "in a window");
      log_window_sizes(first ? "at the start" : "after the change");
      // Full screen checked once more a little later (check_fullscreen()).
      fullscreen_check_at_ = full ? frames_run_ + kFullscreenCheckFrames : 0;
    } else {
      log_window_sizes("at the start");
    }
  }
  const long long scale = s.number(key::kScale);
  // Automatic widescreen follows the window, never the window it: the
  // window is made as for 16:9 (ui::widescreen).
  if (first || scale != scale_applied_ || (aspect_ != was_aspect && !wide_fills_)) {
    scale_applied_ = scale;
    if ((SDL_GetWindowFlags(app_.window) & (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_MAXIMIZED)) == 0 &&
        (app_.options.window_width == 0 || !first)) {
      gfx::LayoutOptions shape = layout_;
      if (wide_fills_) shape.wide_width = ui::widescreen(s).ds_width();
      const gfx::Point size = gfx::window_size(static_cast<int>(scale), shape);
      SDL_SetWindowSize(app_.window, size.x, size.y);
    }
  }
  if (first) {
    log::writef(log::Level::Info, "game", "screens %s%s, %s, filter %s, gap %d; 3D textures %s",
                layout_.arrangement == gfx::Arrangement::Stacked      ? "one above the other"
                : layout_.arrangement == gfx::Arrangement::SideBySide ? "side by side"
                : layout_.arrangement == gfx::Arrangement::MainScreen ? "the touch screen large, the top screen small"
                : layout_.arrangement == gfx::Arrangement::StackedMain ? "one above the other, the touch screen larger"
                : layout_.arrangement == gfx::Arrangement::SideColumn ? "the touch screen large, the top screen in a column"
                                                                      : "the touch screen alone",
                layout_.bottom_first ? ", touch screen first" : "",
                layout_.scaling == gfx::Scaling::WholeNumbers ? "whole-number scaling" : "filling the window",
                filter_name(filter_),
                layout_.gap,
                textures == ui::TextureFilter::Smooth       ? "smooth"
                : textures == ui::TextureFilter::ThreePoint ? "three-point"
                                                            : "sharp");
  }
}

// The window's sizes for the log: in the system's units, in pixels, the
// renderer's output (what the screens are laid out in) and the display's.
void GameScreen::log_window_sizes(const char* when) {
  int w = 0, h = 0, pw = 0, ph = 0, ow = 0, oh = 0;
  SDL_GetWindowSize(app_.window, &w, &h);
  SDL_GetWindowSizeInPixels(app_.window, &pw, &ph);
  SDL_GetCurrentRenderOutputSize(app_.renderer, &ow, &oh);
  SDL_Rect bounds{};
  const SDL_DisplayID display = SDL_GetDisplayForWindow(app_.window);
  SDL_GetDisplayBounds(display, &bounds);
  log::writef(log::Level::Info, "window",
              "sizes %s: window %d by %d, %d by %d pixels, drawn at %d by %d; display %d by %d, scale %.2f%s", when, w,
              h, pw, ph, ow, oh, bounds.w, bounds.h, static_cast<double>(SDL_GetWindowDisplayScale(app_.window)),
              (SDL_GetWindowFlags(app_.window) & SDL_WINDOW_FULLSCREEN) != 0 ? ", full screen" : "");
}

// Some time after the window was made full screen: where it does not cover
// its display, or is drawn at another size than it has (a change the
// system had not finished when the window was set up, as after the
// launcher's fixed-size window), it is made full screen once more, as
// switching it off and on does by hand.
void GameScreen::check_fullscreen() {
  if (fullscreen_check_at_ == 0 || frames_run_ < fullscreen_check_at_) return;
  fullscreen_check_at_ = 0;
  if (!fullscreen_applied_ || (SDL_GetWindowFlags(app_.window) & SDL_WINDOW_FULLSCREEN) == 0) return;
  int w = 0, h = 0, pw = 0, ph = 0, ow = 0, oh = 0;
  SDL_GetWindowSize(app_.window, &w, &h);
  SDL_GetWindowSizeInPixels(app_.window, &pw, &ph);
  SDL_GetCurrentRenderOutputSize(app_.renderer, &ow, &oh);
  SDL_Rect bounds{};
  if (!SDL_GetDisplayBounds(SDL_GetDisplayForWindow(app_.window), &bounds)) return;
  if (!gfx::fullscreen_wrong(w, h, bounds.w, bounds.h, pw, ph, ow, oh)) return;
  log_window_sizes("full screen, not covering the display");
  if (fullscreen_redone_) return;  // Once: never back and forth.
  fullscreen_redone_ = true;
  log::warning("window", "full screen did not cover the display; made full screen once more");
  SDL_SetWindowFullscreen(app_.window, false);
  SDL_SyncWindow(app_.window);
  SDL_SetWindowFullscreen(app_.window, true);
  SDL_SyncWindow(app_.window);
  enlarged_stale_ = {true, true};
  log_window_sizes("full screen once more");
}

bool GameScreen::frame() {
  ++frames_run_;
  check_fullscreen();
  view_ = FrameView::of(*console_, frames_run_);
  update_music();
  play_sound();
  keep_capture();
  update_title();
  if (!handle_events()) return false;
  if (menu_open_ && !run_menu()) return false;
  if (settings_stale()) apply_settings(false);
  read_input();
  const bool capture_last = app_.options.frames != 0 && frames_run_ == app_.options.frames && !app_.options.capture.empty();
  const bool capture_now = capture_last || (app_.options.capture_every != 0 && !app_.options.capture.empty() &&
                                            frames_run_ >= app_.options.capture_from && frames_run_ % app_.options.capture_every == 0);
  const bool show = app_.options.unthrottled || clock_.frame_done(SDL_GetTicksNS());
  // Late: the frame ended after the next was due (a frame left unshown, or
  // time dropped), as the emulation thread counts it when pipelined.
  late_ = !app_.options.unthrottled && (!show || clock_.drops() != late_drops_seen_);
  late_drops_seen_ = clock_.drops();
  if (clock_.drops() != drops_logged_) {
    const std::uint64_t now = SDL_GetTicksNS();
    if (drops_logged_at_ == 0 || now - drops_logged_at_ >= 10'000'000'000ull) {
      log::writef(log::Level::Info, "game",
                  "behind real time: the game runs slower than the console would (time dropped %" PRIu64
                  " times so far)",
                  clock_.drops());
      drops_logged_ = clock_.drops();
      drops_logged_at_ = now;
    }
  }
  if (!app_.options.dump_3d.empty() && frames_run_ == app_.options.frames) dump_3d();
  // Frame rate: where the game falls behind real time with the pictures
  // between (a frame left unshown, or time dropped), they are left out for
  // a while, longer each time, and the screen is drawn as with Original,
  // so that they never slow the game.
  bool rate_on = frame_rate_ != 0 && speed_now() == 1;
  if (rate_on && !app_.options.unthrottled) {
    if (!show || clock_.drops() != rate_drops_seen_) {
      rate_drops_seen_ = clock_.drops();
      if (frames_run_ >= rate_paused_until_) {
        rate_paused_until_ = frames_run_ + (kRatePause << std::min(rate_backoff_, 5u));
        if (rate_backoff_++ == 0)
          log::info("game", "frame rate: the game ran behind real time; the pictures between are left out for a while");
      }
    } else if (frames_run_ >= rate_paused_until_ + kRateSettled) {
      rate_backoff_ = 0;
    }
    rate_on = frames_run_ >= rate_paused_until_;
  }
  if (!show && !capture_now) {
    count_rates(true, false);
    return true;
  }
  return present_frame(capture_now, capture_last, rate_on);
}

// The pictures of the frame in view_: its own, and with Frame rate those
// between it and the next; each presented. Unthrottled, all of the frame's
// at once; else as the clock says, until the next frame is due.
bool GameScreen::present_frame(bool capture_now, bool capture_last, bool rate_on) {
  // Frame rate: the bottom screen is drawn by draw_between(), at the times
  // of its pictures. Unthrottled, those are evenly spaced on a clock of the
  // frames run, so that each is as it would be shown.
  const double step_ns = 1e9 * static_cast<double>(platform::FrameClock::kCyclesPerFrame) /
                         static_cast<double>(platform::FrameClock::kCyclesPerSecond);
  // With vsync, at most as many pictures as the screen refreshes: more
  // would each wait for a refresh, and the game would fall behind.
  // (Unthrottled, for tests and the frame log, the rate as chosen.)
  double rate = frame_rate_;
  if (rate != 0 && vsync_ && !app_.options.unthrottled) {
    const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(app_.window));
    if (mode != nullptr && mode->refresh_rate > 0) rate = std::min(rate, static_cast<double>(mode->refresh_rate));
  }
  if (!rate_on) rate = 0;
  const double slot_ns = rate != 0 ? 1e9 / rate : 0;
  const double frame_start_ns = static_cast<double>(view_.frame - 1) * step_ns;
  double next_slot = rate != 0 ? std::ceil(frame_start_ns / slot_ns) : 0;
  upload_screens(rate != 0);
  picture_in_frame_ = 0;
  for (bool first = true;; first = false) {
    if (rate != 0) {
      if (app_.options.unthrottled) {
        const double at_ns = std::max(next_slot * slot_ns, frame_start_ns);
        picture_ns_ = static_cast<std::uint64_t>(at_ns);
        draw_between((at_ns - frame_start_ns) / step_ns, first);
        next_slot += 1;
      } else {
        const std::uint64_t now = SDL_GetTicksNS();
        const auto slot = static_cast<std::uint64_t>(static_cast<double>(now) / slot_ns);
        // A picture for each slot of the rate's time, but not where it
        // would make the next step late.
        const bool time_left = static_cast<double>(clock_.until_due()) > 1.5 * between_cost_ns_ + 500'000.0;
        if (first || (slot != picture_slot_ && time_left)) {
          picture_slot_ = slot;
          picture_ns_ = now;
          if (draw_between(clock_.alpha(), first)) {
            const double cost = static_cast<double>(SDL_GetTicksNS() - now);
            between_cost_ns_ = between_cost_ns_ == 0 ? cost : 0.9 * between_cost_ns_ + 0.1 * cost;
          }
        }
      }
    }
    // With the frame log on, the filter passes are recorded and the wait
    // for the swapchain is made before the picture is presented, so that
    // each has a time of its own.
    {
      frame_log::Scope frame_log_scope(frame_log::kFilter);
      draw();
      if (frame_log::enabled()) SDL_FlushRenderer(app_.renderer);
    }
    // For tests (SD_CAPTURE_NOTES): the capture with the notes and hints
    // drawn over the picture, after draw_speed().
    const bool capture_here = (first || (rate != 0 && app_.options.unthrottled)) && capture_now;
    static const bool capture_notes = std::getenv("SD_CAPTURE_NOTES") != nullptr;
    if (capture_here && !capture_notes) capture(capture_last);
    if (first && capture_asked_) capture_this_frame();
    if (screenshot_asked_) save_screenshot();
    draw_speed();
    if (capture_here && capture_notes) capture(capture_last);
    if (frame_log::enabled() && app_.gpu != nullptr) {
      frame_log::Scope frame_log_scope(frame_log::kVsyncWait);
      SDL_WaitForGPUSwapchain(app_.gpu, app_.window);
    }
    {
      frame_log::Scope frame_log_scope(frame_log::kPresent);
      SDL_RenderPresent(app_.renderer);
    }
    if (frame_log::state().sync && app_.gpu != nullptr) {
      frame_log::Scope frame_log_scope(frame_log::kPresentGpu);
      SDL_WaitForGPUIdle(app_.gpu);
    }
    ++frame_log::state().counts.pictures;
    count_rates(first, true);
    ++picture_in_frame_;
    if (app_.options.unthrottled) {
      // The next picture of the rate, if its time is in this frame.
      if (rate != 0 && next_slot * slot_ns < frame_start_ns + step_ns) continue;
      break;
    }
    if (!vsync_) {
      std::uint64_t wait = clock_.until_due();
      // Frame rate: to the next picture's time, if that comes first.
      if (rate != 0) {
        const double next = (std::floor(static_cast<double>(SDL_GetTicksNS()) / slot_ns) + 1) * slot_ns;
        const double until = next - static_cast<double>(SDL_GetTicksNS());
        if (until > 0 && until < static_cast<double>(wait)) wait = static_cast<std::uint64_t>(until);
      }
      frame_log::Scope frame_log_scope(frame_log::kPaceWait);
      if (wait != 0) SDL_DelayPrecise(wait);
    }
    clock_.tick(SDL_GetTicksNS());
    if (clock_.step_due()) break;
    // Waiting for the next step: the window stays responsive.
    if (!handle_events()) return false;
    if (menu_open_) break;
  }
  return true;
}

// Pipelined (Worker threads; docs/DEVELOPMENT.md, "The thread model"): the
// emulation thread's part of frame(), at each frame's end. The input and
// the settings it uses come from the main thread (live_, config_); the
// frame's outputs go to it in a packet. Throttled, it keeps the console's
// pace on a clock of its own, and never waits for the screen.
bool GameScreen::emulation_frame() {
  bool held = false;
  {
    frame_log::Scope frame_log_scope(frame_log::kPaceWait);
    if (!pipe_->between_frames()) return false;
    held = pipe_->was_held();
  }
  // The time held (the menu, a setting changed) is no frame's.
  if (held) {
    emulation_clock_.restart(SDL_GetTicksNS());
    audio_.restart();  // Its sound starts again cleanly, not stretched.
    emulation_woke_ns_ = SDL_GetTicksNS();  // The time held is not work.
  }
  emulation_clock_.set_speed(speed_now());
  ++frames_run_;
  update_music();
  play_sound();
  LiveInput live;
  EmulationConfig config;
  {
    std::lock_guard<std::mutex> lock(live_mutex_);
    live = live_;
    config = config_;
  }
  apply_input(live, config);
  FramePacket& p = pipe_->free_packet();
  p.frame = frames_run_;
  p.capture_last = app_.options.frames != 0 && frames_run_ == app_.options.frames && !app_.options.capture.empty();
  p.capture_now = p.capture_last ||
                  (app_.options.capture_every != 0 && !app_.options.capture.empty() &&
                   frames_run_ >= app_.options.capture_from && frames_run_ % app_.options.capture_every == 0);
  {
    frame_log::Scope frame_log_scope(frame_log::kHost);
    p.take(*console_, config.between);
  }
  p.late = false;
  p.next_due_ns = 0;
  if (!app_.options.unthrottled) {
    const std::uint64_t now = SDL_GetTicksNS();
    p.late = !emulation_clock_.frame_done(now) || emulation_clock_.drops() != emulation_drops_;
    emulation_drops_ = emulation_clock_.drops();
    p.next_due_ns = now + emulation_clock_.until_due();
  }
  // The frame log's row so far: this thread's times and counts.
  p.logged = frame_log::enabled();
  if (p.logged) {
    frame_log::State& s = frame_log::state();
    frame_log::switch_to(s.current);
    std::copy(std::begin(s.spent), std::end(s.spent), std::begin(p.spent));
    p.switches = s.switches;
    p.counts = s.counts;
    const std::uint64_t executed = console_->machine().executed();
    const std::uint64_t interpreted = console_->machine().statistics().interpreted_instructions;
    p.instructions = executed - log_executed_;
    p.interpreted = interpreted - log_interpreted_;
    log_executed_ = executed;
    log_interpreted_ = interpreted;
    for (std::uint64_t& t : s.spent) t = 0;
    s.switches = 0;
    const frame_log::Counts kept = s.counts;
    s.counts = frame_log::Counts{};
    s.counts.edge_marking = kept.edge_marking;
    s.counts.anti_aliasing = kept.anti_aliasing;
    s.counts.fog = kept.fog;
  }
  const std::uint64_t handed_ns = SDL_GetTicksNS();
  if (emulation_woke_ns_ != 0 && handed_ns > emulation_woke_ns_)
    emulation_busy_ns_.fetch_add(handed_ns - emulation_woke_ns_, std::memory_order_relaxed);
  if (!pipe_->push(p)) return false;
  emulation_woke_ns_ = SDL_GetTicksNS();
  emulation_full_ns_.fetch_add(emulation_woke_ns_ - handed_ns, std::memory_order_relaxed);
  if (app_.options.unthrottled) return true;
  // The console's pace: asleep until the next frame is due.
  frame_log::Scope frame_log_scope(frame_log::kPaceWait);
  for (;;) {
    emulation_clock_.tick(SDL_GetTicksNS());
    if (emulation_clock_.step_due()) break;
    SDL_DelayPrecise(emulation_clock_.until_due());
  }
  emulation_woke_ns_ = SDL_GetTicksNS();
  return true;
}

// Pipelined: the main thread's loop, while the emulation thread runs. Each
// packet's capture is made, in order; the newest is drawn and shown, and
// with Frame rate the pictures between it and the next are made from it
// until the next comes. Unthrottled (tests), every packet is drawn as
// frame() draws it, so that every picture is as with Worker threads Off.
void GameScreen::run_pipelined() {
  publish_config();
  const double step_ns = 1e9 * static_cast<double>(platform::FrameClock::kCyclesPerFrame) /
                         static_cast<double>(platform::FrameClock::kCyclesPerSecond);
  const auto hold = [&](const auto& work) {
    hold_emulation();
    const bool go_on = work();
    release_emulation();
    return go_on;
  };
  for (;;) {
    if (!handle_events()) break;
    if (menu_open_ && !hold([&] { return run_menu(); })) break;
    if (settings_stale()) hold([&] {
        apply_settings(false);
        return true;
      });
    {
      const LiveInput live = sample_input(shown_packet_ != nullptr ? shown_packet_->hud_plan : nds::HudPlan{});
      std::lock_guard<std::mutex> lock(live_mutex_);
      live_ = live;
    }
    const bool unthrottled = app_.options.unthrottled;
    // The packets handed over: each one's capture, in order; the newest
    // drawn (unthrottled: each).
    FramePacket* newest = nullptr;
    while (FramePacket* p = pipe_->take()) {
      if (newest != nullptr) {
        finish_row(*newest);
        pipe_->give_back(newest);
        count_rates(true, false);
      }
      newest = p;
      if (unthrottled) {
        show_packet(*p, true);
        finish_row(*p);
        pipe_->give_back(shown_packet_);
        shown_packet_ = p;
        newest = nullptr;
        if (!handle_events()) break;
      } else {
        view_ = FrameView::of(*p);
        keep_capture();
        update_title();
      }
    }
    if (end_ != GameEnd::Running) break;
    if (newest != nullptr) {
      show_packet(*newest, false);
      finish_row(*newest);
      pipe_->give_back(shown_packet_);
      shown_packet_ = newest;
      continue;
    }
    if (pipe_->ended() && pipe_->waiting() == 0) break;
    // Frame rate: a picture between, at the next slot of the rate's time.
    const int rate = frame_rate_ != 0 && !unthrottled && shown_packet_ != nullptr && shown_packet_->between ? frame_rate_ : 0;
    double wait_ns = step_ns / 2;
    if (rate != 0) {
      double slot_ns = 1e9 / rate;
      if (vsync_) {
        const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(app_.window));
        if (mode != nullptr && mode->refresh_rate > 0) slot_ns = std::max(slot_ns, 1e9 / mode->refresh_rate);
      }
      const std::uint64_t now = SDL_GetTicksNS();
      const auto slot = static_cast<std::uint64_t>(static_cast<double>(now) / slot_ns);
      if (slot != picture_slot_) {
        picture_slot_ = slot;
        picture_ns_ = now;
        const double at = std::clamp(1.0 - (static_cast<double>(shown_packet_->next_due_ns) - static_cast<double>(now)) / step_ns,
                                     0.0, 0.999);
        if (draw_between(at, false)) {
          {
            frame_log::Scope frame_log_scope(frame_log::kFilter);
            draw();
          }
          draw_speed();
          wait_for_swapchain();
          {
            frame_log::Scope frame_log_scope(frame_log::kPresent);
            SDL_RenderPresent(app_.renderer);
          }
          ++frame_log::state().counts.pictures;
          ++picture_in_frame_;
          count_rates(false, true);
          continue;
        }
      }
      wait_ns = std::min(wait_ns, (std::floor(static_cast<double>(now) / slot_ns) + 1) * slot_ns - static_cast<double>(now));
    }
    // Nothing to show: asleep until a packet comes, or the next picture's
    // time.
    frame_log::Scope frame_log_scope(frame_log::kPaceWait);
    pipe_->wait(std::chrono::nanoseconds(static_cast<std::int64_t>(std::max(wait_ns, 100'000.0))));
  }
  // The emulation stops at its next frame (or now, if it waits for room).
  pipe_->stop();
}

// Pipelined: draws and shows `packet`'s own picture (after its capture,
// which unthrottled is made here too).
void GameScreen::show_packet(FramePacket& packet, bool unthrottled) {
  view_ = FrameView::of(packet);
  if (unthrottled) {
    keep_capture();
    present_frame(packet.capture_now, packet.capture_last, frame_rate_ != 0 && packet.between);
    return;
  }
  const bool rate = frame_rate_ != 0 && packet.between;
  upload_screens(rate);
  picture_in_frame_ = 0;
  if (rate) {
    const std::uint64_t now = SDL_GetTicksNS();
    picture_ns_ = now;
    const double step_ns = 1e9 * static_cast<double>(platform::FrameClock::kCyclesPerFrame) /
                           static_cast<double>(platform::FrameClock::kCyclesPerSecond);
    const double at =
        std::clamp(1.0 - (static_cast<double>(packet.next_due_ns) - static_cast<double>(now)) / step_ns, 0.0, 0.999);
    draw_between(at, true);
  }
  {
    frame_log::Scope frame_log_scope(frame_log::kFilter);
    draw();
  }
  if (capture_asked_) capture_this_frame();
  if (screenshot_asked_) save_screenshot();
  draw_speed();
  wait_for_swapchain();
  {
    frame_log::Scope frame_log_scope(frame_log::kPresent);
    SDL_RenderPresent(app_.renderer);
  }
  ++frame_log::state().counts.pictures;
  ++picture_in_frame_;
  count_rates(true, true);
}

// Pipelined: before a picture is presented, until the graphics hardware has
// room for it. The main thread hands it work (each packet's capture, the
// pictures) faster than a slow one does it; without a wait, the work and what
// it holds would pile up without end. Only the main thread waits here.
void GameScreen::wait_for_swapchain() {
  // The picture's passes are all handed over: the GPU's backlog is counted
  // by pictures (Hardware3D::set_most_in_flight).
  hardware_.picture_done();
  if (app_.gpu == nullptr) return;
  frame_log::Scope frame_log_scope(frame_log::kVsyncWait);
  SDL_WaitForGPUSwapchain(app_.gpu, app_.window);
}

// Pipelined: the frame log's row of `packet`: the emulation thread's times
// and counts with the main thread's since the row before.
void GameScreen::finish_row(FramePacket& packet) {
  if (!packet.logged || !frame_log::enabled()) return;
  frame_log::State& s = frame_log::state();
  frame_log::switch_to(s.current);
  const double per_us = frame_log_ ? frame_log_->ticks_per_us() : ticks_per_us_;
  Row row;
  row.frame = packet.frame;
  std::uint64_t spent[frame_log::kColumns] = {};
  double main_total = 0, emulation_total = 0;
  for (int i = 0; i < frame_log::kColumns; ++i) {
    spent[i] = packet.spent[i] + s.spent[i];
    main_total += static_cast<double>(s.spent[i]);
    emulation_total += static_cast<double>(packet.spent[i]);
  }
  row.spent = spent;
  row.switches = packet.switches + s.switches;
  frame_log::Counts counts = packet.counts;
  const frame_log::Counts& m = s.counts;
  counts.gpu_vertices += m.gpu_vertices;
  counts.scene_draws += m.scene_draws;
  counts.scene_textures += m.scene_textures;
  counts.textures_decoded += m.textures_decoded;
  counts.decoded_bytes += m.decoded_bytes;
  counts.textures_uploaded += m.textures_uploaded;
  counts.texture_bytes += m.texture_bytes;
  counts.screen_bytes += m.screen_bytes;
  counts.vertex_bytes += m.vertex_bytes;
  counts.bank_bytes += m.bank_bytes;
  counts.raster_bytes += m.raster_bytes;
  counts.video_bytes += m.video_bytes;
  counts.gpu_captures += m.gpu_captures;
  counts.pictures += m.pictures;
  counts.capture_textures += m.capture_textures;
  counts.targets_made += m.targets_made;
  counts.capture_made = counts.capture_made || m.capture_made;
  counts.raster_ran = counts.raster_ran || m.raster_ran;
  row.counts = &counts;
  row.instructions = packet.instructions;
  row.interpreted = packet.interpreted;
  row.main_control = packet.main_control;
  row.main_thread_us = main_total / per_us;
  row.emulation_thread_us = emulation_total / per_us;
  row.late = packet.late;
  const FrameView view = view_;
  view_ = FrameView::of(packet);
  write_row(row);
  view_ = view;
  for (std::uint64_t& t : s.spent) t = 0;
  s.switches = 0;
  s.counts = frame_log::Counts{};
}

// The frame log's row: the times since the last row (they add
// up to total_us), then counts, then flags.
void GameScreen::log_frame() {
  if (!frame_log::enabled()) return;
  frame_log::State& s = frame_log::state();
  frame_log::switch_to(s.current);  // The times up to now.
  const double per_us = frame_log_ ? frame_log_->ticks_per_us() : ticks_per_us_;
  Row row;
  row.frame = frames_run_;
  row.spent = s.spent;
  row.switches = s.switches;
  row.counts = &s.counts;
  const std::uint64_t executed = console_->machine().executed();
  const std::uint64_t interpreted = console_->machine().statistics().interpreted_instructions;
  row.instructions = executed - log_executed_;
  row.interpreted = interpreted - log_interpreted_;
  log_executed_ = executed;
  log_interpreted_ = interpreted;
  row.main_control = console_->display().main_engine().control();
  double total = 0;
  for (std::uint64_t t : s.spent) total += static_cast<double>(t);
  row.main_thread_us = total / per_us;
  row.late = late_;
  write_row(row);
  // The next row: times from now; the scene's flags stay until the next scene.
  for (std::uint64_t& t : s.spent) t = 0;
  s.switches = 0;
  const frame_log::Counts kept = s.counts;
  s.counts = frame_log::Counts{};
  s.counts.edge_marking = kept.edge_marking;
  s.counts.anti_aliasing = kept.anti_aliasing;
  s.counts.fog = kept.fog;
}

void GameScreen::write_row(const Row& row) {
  const double per_us = frame_log_ ? frame_log_->ticks_per_us() : ticks_per_us_;
  const frame_log::State& s = frame_log::state();
  const bool hardware = hardware_.is_open() && !hardware_failed_ && ui::hardware_3d(app_.settings);
  if (row_names_.empty()) {
    std::vector<std::string>& names = row_names_;
    names = {"frame", "total_us"};
    for (const char* n : frame_log::kColumnNames) names.emplace_back(n);
    for (const char* n : {"arm9_instructions", "interpreted_instructions", "polygons", "vertices", "gpu_vertices", "scene_draws",
                          "scene_textures", "textures_decoded", "decoded_bytes", "textures_uploaded", "texture_bytes",
                          "screen_bytes", "video_bytes", "vertex_bytes", "bank_bytes", "raster_bytes", "gpu_captures", "pictures",
                          "capture_textures", "timer_switches", "shown", "gpu_3d", "3d_top", "3d_bottom", "capture_made", "capture_shown",
                          "raster_ran", "edge_marking", "anti_aliasing", "fog", "scale", "main_on_top",
                          "main_thread_us", "emulation_thread_us", "late"})
      names.emplace_back(n);
  }
  if (frame_log_ && !frame_log_->started()) {
    std::string driver = "none", device = "none", version;
    if (app_.gpu != nullptr) {
      if (const char* d = SDL_GetGPUDeviceDriver(app_.gpu)) driver = d;
      const SDL_PropertiesID props = SDL_GetGPUDeviceProperties(app_.gpu);
      if (const char* n = SDL_GetStringProperty(props, SDL_PROP_GPU_DEVICE_NAME_STRING, nullptr)) device = n;
      const char* dn = SDL_GetStringProperty(props, SDL_PROP_GPU_DEVICE_DRIVER_NAME_STRING, nullptr);
      const char* dv = SDL_GetStringProperty(props, SDL_PROP_GPU_DEVICE_DRIVER_VERSION_STRING, nullptr);
      const char* di = SDL_GetStringProperty(props, SDL_PROP_GPU_DEVICE_DRIVER_INFO_STRING, nullptr);
      version = std::string(dn != nullptr ? dn : "") + (dv != nullptr ? std::string(" ") + dv : "") +
                (di != nullptr ? std::string(" (") + di + ")" : "");
    }
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(app_.window, &w, &h);
    const int scale = scale_3d();
    const char* filter = filter_name(filter_);
    char line[1024];
    std::snprintf(line, sizeof line,
                  "Silver Dawn frame log | GPU driver: %s, %s | device: %s | window: %d x %d | 3D resolution: %dx "
                  "(%d x %d, setting %s) | screen filter: %s | renderer: %s, 3D by %s | mode: %s",
                  driver.c_str(), version.empty() ? "version unknown" : version.c_str(), device.c_str(), w, h, scale,
                  256 * scale, 192 * scale, app_.settings.choice(ui::key::k3DResolution).c_str(), filter,
                  SDL_GetRendererName(app_.renderer) != nullptr ? SDL_GetRendererName(app_.renderer) : "none",
                  hardware ? "the graphics hardware" : "the processor",
                  s.sync ? "sync (each GPU pass is waited for: its time is its GPU time; the frame rate is lower)"
                         : "normal (CPU times only: GPU passes are not waited for)");
    char second[512];
    std::snprintf(second, sizeof second,
                  "times in microseconds, each frame split so that the times add up to total_us; the timer costs "
                  "about %.0f ns a switch (timer_switches); vsync %s; game code: %s",
                  frame_log_->ns_per_switch(), vsync_ ? "on" : "off", title_.c_str());
    frame_log_->start({line, second}, row_names_);
  }
  std::vector<double> v;
  v.reserve(80);
  v.push_back(static_cast<double>(row.frame));
  double total = 0;
  for (int i = 0; i < frame_log::kColumns; ++i) total += static_cast<double>(row.spent[i]);
  v.push_back(total / per_us);
  for (int i = 0; i < frame_log::kColumns; ++i) v.push_back(static_cast<double>(row.spent[i]) / per_us);
  const std::uint64_t all = row.instructions, by_interpreter = row.interpreted;
  const frame_log::Counts& c = *row.counts;
  for (std::uint64_t n : {all - std::min(all, by_interpreter), by_interpreter, c.polygons, c.vertices, c.gpu_vertices, c.scene_draws,
                          c.scene_textures, c.textures_decoded, c.decoded_bytes, c.textures_uploaded, c.texture_bytes,
                          c.screen_bytes, c.video_bytes, c.vertex_bytes, c.bank_bytes, c.raster_bytes, c.gpu_captures, c.pictures,
                          c.capture_textures, row.switches})
    v.push_back(static_cast<double>(n));
  const FrameView& view = view_;
  const bool main_on_top = (view.power_control & nds::Display::kMainOnTop) != 0;
  const std::uint32_t control = row.main_control;
  const bool main_3d = (control & 0x108u) == 0x108u && ((control >> 16) & 3) == 1;
  const auto filled = [&](int i) { return view.fills[static_cast<std::size_t>(i)]->fill != nds::Display::Fill::kNone; };
  const auto captured = [&](int i) { return view.fills[static_cast<std::size_t>(i)]->fill == nds::Display::Fill::kCapture; };
  const bool top_3d = filled(0) || (main_on_top && main_3d), bottom_3d = filled(1) || (!main_on_top && main_3d);
  for (bool f : {c.pictures != 0, hardware, top_3d, bottom_3d, c.capture_made, captured(0) || captured(1), c.raster_ran,
                 c.edge_marking, c.anti_aliasing, c.fog})
    v.push_back(f ? 1 : 0);
  v.push_back(hardware ? scale_3d() : 1);
  v.push_back(main_on_top ? 1 : 0);
  v.push_back(row.main_thread_us);
  v.push_back(row.emulation_thread_us);
  v.push_back(row.late ? 1 : 0);
  if (frame_log_) frame_log_->row(v);
  row_values_ = v;
  if (perf_) {
    debug::PerfFrame f;
    f.frame = row.frame;
    f.total_us = total / per_us;
    for (std::size_t i = 0; i < f.us.size(); ++i) f.us[i] = static_cast<float>(static_cast<double>(row.spent[i]) / per_us);
    f.polygons = static_cast<std::uint32_t>(c.polygons);
    f.vertices = static_cast<std::uint32_t>(c.vertices);
    f.shown = c.pictures != 0;
    f.top_3d = top_3d;
    f.bottom_3d = bottom_3d;
    f.capture_shown = captured(0) || captured(1);
    f.top_2d_gpu = view.lines[0]->by_hardware;
    f.bottom_2d_gpu = view.lines[1]->by_hardware;
    f.gpu_3d = hardware;
    if (c.textures_uploaded != 0) f.events |= debug::kEventAtlasRefill;
    if (c.targets_made != 0) f.events |= debug::kEventPipeline;
    if (c.gpu_captures != 0 || c.capture_made || captured_this_frame_) f.events |= debug::kEventCapture;
    perf_->add(f);
  }
  captured_this_frame_ = false;
  if (!capture_row_pending_.empty()) {
    write_capture_row(capture_row_pending_);
    capture_row_pending_.clear();
  }
}

void GameScreen::switch_bottom_screen_only() {
  for (const auto& [key, value] : ui::bottom_screen_switch(app_.settings)) app_.set_setting(key, value);
}

bool GameScreen::handle_window_key(const SDL_KeyboardEvent& k) {
  if (k.scancode != SDL_SCANCODE_UNKNOWN && k.scancode == bottom_only_key_) {
    switch_bottom_screen_only();
    return true;
  }
  // Alt+Enter: full screen, whatever is bound to it.
  if (k.scancode == SDL_SCANCODE_RETURN && (k.mod & SDL_KMOD_ALT) != 0) {
    window_hotkey(ui::Hotkey::FullScreen);
    return true;
  }
  for (const WindowKey& w : window_keys_) {
    if (k.scancode != SDL_SCANCODE_UNKNOWN && k.scancode == w.key) {
      window_hotkey(w.hotkey);
      return true;
    }
  }
  if (k.scancode == SDL_SCANCODE_TAB) {
    // Large touch screen, one above the other with the touch screen larger,
    // one above the other, side by side.
    const std::string& now = app_.settings.choice(key::kArrangement);
    app_.set_setting(key::kArrangement, now == "side_column"    ? "main_screen"
                                        : now == "main_screen"  ? "stacked_main"
                                        : now == "stacked_main" ? "stacked"
                                        : now == "stacked"      ? "side_by_side"
                                                                : "side_column");
    return true;
  }
  return false;
}

bool GameScreen::opens_menu(const SDL_GamepadButtonEvent& button) const {
  const char* name = SDL_GetGamepadStringForButton(static_cast<SDL_GamepadButton>(button.button));
  return name != nullptr && ui::opens_menu(app_.settings, name, false);
}

void GameScreen::window_hotkey(ui::Hotkey hotkey) {
  switch (hotkey) {
    case ui::Hotkey::FullScreen:
      app_.set_setting(key::kFullscreen, app_.settings.toggle(key::kFullscreen) ? "off" : "on");
      break;
    case ui::Hotkey::TopScreenPicture:
      app_.set_setting(key::kTopOverlay, app_.settings.toggle(key::kTopOverlay) ? "off" : "on");
      break;
    case ui::Hotkey::Scaling:
      app_.set_setting(key::kScaling, app_.settings.choice(key::kScaling) == "whole" ? "fill" : "whole");
      break;
    case ui::Hotkey::Screenshot: screenshot_asked_ = true; break;
    case ui::Hotkey::RecordClip: toggle_clip(); break;
    default: break;
  }
}

// --menu-page: one of its pages, [language:]page[@WIDTHxHEIGHT] (de, en,
// it, fr, es; main, settings or settings-N, djinn, treasure, practice), shown.
void GameScreen::start_menu_shot() {
  std::string item = menu_shots_[menu_shot_index_];
  if (const std::size_t colon = item.find(':'); colon != std::string::npos) {
    const std::string language = item.substr(0, colon);
    i18n::set_language(language == "de"   ? i18n::Language::German
                       : language == "it" ? i18n::Language::Italian
                       : language == "fr" ? i18n::Language::French
                       : language == "es" ? i18n::Language::Spanish
                                          : i18n::Language::English);
    item = item.substr(colon + 1);
  }
  if (const std::size_t at = item.find('@'); at != std::string::npos) {
    int width = 0, height = 0;
    if (std::sscanf(item.c_str() + at + 1, "%dx%d", &width, &height) == 2 && width > 0 && height > 0) {
      SDL_SetWindowSize(app_.window, width, height);
      SDL_SyncWindow(app_.window);
    }
    item = item.substr(0, at);
  }
  menu_page_ = item == "djinn"      ? MenuPage::Djinn
               : item == "treasure" ? MenuPage::Treasure
               : item == "practice" ? MenuPage::Practice
               : item.rfind("settings", 0) == 0 ? MenuPage::Settings
                                                : MenuPage::Main;
  if (item.size() > 9 && item.rfind("settings-", 0) == 0)
    book_.set_chapter(static_cast<std::size_t>(std::max(1, std::atoi(item.c_str() + 9)) - 1));
  practice_choice_loaded_ = false;
  djinn_hint_ = false;
}

// Its picture: to --capture, or with more than one page to FILE-N.bmp, N
// counting them from 1.
void GameScreen::write_menu_shot() {
  if (app_.options.capture.empty()) return;
  std::filesystem::path file = app_.options.capture;
  if (menu_shots_.size() > 1)
    file.replace_filename(file.stem().string() + "-" + std::to_string(menu_shot_index_ + 1) + file.extension().string());
  SDL_Surface* surface = SDL_RenderReadPixels(app_.renderer, nullptr);
  if (surface == nullptr) return;
  if (SDL_SaveBMP(surface, file.string().c_str())) log::info("window", "the menu's picture was written to " + file.string());
  SDL_DestroySurface(surface);
}

bool GameScreen::handle_events() {
  // --record: its clip is done (by its length, or it could not go on): so
  // is the run.
  if (record_started_ && !clip_.recording()) {
    end_ = GameEnd::Quit;
    return false;
  }
  // --menu-page: the menu opened on its pages for their pictures, at the
  // last frame.
  if (!app_.options.menu_page.empty() && !menu_shot_ && app_.options.frames != 0 &&
      frames_run_ + 1 >= app_.options.frames) {
    menu_shot_ = true;
    menu_shot_frames_ = 0;
    std::string list = app_.options.menu_page;
    for (std::size_t at = 0; at <= list.size();) {
      const std::size_t comma = std::min(list.find(',', at), list.size());
      if (comma > at) menu_shots_.push_back(list.substr(at, comma - at));
      at = comma + 1;
    }
    if (!menu_shots_.empty()) {
      start_menu_shot();
      menu_first_page_ = menu_page_;
      menu_open_ = true;
    }
  }
  // For tests: the menu opened at these frames, for a few of its pictures
  // each (SD_MENU_AT=FRAME,FRAME...).
  if (!menu_open_ && menu_at_next_ < menu_at_.size() && view_.frame >= menu_at_[menu_at_next_]) {
    ++menu_at_next_;
    menu_open_ = true;
    scripted_menu_pictures_ = 10;
    log::info("game", "the menu is opened, for a test");
  }
  // For tests: the Screenshot hotkey pressed at this frame (SD_SCREENSHOT_AT).
  if (!screenshot_tested_)
    if (const char* e = std::getenv("SD_SCREENSHOT_AT"); e != nullptr && view_.frame >= std::strtoull(e, nullptr, 10)) {
      screenshot_tested_ = true;
      window_hotkey(ui::Hotkey::Screenshot);
      log::info("game", "the Screenshot hotkey is pressed, for a test");
    }
  // For tests: the Record a video hotkey (F8) pressed at the first frame and
  // again at the second (SD_CLIP_AT=START,END), as a player does.
  if (clip_presses_tested_ < 2)
    if (const char* e = std::getenv("SD_CLIP_AT"); e != nullptr) {
      unsigned long long first = 0, second = 0;
      if (std::sscanf(e, "%llu,%llu", &first, &second) == 2 &&
          view_.frame >= (clip_presses_tested_ == 0 ? first : second)) {
        ++clip_presses_tested_;
        window_hotkey(ui::Hotkey::RecordClip);
        log::info("game", "the Record a video hotkey is pressed, for a test");
      }
    }
  if (practice_wanted_.load() && std::getenv("SD_PRACTICE") != nullptr) {
    // For tests: the choice given (enemy,count,strength) in place of the
    // window, which waits for the player.
    practice_wanted_ = false;
    unsigned enemy = 0;
    int count = 1, strength = 100;
    if (std::sscanf(std::getenv("SD_PRACTICE"), "%u,%d,%d", &enemy, &count, &strength) >= 1) {
      game::PracticeSetup setup;
      setup.enemies.push_back({enemy, count});
      setup.strength = strength;
      practice_.set(setup);
      log::info("game", "practice battle chosen, for a test: enemy " + std::to_string(enemy) + " x" +
                            std::to_string(count) + " at " + std::to_string(strength) + "%");
    }
  }
  if (practice_wanted_.exchange(false)) {
    menu_first_page_ = MenuPage::Practice;
    menu_open_ = true;
    practice_choice_loaded_ = false;
  }
  send_scripted_clicks();
  if (test_unsaved_quit_ != 0 && !test_unsaved_quit_sent_ && view_.frame >= test_unsaved_quit_) {
    // For tests (SD_UNSAVED_QUIT): the window is closed as if the game had
    // not been saved for a while, which asks first.
    test_unsaved_quit_sent_ = true;
    log::info("game", "the window is closed with unsaved play, for a test");
    SDL_Event quit{};
    quit.type = SDL_EVENT_QUIT;
    SDL_PushEvent(&quit);
  }
  SDL_Event event;
  while (SDL_PollEvent(&event)) {
    // The device used last, for the menus' glyphs and hints.
    app_.gui.note_input(event);
    switch (event.type) {
      case SDL_EVENT_QUIT:
        if (!leave_anyway(false)) break;
        log::info("window", "closed");
        end_ = GameEnd::Quit;
        return false;
      case SDL_EVENT_KEY_DOWN:
        if (event.key.repeat) break;
        // Escape, or the key bound to Silver Dawn's menu.
        if (ui::opens_menu(app_.settings, SDL_GetScancodeName(event.key.scancode), true)) {
          // While the hint that the game runs slowly shows: its buttons.
          if (slow_hint_until_ != 0) menu_first_page_ = MenuPage::SlowHint;
          menu_open_ = true;
        } else if (!debug_hotkey(event.key.scancode, SDL_GAMEPAD_BUTTON_INVALID)) {
          handle_window_key(event.key);
        }
        break;
      case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        // Guide, or the button bound to Silver Dawn's menu (L4 on a Steam
        // Deck, where Steam keeps Guide).
        if (opens_menu(event.gbutton)) {
          if (slow_hint_until_ != 0) menu_first_page_ = MenuPage::SlowHint;
          menu_open_ = true;
        }
        else if (debug_hotkey(SDL_SCANCODE_UNKNOWN, static_cast<SDL_GamepadButton>(event.gbutton.button))) break;
        else if (bottom_only_button_ != SDL_GAMEPAD_BUTTON_INVALID && event.gbutton.button == bottom_only_button_)
          switch_bottom_screen_only();
        else
          for (const WindowKey& w : window_keys_)
            if (w.button != SDL_GAMEPAD_BUTTON_INVALID && event.gbutton.button == w.button) window_hotkey(w.hotkey);
        break;
      case SDL_EVENT_MOUSE_MOTION:
        break;
      case SDL_EVENT_MOUSE_WHEEL:
        // The mouse wheel goes to the game's own menu: it opens it on the
        // field and turns its pages (game/menu_wheel.h), on the emulation
        // thread with the buttons. The field's camera is not moved by the
        // mouse: it can only show what the game drew for its own view, and
        // turned or tilted the floor goes missing and everything seems to
        // fall through it.
        if (const int notches = game::MenuWheel::notches(wheel_rest_, event.wheel.y,
                                                         event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED);
            notches != 0) {
          // While the Psynergy wheel is open it steps through its elements.
          if (wheel_view_.is_open()) wheel_view_.turn(notches);
          else wheel_turns_.fetch_add(notches);
        }
        break;
      case SDL_EVENT_MOUSE_BUTTON_DOWN: {
        // On the hint that the game runs slowly: its buttons, not the game.
        if (event.button.button == SDL_BUTTON_LEFT && slow_hint_click(event.button.x, event.button.y)) break;
        // The toast of a saved video: its button opens the videos folder;
        // a click elsewhere on it does nothing (it is not the touch screen).
        if (clip_.on_toast(event.button.x, event.button.y)) {
          if (event.button.button == SDL_BUTTON_LEFT && clip_.on_button(event.button.x, event.button.y))
            clip_.open_folder_of_toast();
          break;
        }
        // The middle button: the game's own camera again, and in the game's
        // menu a press of the wheel closes it (game/menu_wheel.h).
        if (event.button.button == SDL_BUTTON_MIDDLE) {
          camera_ = {};
          wheel_pressed_ = true;
        }
        const SDL_FPoint at{event.button.x, event.button.y};
        const bool on_djinn = djinn_plate_.w > 0 && SDL_PointInRectFloat(&at, &djinn_plate_);
        const bool on_treasure = treasure_plate_.w > 0 && SDL_PointInRectFloat(&at, &treasure_plate_);
        // The right button where the wheel may not open: why, in the log
        // (once in a while), so that a report says it. Not in a battle,
        // where a right click is B for its commands.
        if (event.button.button == SDL_BUTTON_RIGHT && !wheel_ready_.load() && !menu_open_ && !wheel_battle_.load() &&
            app_.settings.toggle(key::kPsynergyWheel)) {
          const std::uint64_t now = SDL_GetTicks();
          if (const char* waits = wheel_waits_.load(); waits != nullptr && now >= wheel_waits_told_ + kWheelWaitsEvery) {
            wheel_waits_told_ = now;
            log::info("input", std::string("the Psynergy wheel waits: ") + waits);
          }
        }
        // In the game's menu and in a battle a click, wherever it is, is A
        // (left) or B (right) (game/menu_wheel.h), not a touch: but not on
        // the side column's plates, the quick heal's slot or the Psynergy
        // wheel, which are Silver Dawn's own.
        if (event.button.button == SDL_BUTTON_LEFT || event.button.button == SDL_BUTTON_RIGHT) {
          const bool left = event.button.button == SDL_BUTTON_LEFT;
          const std::uint32_t button = game::MenuWheel::clicks(
              app_.settings.toggle(key::kMenuClicks), menu_shown_.load(),
              menu_open_ || on_djinn || on_treasure || over_slot_ || wheel_view_.is_open(),
              left ? game::MenuWheel::Mouse::Left : game::MenuWheel::Mouse::Right);
          if (left) {
            // On one of the game's elements the stylus, elsewhere A when let
            // go without moving (game/menu_click.h).
            std::optional<game::MenuClick::Point> point;
            float rx = 0, ry = 0;
            if (SDL_RenderCoordinatesFromWindow(app_.renderer, event.button.x, event.button.y, &rx, &ry))
              if (const auto p = gfx::touch_point(screens_, rx, ry, mouse_moves_)) point = game::MenuClick::Point{p->x, p->y};
            bool on_element = false;
            std::optional<game::MenuClick::Point> aim;
            std::size_t elements = 0;
            if (button != 0 && point) {
              const std::lock_guard<std::mutex> lock(elements_mutex_);
              // On a screen of rows of text the whole touch screen is the
              // game's (MenuWheel::confirms_beside()); elsewhere an element
              // is touched at its centre.
              const std::optional<game::MenuElements::Aim> on = game::MenuElements::aim(elements_, point->x, point->y);
              on_element = !confirms_beside_.load() || on.has_value();
              if (on && confirms_beside_.load()) aim = game::MenuClick::Point{on->x, on->y};
              elements = elements_.size();
            }
            left_click_.press(button != 0, point, on_element, aim);
            if (button != 0) {
              log::writef(log::Level::Debug, "input", "a left press at %d,%d of the touch screen, %s (%zu elements)",
                          point ? point->x : -1, point ? point->y : -1,
                          on_element ? "on one of the game's elements: the stylus"
                                     : "beside the game's elements: A when let go without moving",
                          elements);
              break;
            }
          } else if (button != 0) {
            click_button_.store(button);
            break;
          }
        }
        // The right button, held on the field: the Psynergy wheel.
        if (event.button.button == SDL_BUTTON_RIGHT && wheel_ready_.load() && !menu_open_) {
          wheel_view_.open(ImVec2(event.button.x, event.button.y));
          wheel_open_.store(true);
        }
        // The side column's Djinn line: the Djinn page.
        if (event.button.button == SDL_BUTTON_LEFT && on_djinn) {
          menu_first_page_ = MenuPage::Djinn;
          menu_open_ = true;
        }
        // And its treasure line: the treasure page.
        if (event.button.button == SDL_BUTTON_LEFT && on_treasure) {
          menu_first_page_ = MenuPage::Treasure;
          menu_open_ = true;
        }
        break;
      }
      case SDL_EVENT_MOUSE_BUTTON_UP:
        // Let go: what the wheel points at is cast (game/psynergy_wheel.h).
        if (event.button.button == SDL_BUTTON_RIGHT && wheel_view_.is_open()) {
          if (const std::uint16_t chosen = wheel_view_.chosen(); chosen != 0) wheel_cast_.store(chosen);
          wheel_view_.close();
          wheel_open_.store(false);
        }
        break;
      case SDL_EVENT_GAMEPAD_ADDED:
        add_gamepad(event.gdevice.which);
        break;
      case SDL_EVENT_GAMEPAD_REMOVED:
        remove_gamepad(event.gdevice.which);
        break;
      case SDL_EVENT_WINDOW_FOCUS_LOST:
        log::debug("window", "lost the keyboard");
        break;
      case SDL_EVENT_WINDOW_FOCUS_GAINED:
        log::debug("window", "has the keyboard");
        break;
      case SDL_EVENT_RENDER_TARGETS_RESET:
        // The enlarged screens' contents were lost: made again.
        enlarged_stale_ = {true, true};
        break;
      case SDL_EVENT_RENDER_DEVICE_RESET:
        log::warning("window", "the graphics device was reset");
        if (perf_) perf_->note(view_.frame, "device_lost", "the graphics device was reset (SDL_EVENT_RENDER_DEVICE_RESET)");
        enlarged_stale_ = {true, true};
        break;
      case SDL_EVENT_WINDOW_RESIZED:
        log::writef(log::Level::Debug, "window", "%d by %d", event.window.data1, event.window.data2);
        break;
      case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        // The first only, in the log as Info: the sizes after it.
        if (!resize_logged_) {
          resize_logged_ = true;
          log_window_sizes("after the first resize");
        }
        break;
      default:
        break;
    }
    // The program's screens follow the display's scale even while hidden.
    if (event.type == SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED) app_.gui.process_event(event);
  }
  return true;
}

void GameScreen::add_gamepad(SDL_JoystickID id) {
  for (SDL_Gamepad* pad : gamepads_)
    if (SDL_GetGamepadID(pad) == id) return;
  if (SDL_Gamepad* pad = SDL_OpenGamepad(id)) {
    gamepads_.push_back(pad);
    const char* name = SDL_GetGamepadName(pad);
    log::info("input", std::string("controller connected: ") + (name != nullptr ? name : "(no name)"));
  } else {
    log::warning("input", std::string("a controller could not be opened: ") + SDL_GetError());
  }
}

void GameScreen::remove_gamepad(SDL_JoystickID id) {
  for (auto it = gamepads_.begin(); it != gamepads_.end(); ++it) {
    if (SDL_GetGamepadID(*it) == id) {
      const char* name = SDL_GetGamepadName(*it);
      log::info("input", std::string("controller disconnected: ") + (name != nullptr ? name : "(no name)"));
      SDL_CloseGamepad(*it);
      gamepads_.erase(it);
      return;
    }
  }
}

void GameScreen::read_input() {
  apply_input(sample_input(console_->display().hud_plan()), emulation_config());
}

GameScreen::EmulationConfig GameScreen::emulation_config() const {
  EmulationConfig c;
  // The scene is made during the frame, for the resolution it is drawn at.
  c.fine_positions = app_.settings.toggle(key::kFineCoordinates) && scale_3d() > 1;
  // The HUD moves by a side's width, in whole DS pixels; with the HUD
  // centred, only a frame around the whole picture does (an effect over it,
  // not a part of the HUD).
  c.hud_shift = wide_ ? Hardware3D::side_shift(scale_3d(), aspect_) : 0;
  c.hud_elements = wide_hud_;
  // The modern versions of the effects, as Hardware3D::modern_effects().
  c.modern_effects = scale_3d() > 1 || wide_;
  c.between = frame_rate_ != 0 || scenes_recorded_;
  c.hud_touch = wide_hud_ && layout_.wide_screen == 1;
  c.analog_walking = app_.settings.toggle(key::kAnalogWalking);
  c.skip_opening = app_.settings.toggle(key::kSkipOpening);
  const std::string follow = app_.settings.choice(key::kPartyFollow);
  c.party_follow = follow == "1" ? 1 : follow == "2" ? 2 : follow == "3" ? 3 : 0;
  const std::string battle = app_.settings.choice(key::kBattleSpeed);
  c.battle_speed = battle == "4" ? 4 : battle == "2" ? 2 : 1;
  const std::string walk = app_.settings.choice(key::kWalkSpeed);
  c.walk_speed = walk == "1.5" ? 1.5 : walk == "2" ? 2 : walk == "3" ? 3 : 1;
  c.enemy_hp = app_.settings.toggle(key::kEnemyHp);
  c.quick_heal = app_.settings.toggle(key::kQuickHeal);
  c.psynergy_wheel = app_.settings.toggle(key::kPsynergyWheel);
  c.hd_text = app_.settings.toggle(key::kHdText);
  c.more_memory = app_.settings.toggle(key::kMoreMemory);
  c.more_texture_memory = app_.settings.toggle(key::kMoreTextureMemory);
  const std::string room = app_.settings.choice(key::kPolygonRoom);
  c.polygon_room = room == "1" ? 1 : room == "2" ? 2 : 4;
  const std::string battles = app_.settings.choice(key::kEncounterRate);
  using Rate = game::EncounterRate::Rate;
  c.encounter_rate = battles == "half" ? Rate::Half : battles == "double" ? Rate::Double : battles == "off" ? Rate::Off : Rate::Normal;
  return c;
}

void GameScreen::publish_config() {
  const EmulationConfig c = emulation_config();
  std::lock_guard<std::mutex> lock(live_mutex_);
  config_ = c;
}

namespace {

// The widescreen HUD's moved elements on the touch screen.
std::vector<gfx::TouchMove> touch_moves(const nds::HudPlan& plan) {
  std::vector<gfx::TouchMove> moves;
  for (unsigned i = 0; i < plan.touch_count; ++i) {
    const nds::HudPlan::Touch& t = plan.touches[i];
    moves.push_back({t.x0, t.y0, t.x1, t.y1, t.dx});
  }
  return moves;
}

}  // namespace

GameScreen::LiveInput GameScreen::sample_input(const nds::HudPlan& plan) {
  LiveInput live;
  // Keys only count while the window has the keyboard: SDL clears its key
  // state when the focus goes.
  int key_count = 0;
  const bool* keys = SDL_GetKeyboardState(&key_count);
  for (const Key& k : keys_)
    if (static_cast<int>(k.code) < key_count && keys[k.code]) live.held |= k.bit;
  // The left stick pushed furthest, of all the controllers.
  const auto reach = [](int x, int y) { return static_cast<long long>(x) * x + static_cast<long long>(y) * y; };
  for (SDL_Gamepad* pad : gamepads_) {
    for (const PadButton& b : pad_buttons_)
      if (SDL_GetGamepadButton(pad, b.button)) live.held |= b.bit;
    const int x = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX), y = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY);
    if (reach(x, y) > reach(live.stick_x, live.stick_y)) {
      live.stick_x = x;
      live.stick_y = y;
    }
    if (SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) >= input::kTriggerThreshold)
      live.held |= input::bit(input::DsButton::L);
    if (SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) >= input::kTriggerThreshold)
      live.held |= input::bit(input::DsButton::R);
  }
  // The widescreen HUD's moved elements, for where the mouse is on the
  // touch screen. Off the screen is not touching it.
  std::vector<gfx::TouchMove> moves;
  if (wide_hud_ && layout_.wide_screen == 1) moves = touch_moves(plan);
  mouse_moves_ = moves;
  float wx = 0, wy = 0;
  SDL_MouseButtonFlags buttons = SDL_GetMouseState(&wx, &wy);
  // Over the hint that the game runs slowly, the mouse is not the stylus.
  bool has_mouse = SDL_GetMouseFocus() == app_.window && !mouse_on_hint_.load();
  if (scripted_mouse_.on) {
    wx = scripted_mouse_.x;
    wy = scripted_mouse_.y;
    buttons = scripted_mouse_.left ? SDL_BUTTON_LMASK : 0;
    has_mouse = true;
  }
  // The toast of a saved video is not the touch screen.
  const bool on_toast = has_mouse && clip_.on_toast(wx, wy);
  if (on_toast) has_mouse = false;
  // Over the quick heal's slot the mouse shows a hand: a click there heals;
  // so it does over the toast's button.
  {
    bool over = on_toast && clip_.on_button(wx, wy);
    const std::uint64_t box = slot_box_.load();
    float rx = 0, ry = 0;
    if (box != 0 && has_mouse && SDL_RenderCoordinatesFromWindow(app_.renderer, wx, wy, &rx, &ry))
      if (const auto point = gfx::touch_point(screens_, rx, ry, moves)) {
        const auto side = [&](int n) { return static_cast<int>((box >> (16 * n)) & 0xFFFF); };
        over = point->x >= side(0) && point->y >= side(1) && point->x < side(2) && point->y < side(3);
      }
    if (over != over_slot_) {
      over_slot_ = over;
      if (over && hand_cursor_ == nullptr) hand_cursor_ = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_POINTER);
      SDL_SetCursor(over && hand_cursor_ != nullptr ? hand_cursor_ : SDL_GetDefaultCursor());
    }
  }
  // The stylus: the left button, on the touch screen, while the window has
  // the mouse; in the game's menu and battles a click beside its elements is
  // A instead, when let go (game/menu_click.h).
  std::optional<game::MenuClick::Point> point;
  if (has_mouse) {
    float rx = 0, ry = 0;
    if (SDL_RenderCoordinatesFromWindow(app_.renderer, wx, wy, &rx, &ry))
      if (const auto p = gfx::touch_point(screens_, rx, ry, moves)) point = game::MenuClick::Point{p->x, p->y};
  }
  const game::MenuClick::Given given = left_click_.sample(has_mouse && (buttons & SDL_BUTTON_LMASK) != 0, point);
  if (given.confirm) click_button_.store(game::MenuWheel::kA);
  if (given.touching) {
    live.touching = true;
    live.at = {given.at.x, given.at.y};
  }
  return live;
}

void GameScreen::apply_input(const LiveInput& live, const EmulationConfig& config) {
  // The script's buttons for the frame that is ending: the first is frame 1.
  std::uint32_t held = input::scripted_buttons(app_.options.script, frames_run_) | live.held;
  int stick_x = live.stick_x, stick_y = live.stick_y;
  if (const input::ScriptedStick* scripted = input::scripted_stick(app_.options.sticks, frames_run_)) {
    stick_x = scripted->x * 32767 / 100;
    stick_y = scripted->y * 32767 / 100;
  }
  // The script's touch before the window's.
  bool touching = false;
  gfx::Point at;
  if (const input::ScriptedTouch* scripted = input::scripted_touch(app_.options.touches, frames_run_)) {
    if (!scripted->wide) {
      touching = true;
      at = {scripted->x, scripted->y};
    } else if (const auto point = gfx::wide_touch(scripted->x + 0.5, scripted->y + 0.5,
                                                  config.hud_touch ? touch_moves(console_->display().hud_plan())
                                                                       : std::vector<gfx::TouchMove>{})) {
      touching = true;
      at = *point;
    }
  }
  if (!touching && live.touching) {
    touching = true;
    at = live.at;
  }

  ConsoleMemory memory(*console_);
  // The addresses of the release that runs (game/release.h), or nothing.
  const game::GameAddresses* const game_at = game::game_addresses(memory);
  if (const game::Release release = game::release_of(memory); release != hooked_release_) {
    // The field's function the party's companions and the quick heal's
    // sound are run from is the release's own.
    hooked_release_ = release;
    connect_field_hook(release);
  }
  game::StickWalk::Input walk;
  walk.held = held;
  walk.stick_x = stick_x;
  walk.stick_y = stick_y;
  walk.stick_directions = input::directions_from_stick(stick_x, stick_y);
  walk.touching = touching;
  walk.enabled = config.analog_walking;
  walk.speed = config.walk_speed;
  if (config.walk_speed > 1) {
    // Faster than the game walks: the d-pad walks as the stick does, as a
    // walk to a point (game/stick_walk.h), at a pace of its own. Without
    // the analog walk the stick is the d-pad here too.
    if (!config.analog_walking) {
      walk.held |= walk.stick_directions;
      walk.stick_x = walk.stick_y = 0;
    }
    const std::uint32_t pad = walk.held & game::StickWalk::kDirections;
    if (pad != 0 && !touching) {
      game::StickWalk::pad_as_stick(pad, walk.stick_x, walk.stick_y);
      walk.stick_directions = pad;
      walk.held &= ~game::StickWalk::kDirections;
    }
    walk.enabled = true;
  }
  held = stick_walk_.frame(memory, walk);
  if (stick_walk_.mode() != stick_mode_) {
    stick_mode_ = stick_walk_.mode();
    if (stick_mode_ == game::StickWalk::Mode::Walking) log::debug("input", "the left stick walks on the field");
    if (stick_mode_ == game::StickWalk::Mode::Pad) log::debug("input", "the left stick is the d-pad");
  }
  held = opening_skip_.frame(memory, held, config.skip_opening);
  // The mouse wheel's turns as presses for the game's own menu (opened on
  // the field, its pages turned), and in a battle through its commands.
  {
    const int turns = wheel_turns_.exchange(0) + input::scripted_wheel(app_.options.wheel, frames_run_);
    // The field's shortcuts shown: the player walks on the field, whatever
    // scene the game's pointer names (game/quick_heal_slot.h).
    const bool free = game::QuickHeal::known_game(memory) && heal_slot_.shortcuts_shown(ConsoleVideo(*console_));
    held = menu_wheel_.frame(memory, held, turns, game::BattleEnemies::read(memory).empty(), wheel_pressed_.exchange(false),
                             click_button_.exchange(0), free);
    menu_shown_.store(menu_wheel_.menu_shown());
    confirms_beside_.store(menu_wheel_.confirms_beside());
    if (const std::uint32_t table = game::MenuWheel::scene_table(memory); table != scene_table_) {
      scene_table_ = table;
      log::writef(log::Level::Debug, "game", "the game's scene now has the virtual table %08X", table);
    }
    // The game's elements on the touch screen (game/menu_click.h), while the
    // menu or a battle is shown and the 3D picture is on the touch screen.
    std::vector<game::MenuElements::Element> elements;
    if (menu_wheel_.menu_shown() && !console_->display().main_on_top()) {
      const nds::GeometryEngine::Frame& frame = console_->geometry().finished();
      std::vector<game::MenuElements::Polygon> polygons;
      polygons.reserve(frame.polygons.size());
      for (const nds::GeometryEngine::Polygon& p : frame.polygons) {
        if (p.beyond || p.size < 3) continue;
        game::MenuElements::Polygon box{std::numeric_limits<int>::max(), std::numeric_limits<int>::max(),
                                        std::numeric_limits<int>::min(), std::numeric_limits<int>::min(), p.texture,
                                        p.flat, {}};
        // Around the polygon: a strip's four corners are stored 0, 1, 3, 2.
        const bool strip = p.strip_order && p.size == 4;
        for (unsigned k = 0; k < p.size; ++k) {
          const unsigned corner = strip && k >= 2 ? 5 - k : k;
          const nds::GeometryEngine::Vertex& v = frame.vertices[p.first + corner];
          const int x = static_cast<int>(v.x), y = static_cast<int>(v.y);
          box.x0 = std::min(box.x0, x);
          box.y0 = std::min(box.y0, y);
          box.x1 = std::max(box.x1, x);
          box.y1 = std::max(box.y1, y);
          if (!p.flat) box.corners.push_back({x, y});
          // Texture coordinates are in sixteenths of a texel.
          const int ts = v.s / 16, tt = v.t / 16;
          if (k == 0) {
            box.s0 = box.s1 = ts;
            box.t0 = box.t1 = tt;
          }
          box.s0 = std::min(box.s0, ts);
          box.t0 = std::min(box.t0, tt);
          box.s1 = std::max(box.s1, ts);
          box.t1 = std::max(box.t1, tt);
        }
        polygons.push_back(std::move(box));
      }
      // The models are elements in the menu, not in a battle (its scene).
      // In a battle, while its target ring shows (and a little after: it
      // blinks), the targets.
      if (game::MenuElements::ring(polygons)) ring_frames_ = game::MenuElements::kRingFrames;
      else if (ring_frames_ > 0) --ring_frames_;
      elements = game::MenuElements::find(polygons, game::BattleEnemies::read(memory).empty() || ring_frames_ > 0);
      // And the sprites (of the main engine, on the touch screen), if shown.
      ConsoleVideo video(*console_);
      if ((video.read32(game::QuickHealSlot::kDisplayControl) & (1u << 12)) != 0) {
        std::vector<std::uint32_t> attributes(game::QuickHealSlot::kSpriteCount);
        for (std::uint32_t i = 0; i < game::QuickHealSlot::kSpriteCount; ++i)
          attributes[i] = video.read32(game::QuickHealSlot::kSprites + 8 * i);
        for (game::MenuElements::Element& e : game::MenuElements::sprites(attributes)) elements.push_back(std::move(e));
      }
    }
    // A frame whose 3D picture is on the top screen (a battle can show it
    // there in some frames) keeps the touch screen's elements of the last.
    if (!menu_wheel_.menu_shown() || !console_->display().main_on_top()) {
      const std::lock_guard<std::mutex> lock(elements_mutex_);
      // For the log: when a battle's targets become elements, or stop.
      if ((ring_frames_ > 0) != targets_logged_) {
        targets_logged_ = ring_frames_ > 0;
        log::debug("input", targets_logged_ ? "a battle's targets are touched by a click" : "a battle's targets are not");
      }
      elements_ = std::move(elements);
    }
    if (const std::uint32_t began = menu_wheel_.began(); began != 0)
      log::info("input", menu_wheel_.began_click() ? (began == game::MenuWheel::kA ? "a left click confirms (A)"
                                                                                   : "a right click goes back (B)")
                         : began == game::MenuWheel::kB       ? "a press of the mouse wheel goes back (B)"
                         : began == game::MenuWheel::kX     ? "the mouse wheel opens the game's menu (X)"
                         : began == game::MenuWheel::kRight ? "the mouse wheel goes right (Right)"
                         : began == game::MenuWheel::kLeft  ? "the mouse wheel goes left (Left)"
                         : began == game::MenuWheel::kDown  ? "the mouse wheel goes down (Down)"
                                                            : "the mouse wheel goes up (Up)");
  }
  // The quick heal (game/quick_heal.h): on the field R is it, not the
  // game's Psynergy shortcut on R; elsewhere R is the game's. A click or a
  // touch on its slot is it too.
  // Its slot, the R shortcut's, shows it (game/quick_heal_slot.h) while the
  // field's shortcuts are on the touch screen: only then is the player free
  // to act (not in a scene of the story, a message or a menu), and only
  // then does it heal. A touch on the slot is the quick heal too, and does
  // not reach the game.
  {
    const bool field = game::MenuWheel::shown(memory) == game::MenuWheel::Shown::Field;
    // The slot is drawn whenever the game shows it at the top right, also
    // while the field comes back (from the menu: it slides in before the
    // field is the scene again); never in a battle.
    const bool on = config.quick_heal && game::QuickHeal::known_game(memory) && game::BattleEnemies::read(memory).empty();
    ConsoleVideo video(*console_);
    const std::vector<game::HealMember> party = on ? game::QuickHeal::read_party(memory) : std::vector<game::HealMember>{};
    // R is Cure for the game while the field is shown and the quick heal is
    // on, so that it draws Cure's icon in the slot (kept by the slot); the
    // player's own R back everywhere else (the menu, where it is chosen and
    // the game saved: a saved Cure on R would be cast by R, which the game
    // cannot do) and when the quick heal is off.
    if (game_at != nullptr) {
      const std::uint32_t shortcut_r = game_at->shortcut_r();
      const std::uint16_t r = game::read16(memory, shortcut_r);
      if (config.quick_heal && field) {
        if (r != game::QuickHeal::kCureShortcut) {
          player_r_ = r;
          have_player_r_ = true;
          game::write16(memory, shortcut_r, game::QuickHeal::kCureShortcut);
          cure_frames_ = 0;
        } else if (cure_frames_ < 1000) {
          ++cure_frames_;
        }
      } else if (have_player_r_ && r == game::QuickHeal::kCureShortcut) {
        game::write16(memory, shortcut_r, player_r_);
        have_player_r_ = false;
        cure_frames_ = 0;
      }
    }
    // The R shortcut is gone (game/r_shortcut.h): kept empty while the
    // menu's bar shows (before any of its screens shows the shortcuts), on
    // the screen of a member's Psynergy R's tab and box are left out of the
    // picture, and R puts nothing on R there (while they are left out).
    if (game_at != nullptr) {
      const game::MenuWheel::Shown shown = game::MenuWheel::shown(memory);
      if (shown == game::MenuWheel::Shown::Page && game::read16(memory, game_at->shortcut_r()) != 0) {
        game::write16(memory, game_at->shortcut_r(), 0);
        player_r_ = 0;
      }
      const bool menu = shown != game::MenuWheel::Shown::Field && game::BattleEnemies::read(memory).empty();
      nds::GeometryEngine::LeftOut left_out;
      if (menu) left_out = {game::RShortcut::kTabL, {game::RShortcut::kTabR, game::RShortcut::kBoxR, 0, 0}};
      console_->geometry().set_left_out(left_out);
      if (menu && console_->geometry().left_out_last() != 0) held &= ~kQuickHealButton;
    } else {
      console_->geometry().set_left_out({});
    }
    slot_on_ = on;
    slot_usable_ = on && (game::QuickHeal::can_heal(party) || game::QuickHeal::can_revive(party));
    slot_cure_ = cure_frames_ >= 2;
    heal_slot_.frame(video, slot_on_, slot_usable_, slot_cure_);
    keep_cure_icon(video);
    // While R is Cure for the game, neither R nor a touch on the game's R
    // element (all of it, also where its square was before the slot moved
    // it) ever reaches the game: it cannot cast Cure from a shortcut, and
    // would go wrong. A touch there is the quick heal while the slot shows.
    const bool r_is_cure =
        game_at != nullptr && game::read16(memory, game_at->shortcut_r()) == game::QuickHeal::kCureShortcut;
    int element[4] = {};
    const bool guarded = r_is_cure && heal_slot_.element(video, element[0], element[1], element[2], element[3]);
    bool wanted = false;
    const bool r = (held & kQuickHealButton) != 0;
    if (config.quick_heal && (field || heal_slot_.showing())) {
      if (r && !r_was_held_) wanted = true;
      held &= ~kQuickHealButton;
    }
    if (r_is_cure) held &= ~kQuickHealButton;
    r_was_held_ = r;
    const bool on_element =
        touching && guarded && at.x >= element[0] && at.x < element[2] && at.y >= element[1] && at.y < element[3];
    const bool on_slot = touching && heal_slot_.showing() &&
                         (on_element || (at.x >= heal_slot_.x0() && at.x < heal_slot_.x1() && at.y >= heal_slot_.y0() &&
                                         at.y < heal_slot_.y1()));
    if (on_slot && !slot_touched_) wanted = true;
    slot_touched_ = touching && (slot_touched_ || on_slot || on_element);
    if (slot_touched_) touching = false;
    slot_box_.store(heal_slot_.showing() ? static_cast<std::uint64_t>(heal_slot_.x0()) |
                                               static_cast<std::uint64_t>(heal_slot_.y0()) << 16 |
                                               static_cast<std::uint64_t>(heal_slot_.x1()) << 32 |
                                               static_cast<std::uint64_t>(heal_slot_.y1()) << 48
                                         : 0);
    if (wanted && config.quick_heal) quick_heal(memory, field && heal_slot_.showing());
    // The Psynergy wheel (game/psynergy_wheel.h): while the field's
    // shortcuts show, the player is free to act; the list is read while the
    // wheel is open, and a Psynergy chosen is cast by L.
    game::PsynergyWheel::Readiness readiness;
    readiness.on = config.psynergy_wheel;
    readiness.known = game::QuickHeal::known_game(memory);
    readiness.field = field;
    const std::vector<game::BattleEnemy> enemies = game::BattleEnemies::read(memory);
    readiness.battle = !enemies.empty();
    readiness.menu = menu_wheel_.menu_shown();
    readiness.shortcuts = heal_slot_.shortcuts_shown(video);
    const char* waits = game::PsynergyWheel::waits(readiness);
    const bool ready = waits == nullptr;
    wheel_ready_.store(ready);
    wheel_waits_.store(waits);
    wheel_battle_.store(readiness.battle);
    // In the log (debug), as the reason changes: what keeps the wheel shut.
    if (waits != wheel_waits_logged_) {
      wheel_waits_logged_ = waits;
      std::string detail;
      if (readiness.battle)
        detail = " (" + enemies.front().name + ", level " + std::to_string(enemies.front().level) + ", " +
                 std::to_string(enemies.front().hp) + " of " + std::to_string(enemies.front().most_hp) + " HP)";
      else if (!readiness.field) {
        char table[32];
        std::snprintf(table, sizeof table, " (its table %08X)", game::MenuWheel::scene_table(memory));
        detail = table;
      }
      log::debug("game", std::string("frame ") + std::to_string(frames_run_) + ": the Psynergy wheel " +
                             (waits != nullptr ? std::string("waits: ") + waits + detail : std::string("may open")));
    }
    if (ready && (wheel_open_.load() || frames_run_ % 30 == 0)) {
      std::vector<game::WheelPsynergy> list = game::PsynergyWheel::read(memory);
      std::array<std::string, 8> members;
      for (const game::WheelPsynergy& p : list)
        if (p.caster >= 0 && p.caster < 8 && members[static_cast<std::size_t>(p.caster)].empty())
          members[static_cast<std::size_t>(p.caster)] = game::QuickHeal::name(memory, p.caster);
      // In the log as it changes: what the wheel offers (the release's
      // check, tools/check_both_releases.sh, looks for it).
      if (list.size() != wheel_logged_) {
        wheel_logged_ = list.size();
        int casters = 0;
        for (const std::string& m : members) casters += m.empty() ? 0 : 1;
        log::info("game", "the Psynergy wheel offers " + std::to_string(list.size()) + " Psynergy of " +
                              std::to_string(casters) + " members");
      }
      const std::lock_guard<std::mutex> lock(wheel_mutex_);
      wheel_list_ = std::move(list);
      wheel_members_ = std::move(members);
    }
    const std::uint16_t cast = wheel_cast_.exchange(0);
    if (cast != 0 && ready) log::info("game", "the Psynergy wheel casts ability " + std::to_string(cast) + " by L");
    held = psynergy_wheel_.frame(memory, held, ready ? cast : 0);
  }
  hd_text_on_ = config.hd_text;  // Read as the next picture begins (connect_party_follow).
  encounter_rate_.frame(memory, config.encounter_rate);
  {
    const std::uint32_t scene = game_at != nullptr ? memory.read32(game_at->scene_pointer) : 0;
    const bool field = ((scene >= 0x02000000u && scene < 0x02400000u) || (scene >= 0x02800000u && scene < 0x02E00000u)) &&
                       game_at->is_field_table(memory.read32(scene));
    if (field) field_seen_.store(true);
    // For tests (SD_TEST_ENCOUNTER=F): from frame F on, a battle at the
    // first step where the place has battles, the game's own; once.
    if (test_encounter_at_ != 0 && frames_run_ >= test_encounter_at_) {
      if (in_battle_) {
        test_encounter_at_ = 0;
      } else if (field && game::EncounterRate::bring_battle(memory)) {
        if (!test_encounter_noted_) {
          test_encounter_noted_ = true;
          log::info("game", "for the test, a battle comes at the next step where the place has battles");
        } else if ((frames_run_ - test_encounter_at_) % 600 == 0) {
          log::info("game", "for the test, no battle yet: " + game::EncounterRate::test_state(memory));
        }
      }
    }
    practice_.frame(memory, field, game::BattleEnemies::read(memory));
    if (practice_.take_asking()) practice_wanted_.store(true);
    if (std::string note = practice_.take_note(); !note.empty()) log::info("game", note);
  }
  {
    std::vector<game::BattleEnemy> enemies = game::BattleEnemies::read(memory);
    if (!enemies.empty()) fought_.saw(enemies);
    // The field or a battle on the touch screen: else (the name entry, the
    // menus, the story's pages) the top screen's small picture not over it.
    field_or_battle_.store(game::MenuWheel::shown(memory) == game::MenuWheel::Shown::Field || !enemies.empty());
    if (!config.enemy_hp) enemies.clear();
    const std::lock_guard<std::mutex> lock(enemies_mutex_);
    enemies_ = std::move(enemies);
  }
  if (const std::optional<game::DjinnCount::Found> djinn = game::DjinnCount::read(memory)) {
    djinn_low_.store((*djinn & game::DjinnCount::Found(~0ull)).to_ullong());
    djinn_high_.store(static_cast<std::uint32_t>((*djinn >> 64).to_ulong()));
    djinn_known_.store(true);
  } else {
    djinn_known_.store(false);
  }
  // More memory for the game's heap: looked at every two seconds (a reset
  // makes the heap anew). Switched off, it stays as long as the game runs.
  // Room for more polygons, set where the game's 3D is built (this thread).
  if (console_->geometry().most_polygons() != nds::GeometryEngine::kMostPolygons * static_cast<std::size_t>(config.polygon_room))
    console_->geometry().set_room(config.polygon_room);
  // Only in the field: not during the title, the loading of a save or the
  // opening, whose memory the game lays out in its own ways.
  const std::uint32_t scene_now = game_at != nullptr ? memory.read32(game_at->scene_pointer) : 0;
  const bool in_field = scene_now >= 0x02000000u && scene_now < 0x02400000u &&
                        game_at->is_field_table(memory.read32(scene_now));
  if (config.more_memory && in_field && frames_run_ % 120 == 0) {
    console_->bus().enable_extra_ram();
    const game::HeapExtension::Result r = game::HeapExtension::extend(memory);
    if (r == game::HeapExtension::Result::Added)
      log::info("game", "the game's heap has 6 MB more memory (at 0x02800000)");
    else if (r == game::HeapExtension::Result::ListsTooLong && !heap_complained_) {
      heap_complained_ = true;
      log::warning("game", "the game's heap could not be given more memory: its lists are not as expected");
    }
  }
  // A fourth texture slot: once on, the video memory keeps it until the next
  // start, since the game may have textures in it.
  // A model pack's figures need the geometry engine to capture theirs.
  console_->geometry().set_figure_capture(figure_pack_ != nullptr);
  if (config.more_texture_memory && in_field && frames_run_ % 120 == 60) {
    console_->bus().video_memory().set_extra_texture_slot(true);
    if (game::TextureSlotExtension::extend(memory) == game::TextureSlotExtension::Result::Added)
      log::info("game", "the game's textures have a fourth slot of 128 KB");
  }
  if (const std::optional<game::Treasure::Opened> opened = game::Treasure::read(memory)) {
    for (std::size_t w = 0; w < treasure_words_.size(); ++w) {
      std::uint32_t bits = 0;
      for (int b = 0; b < 32; ++b)
        if (opened->test(w * 32 + static_cast<std::size_t>(b))) bits |= 1u << b;
      treasure_words_[w].store(bits);
    }
    treasure_known_.store(true);
  } else {
    treasure_known_.store(false);
  }
  count_unsaved();
  party_follow_.set_count(config.party_follow);
  battle_speed_ = config.battle_speed;
  if (opening_skip_.skipping() && !was_skipping_) log::info("game", "the opening is skipped (Start), up to the title");
  was_skipping_ = opening_skip_.skipping();
  if (held != console_->keypad().held()) console_->keypad().set_held(held);

  if (touching != touching_ || (touching && (at.x != touch_at_.x || at.y != touch_at_.y))) {
    touching_ = touching;
    touch_at_ = at;
    console_->set_touch(touching, static_cast<unsigned>(at.x), static_cast<unsigned>(at.y));
  }

  console_->polygon_renderer().set_fine_positions(config.fine_positions);
  console_->display().set_wide_hud(config.hud_shift, config.hud_elements);
  console_->display().set_modern_effects(config.modern_effects);
}

// Cure's icon as the game drew it, kept in the user data folder for the
// next start (game/quick_heal_slot.h): 1024 bytes of palette entries, then
// 256 colours of 16 bits.
std::filesystem::path GameScreen::cure_icon_file() const {
  return app_.user_data.empty() ? std::filesystem::path() : app_.user_data / "quick_heal_icon.bin";
}

void GameScreen::keep_cure_icon(game::GuestMemory& video) {
  if (!cure_icon_read_) {
    cure_icon_read_ = true;
    if (const std::filesystem::path file = cure_icon_file(); !file.empty()) {
      std::ifstream in(file, std::ios::binary);
      game::QuickHealSlot::IconPicture icon{};
      std::array<std::uint8_t, 512> bytes{};
      if (in.read(reinterpret_cast<char*>(icon.data()), icon.size()) && in.read(reinterpret_cast<char*>(bytes.data()), bytes.size())) {
        std::array<std::uint16_t, 256> colours{};
        for (std::size_t i = 0; i < colours.size(); ++i)
          colours[i] = static_cast<std::uint16_t>(bytes[2 * i] | (bytes[2 * i + 1] << 8));
        heal_slot_.load_cure_icon(icon, colours);
      }
    }
  }
  if (cure_icon_kept_) return;
  game::QuickHealSlot::IconPicture icon{};
  std::array<std::uint16_t, 256> colours{};
  if (!heal_slot_.cure_icon(video, icon, colours)) return;
  cure_icon_kept_ = true;
  if (const std::filesystem::path file = cure_icon_file(); !file.empty()) {
    std::ofstream out(file, std::ios::binary);
    out.write(reinterpret_cast<const char*>(icon.data()), static_cast<std::streamsize>(icon.size()));
    for (const std::uint16_t c : colours) {
      const char two[2] = {static_cast<char>(c & 0xFF), static_cast<char>(c >> 8)};
      out.write(two, 2);
    }
    if (out) log::info("game", "quick heal: Cure's icon kept for the next start");
  }
}

void GameScreen::quick_heal(game::GuestMemory& memory, bool field) {
  using game::QuickHeal;
  if (!field || !QuickHeal::known_game(memory)) {
    log::info("game", "quick heal: not now (only on the field, while the player can move)");
    return;
  }
  const std::vector<game::HealMember> party = QuickHeal::read_party(memory);
  const bool revive = QuickHeal::can_revive(party);
  if (!QuickHeal::anyone_hurt(party) && !revive) {
    log::info("game", "quick heal: nobody is hurt (or can be revived)");
    return;
  }
  if (!QuickHeal::can_heal(party) && !revive) {
    log::info("game", "quick heal: nobody can heal (no healing Psynergy or not enough PP)");
    return;
  }
  const std::vector<game::HealCast> casts = QuickHeal::heal(memory, [this] { return static_cast<int>(heal_random_() % 4); });
  std::vector<std::string> names, spells;
  for (const game::HealMember& m : party) names.push_back(QuickHeal::name(memory, m.who) + (m.hp == 0 ? " (down)" : ""));
  if (kernel_text_.size() > QuickHeal::kAbilityNames)
    spells.assign(kernel_text_.begin() + static_cast<std::ptrdiff_t>(QuickHeal::kAbilityNames), kernel_text_.end());
  int pp = 0;
  if (!casts.empty()) heal_sound_wanted_ = true;
  for (const game::HealCast& c : casts) {
    log::info("game", "quick heal: " + QuickHeal::describe(c, names, spells));
    pp += c.spell.pp;
  }
  const std::vector<game::HealMember> after = QuickHeal::read_party(memory);
  log::info("game", "quick heal: " + std::to_string(casts.size()) + " spell(s), " + std::to_string(pp) + " PP" +
                        (QuickHeal::anyone_hurt(after) ? "; not everyone is healed (not enough PP)" : "; everyone is healed") +
                        (std::any_of(after.begin(), after.end(), [](const game::HealMember& m) { return m.hp == 0; })
                             ? "; someone is still down (no Revive, or not enough PP for it)"
                             : ""));
}

void GameScreen::upload_screens(bool bottom_later) {
  for (int i = 0; i < 2; ++i)
    if (i == 0 || !bottom_later) draw_screen(i, nullptr);
}

// Whether a scene is drawn in perspective: its corners' w differ widely.
static bool in_perspective(const nds::HardwareScene& scene) {
  if (scene.vertices.empty()) return false;
  float least = scene.vertices.front().position[3], most = least;
  for (const nds::HardwareScene::Vertex& v : scene.vertices) {
    least = std::min(least, v.position[3]);
    most = std::max(most, v.position[3]);
  }
  // A menu's 3D is flat up to a few steps of depth (its parts at slightly
  // different w, as the name entry's 0.34 to 0.41); a scene in perspective
  // goes from near to far, its farthest corners many times the nearest's w.
  return least <= 0 || most > 1.5f * least;
}

void GameScreen::draw_screen(int i, const Between* between) {
  const auto upload = [&](SDL_Texture* texture, const std::vector<std::uint32_t>& screen) {
    if (screen.size() != std::size_t{gfx::kScreenWidth} * gfx::kScreenHeight) return;
    frame_log::Scope frame_log_scope(frame_log::kUpload);
    frame_log::state().counts.screen_bytes += screen.size() * 4;
    gfx::to_rgba_bytes(screen.data(), screen.size(), pixels_.data());
    SDL_UpdateTexture(texture, nullptr, pixels_.data(), gfx::kScreenWidth * 4);
  };
  const FrameView& view = view_;
  const auto n = static_cast<std::size_t>(i);
  enlarged_stale_[n] = true;
  // The screen with what the graphics hardware puts in where it is marked
  // (the frame's scene, or a capture it made), at the resolution for the
  // screens as they were last laid out.
  // A screen whose 2D picture the processor did not draw is drawn by the
  // graphics hardware from its lines (nds/frame_2d.h), with nothing put in
  // where nothing is.
  shown_3d_[n] = nullptr;
  narrow_[n] = false;
  flat_[n] = false;
  const nds::Display::ScreenFill& fill = *view.fills[n];
  const nds::Frame2D& lines = *view.lines[n];
  const gfx::Rect& place = i == 0 ? screens_.top : screens_.bottom;
  if (!((fill.fill == nds::Display::Fill::kNone && !lines.by_hardware) || !hardware_.is_open() || hardware_failed_ ||
        place.h <= 0)) {
    Hardware3D::Picture picture;
    if (lines.by_hardware) {
      picture.lines = &lines;
      picture.video = view.video_2d;
    } else {
      picture.pixels = view.screens[n];
      if (!view.sides[n]->empty()) picture.sides = view.sides[n];
    }
    const nds::HardwareScene* scene = fill.fill == nds::Display::Fill::kScene ? view.scene : nullptr;
    // The field's camera turned by the player (Silver Dawn).
    if (scene != nullptr && i == 1 && between == nullptr && camera_turned()) {
      nds::Display::ViewChange change = camera_;
      change.keep_flat = true;
      if (const nds::HardwareScene* turned = turned_scene(change, camera_renderer_, camera_scene_, nullptr)) scene = turned;
    }
    if (scene != nullptr) picture.scroll_3d = &fill.scroll_3d;
    std::uint64_t capture = fill.capture;
    std::uint16_t brightness = fill.brightness;
    float amount = -1;
    if (between != nullptr) {
      // Frame rate: the scene, the capture and the brightness between two
      // of the game's.
      if (scene != nullptr && between->scene != nullptr) scene = between->scene;
      if (between->capture != 0) capture = between->capture;
      brightness = static_cast<std::uint16_t>((brightness & 0x3FFF) | between->direction << 14);
      amount = between->amount;
    }
    if (scene != nullptr && i == 1 && !figures_.empty())
      scene = with_figures(scene, amount, between == nullptr && camera_turned() ? &turned_view_ : nullptr);
    bool failed = false;
    SDL_Texture* t =
        hardware_.draw(i, picture, scene, capture, &fill.lines, brightness, scale_3d(), failed, amount);
    if (failed) {
      give_up_hardware(lines.by_hardware ? "draw a 2D picture" : "draw a 3D scene");
    } else {
      if (lines.by_hardware && app_.options.check_2d) check_2d(i, fill.fill != nds::Display::Fill::kNone);
      if (t != nullptr)
        SDL_SetTextureScaleMode(t, filter_ == gfx::ScreenFilter::Sharp ? SDL_SCALEMODE_NEAREST : SDL_SCALEMODE_LINEAR);
      shown_3d_[n] = t;
      // Nothing at its sides (no scene, no capture, no 2D drawn there: the
      // second engine's, as a menu's list): shown as the DS's screen, with
      // the rim light beside it.
      // 2D only: no capture, and no 3D in perspective (a menu's 3D, as
      // its letters and icons, is drawn flat, each corner's w the same; the
      // field, battles and the title are in perspective).
      flat_[n] = capture == 0 && (scene == nullptr || !in_perspective(*scene));
      narrow_[n] = scene == nullptr && capture == 0 &&
                   (lines.by_hardware ? lines.second_engine : picture.sides == nullptr);
    }
  }
  if (shown_3d_[n] != nullptr) return;
  const std::vector<std::uint32_t>& screen = *view.screens[n];
  upload(i == 0 ? top_ : bottom_, screen);
}

bool GameScreen::draw_between(double at, bool first) {
  // The camera turned: the game's scenes, turned, not blended.
  if (camera_turned()) return false;
  const nds::Display::ScreenFill& fill = *view_.fills[1];
  Between between;
  nds::Display::Brightness bright;
  if (const FramePacket* p = view_.packet) {
    // Pipelined: made here, from the packet, as the console would.
    {
      frame_log::Scope frame_log_scope(frame_log::kBuildScene);
      if (p->between) {
        between_renderer_.set_registers(p->registers);
        between.scene = nds::Display::scene_between(p->between_inputs, p->hud, at, between_renderer_, p->video,
                                                    between_scene_, between_hud_frame_, between_stats_, &p->scene);
        between_renderer_.forget_textures_if_many();
      } else {
        between_stats_ = {};
      }
    }
    bright = p->between ? nds::Display::brightness_between(p->between_inputs, at)
                        : nds::Display::brightness_between(nds::Display::BetweenInputs{false, {}, 0, {}, {}, fill.brightness}, at);
  } else {
    nds::Display& display = console_->display();
    {
      frame_log::Scope frame_log_scope(frame_log::kBuildScene);
      between.scene = display.scene_between(at);
    }
    bright = display.brightness_between(at);
  }
  between.direction = bright.direction;
  between.amount = bright.amount;
  const float register_amount =
      (fill.brightness >> 14) == 1 || (fill.brightness >> 14) == 2 ? static_cast<float>(std::min(fill.brightness & 0x1F, 16)) : 0.0f;
  const bool brightness_between = bright.amount != register_amount || bright.direction != (fill.brightness >> 14);
  // A capture the screen shows, made of the scene and fed back (a trail):
  // made again for this picture, of the scene between, with weights for
  // the time since the last (scene_blend::feedback_per_picture), so that
  // the trail keeps its length and strength.
  const std::uint64_t now = picture_ns_;
  const double step_ns = 1e9 * static_cast<double>(platform::FrameClock::kCyclesPerFrame) /
                         static_cast<double>(platform::FrameClock::kCyclesPerSecond);
  // The screen shows the game's newest capture, or (in the frame that makes
  // it) the one before. Only of the touch screen's own scene: not where the
  // newest scene is the top screen's (the title, its 3D on both screens in
  // turn: the touch screen showed the top screen's logo in every other
  // picture).
  const bool own_scene = main_screen() == 1 && !title_check_.turning();
  if (own_scene && fill.fill == nds::Display::Fill::kCapture && chain_.number != 0 &&
      (fill.capture == chain_.number || fill.capture == chain_.before) && chain_.recipe.source != 1) {
    const bool go_on = chain_.made_ns != 0 && now > chain_.made_ns &&
                       static_cast<double>(now - chain_.made_ns) < 3 * step_ns;
    double first_weight = 1, second_weight = 0;
    if (chain_.recipe.source == 2) {
      first_weight = std::min(chain_.recipe.weight_first, 16u) / 16.0;
      second_weight = std::min(chain_.recipe.weight_second, 16u) / 16.0;
    }
    // Pictures in the time of one of the game's captures.
    const double pictures =
        go_on ? std::max(1.0, static_cast<double>(chain_.period) * step_ns / static_cast<double>(now - chain_.made_ns))
              : 1.0;
    const nds::scene_blend::Weights w = nds::scene_blend::feedback_per_picture(first_weight, second_weight, pictures);
    const double loss = pictures <= 1 ? 1.0 : second_weight >= 1 ? 1 / pictures : (1 - w.second) / (1 - second_weight);
    const nds::HardwareScene& scene = between.scene != nullptr ? *between.scene : *view_.scene;
    between.capture = hardware_.capture_between(scene, chain_.recipe, chain_.source, scale_3d(),
                                                static_cast<float>(w.first), static_cast<float>(w.second),
                                                static_cast<float>(loss), go_on,
                                                chain_.sides.empty() ? nullptr : &chain_.sides);
    if (between.capture != 0) chain_.made_ns = now;
  }
  const bool changed = between.scene != nullptr || between.capture != 0 || brightness_between;
  // Nothing moves: the game's own picture, drawn once.
  if (!first && !changed && !between_shown_) return false;
  draw_screen(1, changed ? &between : nullptr);
  between_shown_ = changed;
  return true;
}

void GameScreen::check_2d(int i, bool with_marks) {
  std::vector<std::uint32_t> pixels;
  if (!hardware_.read_2d(pixels)) return;
  const std::vector<std::uint32_t>& drawn = *view_.screens[static_cast<std::size_t>(i)];
  std::size_t differ = 0, first = 0;
  for (std::size_t n = 0; n < pixels.size() && n < drawn.size(); ++n) {
    const std::uint32_t wanted = nds::DisplayEngine::for_hardware(drawn[n], with_marks);
    // Where the graphics hardware puts in the kept capture under a menu
    // (red's lowest bit; Frame2D::kCaptureMiddle), the processor does not.
    if (pixels[n] == wanted || ((pixels[n] & 1) != 0 && pixels[n] == (wanted | 1))) continue;
    if (differ++ == 0) first = n;
  }
  // Widescreen: the main engine's sides too, on the lines that show the
  // picture (the processor's as drawn; not where a kept capture is put in:
  // red's lowest bit marks those).
  const std::vector<std::uint32_t>& sides = *view_.sides[static_cast<std::size_t>(i)];
  const nds::Frame2D& frame = *view_.lines[static_cast<std::size_t>(i)];
  std::size_t side_differ = 0, side_first = 0;
  std::vector<std::uint32_t> side_pixels;
  constexpr std::size_t kSideRow = 2 * nds::DisplayEngine::kSideColumns;
  if (wide_ && !sides.empty() && !frame.second_engine && hardware_.read_sides(side_pixels)) {
    for (std::size_t n = 0; n < side_pixels.size() && n < sides.size(); ++n) {
      const std::uint32_t control = frame.lines[n / kSideRow * nds::Frame2D::kWords];
      if (((control >> nds::DisplayEngine::kDisplayModeShift) & 3) != 1 || (side_pixels[n] & 1) != 0) continue;
      if ((side_pixels[n] & ~1u) == (nds::DisplayEngine::for_hardware(sides[n], with_marks) & ~1u)) continue;
      if (side_differ++ == 0) side_first = n;
    }
  }
  ++checked_2d_;
  if (differ == 0 && side_differ == 0) return;
  if (++differed_2d_ > 20) return;
  constexpr std::size_t kAcross = kSideRow;
  const std::size_t row = differ != 0 ? first / 256 : side_first / kAcross;
  const std::uint32_t* w = &view_.lines[static_cast<std::size_t>(i)]->lines[row * nds::Frame2D::kWords];
  if (differ != 0) {
    const std::uint32_t wanted = nds::DisplayEngine::for_hardware(drawn[first], with_marks);
    log::writef(log::Level::Warning, "2d",
                "check: frame %" PRIu64 ", %s screen: %zu pixels differ; the first at (%zu, %zu): %08x, not %08x; "
                "control %08x, backgrounds %08x %08x, blend %08x, brightness %08x",
                view_.frame, i == 0 ? "top" : "bottom", differ, first % 256, first / 256, pixels[first], wanted, w[0],
                w[1], w[2], w[19], w[20]);
  }
  if (side_differ != 0) {
    // As a column of the wide screen: less than 0 at the left side.
    const std::size_t column = side_first % kAcross;
    const long x = column < kAcross / 2 ? static_cast<long>(column) - static_cast<long>(kAcross / 2)
                                        : 256 + static_cast<long>(column - kAcross / 2);
    log::writef(log::Level::Warning, "2d",
                "check: frame %" PRIu64 ", %s screen's sides: %zu pixels differ; the first at (%ld, %zu): %08x, not %08x; "
                "control %08x, backgrounds %08x %08x, blend %08x, brightness %08x",
                view_.frame, i == 0 ? "top" : "bottom", side_differ, x, row, side_pixels[side_first],
                nds::DisplayEngine::for_hardware(sides[side_first], with_marks), w[0], w[1], w[2], w[19], w[20]);
  }
}

void GameScreen::keep_capture() {
  const FrameView& view = view_;
  const std::uint64_t number = view.capture;
  if (number == 0 || number == capture_kept_ || !hardware_.is_open() || hardware_failed_) return;
  capture_kept_ = number;
  if (frame_rate_ != 0) {
    // Frame rate: the capture as the game made it, to make again between
    // its captures (draw_between()), and how many frames since the last.
    chain_.period = chain_.frame != 0 ? std::min<std::uint64_t>(view_.frame - chain_.frame, nds::Display::kMostSceneGap) : 1;
    chain_.frame = view_.frame;
    chain_.before = chain_.number;
    chain_.number = number;
    chain_.recipe = *view.recipe;
    chain_.source = *view.capture_source;
    chain_.sides = *view.capture_sides;
  }
  if (!hardware_.capture(*view.scene, *view.recipe, *view.capture_source, number, scale_3d(), view.kept,
                         view.capture_sides->empty() ? nullptr : view.capture_sides))
    give_up_hardware("make a display capture");
}

int GameScreen::scale_3d() const {
  return ui::resolution_3d(app_.settings, static_cast<int>(std::max(screens_.top.h, screens_.bottom.h)));
}

nds::WideAspect GameScreen::fill_aspect() const {
  int width = 0, height = 0;
  SDL_GetCurrentRenderOutputSize(app_.renderer, &width, &height);
  return nds::wide_aspect_with_side(gfx::fill_side(width, height, layout_, nds::kWidestSide));
}

bool GameScreen::settings_stale() const {
  return app_.settings.revision() != settings_seen_ || (wide_fills_ && fill_aspect() != aspect_);
}

void GameScreen::give_up_hardware(const char* why) {
  log::warning("3d", std::string("the graphics hardware failed to ") + why +
                         ", so the processor draws the 3D pictures from now on");
  hardware_failed_ = true;
  shown_3d_ = {};
  frame_rate_ = 0;
  // The console is changed: pipelined, with the emulation held.
  hold_emulation();
  console_->geometry().set_recording(false);
  console_->display().set_blending(false);
  console_->display().set_keep_scenes(false);
  side_camera_ = false;
  scenes_recorded_ = false;
  wide_ = false;
  wide_fills_ = false;
  aspect_ = nds::kNotWide;
  hardware_.set_wide(nds::kNotWide);
  console_->geometry().set_wide(nds::kNotWide);
  console_->display().set_sides(false);
  wide_hud_ = false;
  console_->geometry().set_wide_hud(false);
  console_->display().set_wide_hud(0);
  layout_.wide_screen = -1;
  hardware_problem_ = std::string("the graphics hardware failed to ") + why;
  console_->display().hardware_3d_failed(hardware_problem_);
  release_emulation();
  if (perf_) perf_->note(view_.frame, "gpu_error", hardware_problem_);
}

void GameScreen::hold_emulation() {
  if (pipelined_ && held_++ == 0) pipe_->park();
}

void GameScreen::release_emulation() {
  if (!pipelined_ || held_ == 0 || --held_ != 0) return;
  publish_config();
  pipe_->unpark();
}

void GameScreen::begin_pipelined() {
  pipe_->restart();
  pipe_->give_back(shown_packet_);
  shown_packet_ = nullptr;
  view_ = FrameView{};
  emulation_clock_ = platform::FrameClock{};
  emulation_drops_ = 0;
  // The main thread hands the GPU work without doing any of the emulation's:
  // at most a few pictures ahead of it (Hardware3D::set_most_in_flight).
  hardware_.set_most_in_flight(kGpuPicturesAhead);
  publish_config();
}

int GameScreen::main_screen() const {
  // The frame drawn's; before the first, and with Worker threads Off, the
  // console's (the same).
  const std::uint32_t power =
      pipelined_ || console_ == nullptr ? view_.power_control : console_->display().power_control();
  return (power & nds::Display::kMainOnTop) != 0 ? 0 : 1;
}

SDL_Texture* GameScreen::enlarged(int i, SDL_Texture* source, int made_at, int factor) {
  const std::size_t n = static_cast<std::size_t>(i);
  SDL_Texture*& t = enlarged_[n];
  // As wide as the source, in the same proportion (a wide picture is wider).
  float source_w = 0, source_h = 0;
  SDL_GetTextureSize(source, &source_w, &source_h);
  const int width = static_cast<int>(source_w) / made_at * factor + static_cast<int>(source_w) % made_at * factor / made_at;
  if (factor != enlarged_factor_[n] || width != enlarged_width_[n]) {
    if (t != nullptr) SDL_DestroyTexture(t);
    t = SDL_CreateTexture(app_.renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, width,
                          gfx::kScreenHeight * factor);
    if (t == nullptr) {
      log::warning("window", std::string("cannot make the enlarged screens, so they are shown sharp: ") +
                                 SDL_GetError());
      enlarging_failed_ = true;
      return nullptr;
    }
    SDL_SetTextureScaleMode(t, SDL_SCALEMODE_LINEAR);
    SDL_SetTextureBlendMode(t, SDL_BLENDMODE_NONE);
    enlarged_factor_[n] = factor;
    enlarged_width_[n] = width;
    enlarged_stale_[n] = true;
    log::writef(log::Level::Debug, "window", "screen %d enlarged %d times before smoothing", i, factor);
  }
  if (enlarged_stale_[n]) {
    SDL_SetTextureScaleMode(source, SDL_SCALEMODE_NEAREST);
    SDL_SetRenderTarget(app_.renderer, t);
    SDL_RenderTexture(app_.renderer, source, nullptr, nullptr);
    SDL_SetRenderTarget(app_.renderer, nullptr);
    enlarged_stale_[n] = false;
  }
  return t;
}

void GameScreen::draw_rim(SDL_Texture* picture, const SDL_FRect& from, const gfx::Rect& screen, const SDL_FRect& at) {
  const std::vector<gfx::RimSide> sides =
      gfx::rim_light(screen, gfx::Rect{at.x, at.y, at.w, at.h});
  if (sides.empty() || rim_failed_) return;
  // The blur: made smaller by halves, each step averaging two by two
  // (linear, at exactly half), to 8 by 6: a texel 32 DS pixels across, its
  // edge column spread smoothly down the side.
  if (rim_chain_[0] == nullptr) {
    for (std::size_t k = 0; k < rim_chain_.size(); ++k) {
      rim_chain_[k] = SDL_CreateTexture(app_.renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET,
                                        gfx::kScreenWidth >> k, gfx::kScreenHeight >> k);
      if (rim_chain_[k] == nullptr) {
        log::warning("window", std::string("cannot make the rim light, so the sides stay black: ") + SDL_GetError());
        rim_failed_ = true;
        return;
      }
      SDL_SetTextureScaleMode(rim_chain_[k], SDL_SCALEMODE_LINEAR);
      SDL_SetTextureBlendMode(rim_chain_[k], SDL_BLENDMODE_NONE);
    }
  }
  constexpr std::size_t kUsed = 5;  // 8 by 6.
  SDL_ScaleMode mode = SDL_SCALEMODE_NEAREST;
  SDL_GetTextureScaleMode(picture, &mode);
  SDL_SetTextureScaleMode(picture, SDL_SCALEMODE_LINEAR);
  SDL_SetRenderTarget(app_.renderer, rim_chain_[0]);
  SDL_RenderTexture(app_.renderer, picture, &from, nullptr);
  SDL_SetTextureScaleMode(picture, mode);
  for (std::size_t k = 1; k <= kUsed; ++k) {
    SDL_SetRenderTarget(app_.renderer, rim_chain_[k]);
    SDL_RenderTexture(app_.renderer, rim_chain_[k - 1], nullptr, nullptr);
  }
  SDL_SetRenderTarget(app_.renderer, nullptr);
  // Each side's two triangles; its texels' middles only (no colour from
  // past the texture's edge).
  SDL_Texture* small = rim_chain_[kUsed];
  const float half_u = 0.5f / static_cast<float>(gfx::kScreenWidth >> kUsed),
              half_v = 0.5f / static_cast<float>(gfx::kScreenHeight >> kUsed);
  const auto vertex = [&](const gfx::RimCorner& c) {
    const float light = static_cast<float>(c.light);
    return SDL_Vertex{{static_cast<float>(c.x), static_cast<float>(c.y)},
                      {light, light, light, 1.0f},
                      {std::clamp(static_cast<float>(c.u), half_u, 1.0f - half_u),
                       std::clamp(static_cast<float>(c.v), half_v, 1.0f - half_v)}};
  };
  for (const gfx::RimSide& side : sides) {
    const SDL_Vertex v[4] = {vertex(side.inner_top), vertex(side.inner_bottom), vertex(side.outer_top),
                             vertex(side.outer_bottom)};
    const int order[6] = {0, 1, 2, 2, 1, 3};
    SDL_RenderGeometry(app_.renderer, small, v, 4, order, 6);
  }
}

void GameScreen::draw() {
  int width = 0, height = 0;
  SDL_GetCurrentRenderOutputSize(app_.renderer, &width, &height);
  update_title();
  // With widescreen, the touch screen is the wide one, always (apply_settings).
  // The touch screen without the field or a battle (the name entry, the
  // menus, the story's pages, as the game's own scene tells) for half a
  // second or more: the top screen's small picture not over it (gfx::
  // LayoutOptions::bottom_2d), nor back over it at once, so that a fade
  // between two pictures does not move it.
  const bool flat_now = !field_or_battle_.load();
  if (flat_now == bottom_2d_) {
    bottom_2d_frames_ = 0;
  } else if (++bottom_2d_frames_ >= 30) {
    bottom_2d_ = flat_now;
    bottom_2d_frames_ = 0;
    log::writef(log::Level::Debug, "window", "the touch screen %s", flat_now ? "shows no field: the top screen's picture is not over it" : "shows the field");
  }
  layout_.bottom_2d = bottom_2d_;
  screens_ = gfx::lay_out(width, height, layout_);
  // Each screen: the graphics hardware's picture where it made one (at a
  // whole multiple of the DS screen's size), else the console's own. For
  // SharpSmoothEdges it is first enlarged without smoothing to the whole
  // multiple of itself at or above the window's scale, then smoothed to
  // the window, so that each of its pixels is a sharp block and only the
  // window pixel where two meet is a mix of them.
  std::array<SDL_Texture*, 2> shown{top_, bottom_};
  for (std::size_t i = 0; i < 2; ++i) {
    if (shown_3d_[i] != nullptr) shown[i] = shown_3d_[i];
    if (filter_ != gfx::ScreenFilter::SharpSmoothEdges || enlarging_failed_)
      continue;
    float w = 0, h = 0;
    SDL_GetTextureSize(shown[i], &w, &h);
    // By its lines: a wide picture is wider than 256 times that.
    const int made_at = std::max(1, static_cast<int>(h) / gfx::kScreenHeight);
    const int factor = gfx::enlarge_factor(filter_, screens_.scale, largest_texture_, made_at);
    if (factor == made_at) continue;  // Already a whole multiple at or above the scale.
    if (SDL_Texture* e = enlarged(static_cast<int>(i), shown[i], made_at, factor); e != nullptr) shown[i] = e;
  }
  SDL_SetRenderDrawColor(app_.renderer, 0, 0, 0, 255);
  SDL_RenderClear(app_.renderer);
  // A wide picture (the graphics hardware's, with widescreen) fills a wide
  // screen, and only its 256 columns in the middle show on one that is not;
  // a picture of the DS's size goes in the middle of a wide screen.
  // A graphics hardware picture larger than its place (made at 8x, shown
  // at 3x) is made smaller by averaging (Hardware3D::downscaled), but for
  // the Sharp filter: bilinear filtering alone would leave its edges
  // stepped.
  const auto place = [&](std::size_t i, SDL_Texture* texture, const gfx::Rect& r, bool wide_screen) {
    if (r.w <= 0 || r.h <= 0) return;  // Not shown (the touch screen alone).
    float w = 0, h = 0;
    SDL_GetTextureSize(texture, &w, &h);
    const float middle = h * gfx::kScreenWidth / gfx::kScreenHeight;  // The DS's screen's width in the picture.
    bool wide_picture = w > middle + 0.5f;
    SDL_FRect to{static_cast<float>(r.x), static_cast<float>(r.y), static_cast<float>(r.w), static_cast<float>(r.h)};
    SDL_FRect from{0, 0, w, h};
    // A wide picture with nothing at its sides: its middle, as the DS's.
    // 2D only, stretched across the wide screen (Silver Dawn): its middle.
    if (wide_picture && wide_screen && screens_.stretch_2d && shown_3d_[i] != nullptr && flat_[i]) {
      from.x = (w - middle) / 2;
      from.w = middle;
      wide_picture = false;
    }
    if (wide_picture && shown_3d_[i] != nullptr && narrow_[i]) {
      from.x = (w - middle) / 2;
      from.w = middle;
      wide_picture = false;
    }
    if (i == 1) screens_.bottom_stretched = wide_screen && !wide_picture && screens_.stretch_2d;
    if (wide_screen && !wide_picture && screens_.stretch_2d) {
      // Stretched across the wide screen (Silver Dawn, Stretch 2D screens).
    } else if (wide_screen && !wide_picture) {
      const float across = to.w * static_cast<float>(gfx::kScreenWidth / screens_.wide_width);
      to.x += (to.w - across) / 2;
      to.w = across;
      // Its sides: the rim light, not black.
      draw_rim(texture, from, r, to);
    } else if (wide_screen && wide_picture) {
      // As wide as the screen (nds::WideAspect::picture_width); a picture
      // made for another width, its middle as wide as the screen.
      const float exact = static_cast<float>(h * screens_.wide_width / gfx::kScreenHeight);
      if (exact < w) {
        from.x = (w - exact) / 2;
        from.w = exact;
      }
    } else if (!wide_screen && wide_picture) {
      from.x = (w - middle) / 2;
      from.w = middle;
    }
    if (texture == shown_3d_[i] && filter_ != gfx::ScreenFilter::Sharp && from.h > to.h * 1.001f) {
      const float left = std::round(to.x), top = std::round(to.y);
      const int across = static_cast<int>(std::round(to.x + to.w) - left), down = static_cast<int>(std::round(to.y + to.h) - top);
      if (SDL_Texture* smaller = hardware_.downscaled(static_cast<int>(i), from.x, from.w, across, down)) {
        const SDL_FRect at{left, top, static_cast<float>(across), static_cast<float>(down)};
        SDL_RenderTexture(app_.renderer, smaller, nullptr, &at);
        return;
      }
    }
    SDL_RenderTexture(app_.renderer, texture, &from, &to);
  };
  // The top screen's small picture goes over the touch screen (MainScreen).
  if (screens_.top_over_bottom) {
    place(1, shown[1], screens_.bottom, screens_.bottom_wide);
    place(0, shown[0], screens_.top, screens_.top_wide);
  } else {
    place(0, shown[0], screens_.top, screens_.top_wide);
    place(1, shown[1], screens_.bottom, screens_.bottom_wide);
  }
  if (screen_effect_ != ScreenEffect::None) {
    draw_screen_effect(screens_.bottom);
    draw_screen_effect(screens_.top);
  }
  // The HD text is part of the game's picture: in what is captured too.
  draw_hd_text();
  draw_enemy_hp();
  if (title_logo_ && title_shown_) draw_title_logo();
  draw_panel();
}

void GameScreen::draw_screen_effect(const gfx::Rect& r) {
  const double pixel = screens_.scale;
  if (r.w <= 0 || r.h <= 0 || pixel < 2) return;
  const int rows = static_cast<int>(std::lround(r.h / pixel)), columns = static_cast<int>(std::lround(r.w / pixel));
  effect_rects_.clear();
  const auto x = static_cast<float>(r.x), y = static_cast<float>(r.y);
  const auto w = static_cast<float>(r.w), h = static_cast<float>(r.h);
  const auto step = static_cast<float>(pixel);
  Uint8 alpha = 0;
  if (screen_effect_ == ScreenEffect::Scanlines) {
    // The lower part of each line dark, as a tube's lines are apart.
    const float dark = std::max(1.0f, std::round(step * 0.4f));
    for (int k = 0; k < rows; ++k) effect_rects_.push_back({x, std::round(y + (k + 1) * step - dark), w, dark});
    alpha = 96;
  } else {
    // A thin line between each two pixels, down and across.
    const float line = std::max(1.0f, std::round(step * 0.15f));
    for (int k = 1; k < rows; ++k) effect_rects_.push_back({x, std::round(y + k * step), w, line});
    for (int k = 1; k < columns; ++k) effect_rects_.push_back({std::round(x + k * step), y, line, h});
    alpha = 64;
  }
  SDL_SetRenderDrawBlendMode(app_.renderer, SDL_BLENDMODE_BLEND);
  SDL_SetRenderDrawColor(app_.renderer, 0, 0, 0, alpha);
  SDL_RenderFillRects(app_.renderer, effect_rects_.data(), static_cast<int>(effect_rects_.size()));
  SDL_SetRenderDrawBlendMode(app_.renderer, SDL_BLENDMODE_NONE);
}

const nds::HardwareScene* GameScreen::turned_scene(const nds::Display::ViewChange& change, nds::PolygonRenderer& renderer,
                                                  nds::HardwareScene& into, bool* wide) {
  // The bottom screen's newest scene and what it needs, from the packet
  // (pipelined) or the console.
  nds::Display::BetweenInputs inputs;
  const nds::VideoMemory* video = nullptr;
  if (const FramePacket* p = view_.packet) {
    if (!p->between) return nullptr;
    inputs = p->between_inputs;
    renderer.set_registers(p->registers);
    video = &p->video;
  } else {
    inputs = console_->display().between_inputs();
    renderer.set_registers(console_->polygon_renderer().registers());
    video = &console_->bus().video_memory();
  }
  const nds::Display::Kept3D& kept = inputs.scenes[1];
  // Only while the 3D is on the bottom screen now (the field, a battle).
  if (kept.recording == nullptr || !kept.on_bottom || inputs.frames > kept.frame + 1 + nds::Display::kMostSceneGap)
    return nullptr;
  if (wide != nullptr) *wide = kept.wide;
  const nds::HardwareScene* scene = nds::Display::scene_from_view(kept, change, renderer, *video, into, &turned_view_);
  renderer.forget_textures_if_many();
  return scene;
}

const nds::HardwareScene* GameScreen::with_figures(const nds::HardwareScene* scene, float amount,
                                                  const nds::GeometryEngine::Matrix* view) {
  const nds::Display::BetweenInputs& inputs =
      view_.packet != nullptr ? view_.packet->between_inputs : console_->display().between_inputs();
  const nds::Display::Kept3D& kept = inputs.scenes[1];
  if (kept.recording == nullptr) return scene;
  const double seconds = (static_cast<double>(inputs.frames) + std::max(amount, 0.0f)) / 59.8261;
  return figures_.apply(*scene, *kept.recording, seconds, figure_scene_, view) ? &figure_scene_ : scene;
}

void GameScreen::draw_side_camera() {
  side_shown_ = nullptr;
  if (!side_camera_ || !hardware_.is_open() || hardware_failed_) return;
  nds::Display::ViewChange change;
  change.tilt = 0.45;   // From above,
  change.back = 1.5;    // further back, to see more of the place.
  bool wide = false;
  const nds::HardwareScene* scene = turned_scene(change, side_renderer_, side_scene_, &wide);
  if (scene == nullptr) return;
  // Everywhere the 3D, over black (and so at the sides in widescreen).
  constexpr std::uint32_t kAll3D = nds::DisplayEngine::kMark3D;
  side_pixels_.assign(static_cast<std::size_t>(gfx::kScreenWidth) * gfx::kScreenHeight, kAll3D);
  Hardware3D::Picture picture;
  picture.pixels = &side_pixels_;
  if (wide) {
    side_sides_.assign(static_cast<std::size_t>(gfx::kScreenHeight) * 2 * nds::DisplayEngine::kSideColumns, kAll3D);
    picture.sides = &side_sides_;
  }
  bool failed = false;
  SDL_Texture* t = hardware_.draw(2, picture, scene, 0, nullptr, 0, scale_3d(), failed);
  if (failed || t == nullptr) return;
  SDL_SetTextureScaleMode(t, SDL_SCALEMODE_LINEAR);
  side_shown_ = t;
}

void GameScreen::set_menu_assets(const rom::Rom& rom) {
  std::string why;
  wheel_view_.load(rom);
  hd_text_.load(rom);
  if (side_menu_.load(rom, why)) log::info("game", "the side column's menu is drawn of the game's pieces");
  else log::warning("game", "the side column's menu cannot be drawn: " + why);
  // A Djinn of each element from the game's Djinn guide (128 by 128, a
  // palette before the pixels), for the Djinn page.
  static constexpr const char* kPictures[] = {"data/dic/pic/djinn/venus_flower.bin", "data/dic/pic/djinn/mercury_shell.bin",
                                              "data/dic/pic/djinn/mars_fever.bin", "data/dic/pic/djinn/jupiter_simoom.bin"};
  for (std::size_t e = 0; e < djinn_pictures_.size(); ++e) {
    auto picture = assets::read_indexed_picture(rom, kPictures[e], 128, 128, true);
    if (!picture) {
      log::warning("game", std::string("no Djinn picture ") + kPictures[e] + ": " + picture.error().message);
      continue;
    }
    if (djinn_pictures_[e] != nullptr) SDL_DestroyTexture(djinn_pictures_[e]);
    djinn_pictures_[e] = SDL_CreateTexture(app_.renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, 128, 128);
    if (djinn_pictures_[e] == nullptr) continue;
    SDL_SetTextureBlendMode(djinn_pictures_[e], SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(djinn_pictures_[e], SDL_SCALEMODE_LINEAR);
    SDL_UpdateTexture(djinn_pictures_[e], nullptr, picture.value().rgba.data(), 128 * 4);
    // Its shape: white where it is drawn, as clear as it is.
    std::vector<std::uint8_t> shape = picture.value().rgba;
    for (std::size_t i = 0; i + 3 < shape.size(); i += 4) shape[i] = shape[i + 1] = shape[i + 2] = 255;
    if (djinn_shapes_[e] != nullptr) SDL_DestroyTexture(djinn_shapes_[e]);
    djinn_shapes_[e] = SDL_CreateTexture(app_.renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, 128, 128);
    if (djinn_shapes_[e] == nullptr) continue;
    SDL_SetTextureBlendMode(djinn_shapes_[e], SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(djinn_shapes_[e], SDL_SCALEMODE_LINEAR);
    SDL_UpdateTexture(djinn_shapes_[e], nullptr, shape.data(), 128 * 4);
  }
}

void GameScreen::draw_panel() {
  const gfx::Rect& r = screens_.panel;
  if (r.w < 8 || r.h < 8 || console_ == nullptr) return;
  if (side_menu_.loaded()) {
    // The party, as a menu of the game's own pieces.
    // None before a game is loaded: what memory holds on the title is no
    // party of the player's (the title's scene is a field too: only one
    // reached after it counts).
    if (title_shown_) field_seen_.store(false);
    const bool game_loaded = field_seen_.load();
    const std::vector<ui::PartyMember> party =
        game_loaded ? ui::read_party(std::span<const std::uint8_t>(console_->bus().main_memory(), nds::Arm9Bus::kMainRamSize))
                           : std::vector<ui::PartyMember>();
    if (side_menu_texture_ == nullptr) {
      side_menu_texture_ = SDL_CreateTexture(app_.renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC,
                                             SideMenu::kWidth, SideMenu::kHeight);
      if (side_menu_texture_ != nullptr) {
        SDL_SetTextureScaleMode(side_menu_texture_, SDL_SCALEMODE_PIXELART);
        SDL_SetTextureBlendMode(side_menu_texture_, SDL_BLENDMODE_BLEND);
      }
      side_menu_pixels_.clear();
    }
    if (side_menu_texture_ == nullptr) return;
    // The Djinn and the chests too: on the title they would count what
    // memory holds there, no game of the player's.
    const int djinn = ui::shown_count(game_loaded, djinn_known_.load(), game::DjinnCount::staying(djinn_found()));
    const int chests = ui::shown_count(game_loaded, treasure_known_.load() && !chests_.empty(), treasure_found());
    if (side_menu_.draw(party, djinn, game::DjinnCount::kInGame, chests, static_cast<int>(chests_.size()), i18n::tr("Chests"),
                        side_menu_pixels_))
      SDL_UpdateTexture(side_menu_texture_, nullptr, side_menu_pixels_.data(), SideMenu::kWidth * 4);
    // At the panel's size, its shape kept.
    const float scale = std::min(static_cast<float>(r.w) / SideMenu::kWidth, static_cast<float>(r.h) / SideMenu::kHeight);
    const float w = SideMenu::kWidth * scale, h = SideMenu::kHeight * scale;
    const SDL_FRect to{static_cast<float>(r.x + (r.w - w) / 2), static_cast<float>(r.y + (r.h - h) / 2), w, h};
    SDL_RenderTexture(app_.renderer, side_menu_texture_, nullptr, &to);
    djinn_plate_ = djinn >= 0 ? SDL_FRect{to.x, to.y + SideMenu::kDjinnY * scale, to.w, SideMenu::kDjinnH * scale} : SDL_FRect{};
    treasure_plate_ =
        chests >= 0 ? SDL_FRect{to.x, to.y + SideMenu::kTreasureY * scale, to.w, SideMenu::kTreasureH * scale} : SDL_FRect{};
    return;
  }
  draw_side_camera();
  if (side_shown_ == nullptr) return;
  // The middle of the picture, as wide as the panel's shape allows.
  float w = 0, h = 0;
  SDL_GetTextureSize(side_shown_, &w, &h);
  const float shape = static_cast<float>(r.w / r.h);
  SDL_FRect from{0, 0, w, h};
  if (w / h > shape) {
    from.w = h * shape;
    from.x = (w - from.w) / 2;
  } else {
    from.h = w / shape;
    from.y = (h - from.h) / 2;
  }
  const SDL_FRect to{static_cast<float>(r.x), static_cast<float>(r.y), static_cast<float>(r.w), static_cast<float>(r.h)};
  SDL_RenderTexture(app_.renderer, side_shown_, &from, &to);
}

static_assert(Hardware3D::kConsoleKept == nds::Display::kKept, "the graphics hardware keeps the console's captures");

void GameScreen::update_title() {
  if (view_.frame == title_frame_) return;
  title_frame_ = view_.frame;
  // Only while the 3D goes to the other screen in each frame: the title's
  // way (nds::TitleCheck), not the field's, which stays on one. Each frame
  // is looked at, shown or not: the logo is in the top screen's scene only,
  // every other frame, and where only the frames shown were looked at, a
  // window that showed every second frame (a slow computer, or one whose
  // pictures fell in step with the game's) saw only the touch screen's,
  // and the title went after half a second, and came again, its logo on
  // the touch screen with it. The logo is looked for whatever is shown, as
  // the title is known by it (and the side column shows no party there).
  const int main = main_screen();
  bool has_logo = false;
  if (title_check_.turning() && view_.scene != nullptr) {
    // Put together again only where its polygons or textures changed.
    has_logo = nds::find_title_logo(*view_.scene, found_logo_);
    if (has_logo) {
      if (found_logo_.source != logo_.source &&
          (found_logo_.pixels != logo_.pixels || found_logo_.x0 != logo_.x0 || found_logo_.y0 != logo_.y0 ||
           found_logo_.x1 != logo_.x1 || found_logo_.y1 != logo_.y1)) {
        logo_ = found_logo_;
        logo_stale_ = true;
      }
      logo_.source = found_logo_.source;
    } else {
      text_top_ = nds::text_top(*view_.scene);
    }
  }
  const nds::Display::ScreenFill* top = view_.fills[0];
  title_check_.frame(main, view_.capture, has_logo, top != nullptr ? top->capture : 0, view_.frame + 1);
  // With the 3D drawn by the processor, no scene is kept and no capture
  // numbered (only the graphics hardware's are), so the logo cannot be
  // looked for: there the title is known by its 3D on both screens in turn
  // alone (and its logo is not drawn on the touch screen).
  const bool by_turns = !scenes_recorded_;
  const bool shown = by_turns ? title_check_.turning() : title_check_.title() && !logo_.empty();
  if (shown != title_shown_) {
    title_shown_ = shown;
    log::writef(log::Level::Info, "title",
                !shown     ? "the title is no longer shown%s"
                : by_turns ? "the title is shown (3D on both screens in turn; drawn by the processor, so its logo is "
                             "not looked for)%s"
                           : "the title is shown (3D on both screens in turn, its logo on the top screen's)%s",
                shown && title_logo_ && !by_turns ? "; its logo is shown on the touch screen too" : "");
  }
}

void GameScreen::draw_title_logo() {
  const gfx::Rect& r = screens_.bottom;
  if (r.w <= 0 || r.h <= 0 || logo_.empty()) return;
  // The master brightness of the touch screen, on the logo as on it.
  const std::uint16_t brightness = view_.fills[1] != nullptr ? view_.fills[1]->brightness : 0;
  if (logo_texture_ == nullptr) {
    logo_texture_ = SDL_CreateTexture(app_.renderer, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC,
                                      nds::TitleLogo::kWidth, nds::TitleLogo::kHeight);
    if (logo_texture_ == nullptr) {
      log::warning("title", std::string("cannot make the title's logo for the touch screen: ") + SDL_GetError());
      title_logo_ = false;
      return;
    }
    SDL_SetTextureBlendMode(logo_texture_, SDL_BLENDMODE_BLEND_PREMULTIPLIED);
    logo_stale_ = true;
  }
  if (logo_stale_ || brightness != logo_brightness_) {
    // Towards white or black by sixteenths, as the screen (Hardware3D::draw).
    const unsigned direction = brightness >> 14;
    const unsigned amount = std::min(brightness & 0x1Fu, 16u);
    std::vector<std::uint32_t> pixels = logo_.pixels;
    if ((direction == 1 || direction == 2) && amount != 0)
      for (std::uint32_t& p : pixels) {
        const std::uint32_t a = p >> 24;
        std::uint32_t out = a << 24;
        for (unsigned k = 0; k < 3; ++k) {
          const std::uint32_t c = (p >> (8 * k)) & 255;
          const std::uint32_t to = direction == 1 ? c + (a - std::min(c, a)) * amount / 16 : c * (16 - amount) / 16;
          out |= std::min(to, a) << (8 * k);
        }
        p = out;
      }
    SDL_UpdateTexture(logo_texture_, nullptr, pixels.data(), nds::TitleLogo::kWidth * 4);
    logo_stale_ = false;
    logo_brightness_ = brightness;
  }
  SDL_SetTextureScaleMode(logo_texture_, filter_ == gfx::ScreenFilter::Smooth  ? SDL_SCALEMODE_LINEAR
                                         : filter_ == gfx::ScreenFilter::Sharp ? SDL_SCALEMODE_NEAREST
                                                                               : SDL_SCALEMODE_PIXELART);
  // The DS's 256 columns: the middle of a wide screen.
  double left = r.x, across = r.w;
  if (screens_.bottom_wide) {
    across = r.w * gfx::kScreenWidth / screens_.wide_width;
    left = r.x + (r.w - across) / 2;
  }
  const double px = across / gfx::kScreenWidth, py = r.h / gfx::kScreenHeight;
  const nds::LogoPlace place = nds::place_title_logo(logo_, text_top_);
  if (place.scale <= 0) return;
  const double w = logo_.x1 - logo_.x0, h = logo_.y1 - logo_.y0;
  const SDL_FRect from{static_cast<float>(logo_.x0), static_cast<float>(logo_.y0), static_cast<float>(w),
                       static_cast<float>(h)};
  const SDL_FRect to{static_cast<float>(left + place.x * px), static_cast<float>(r.y + place.y * py),
                     static_cast<float>(w * place.scale * px), static_cast<float>(h * place.scale * py)};
  SDL_RenderTexture(app_.renderer, logo_texture_, &from, &to);
}

void GameScreen::dump_3d() {
  const nds::Display& display = console_->display();
  nds::SceneDump dump;
  dump.inputs = console_->polygon_renderer().kept_inputs();
  dump.edge_marking = console_->polygon_renderer().edge_marking();
  dump.fine_positions = console_->polygon_renderer().fine_positions();
  dump.scale = scale_3d();
  for (int i = 0; i < 2; ++i) {
    const nds::Display::ScreenFill& fill = display.frame_fill(i);
    const auto n = static_cast<std::size_t>(i);
    dump.screens[n] = i == 0 ? display.top_screen() : display.bottom_screen();
    dump.fills[n] = fill.fill == nds::Display::Fill::kScene ? 1 : fill.fill == nds::Display::Fill::kNone ? 0 : 2;
    dump.brightness[n] = fill.brightness;
  }
  std::string error;
  const std::string name = app_.options.dump_3d.string();
  if (dump.inputs.frame.polygons.empty()) {
    std::fprintf(stderr, "error: no 3D scene to write to %s\n", name.c_str());
  } else if (nds::write_scene_dump(app_.options.dump_3d, dump, error)) {
    log::info("3d", "the 3D scene of the last frame was written to " + name);
    std::printf("The 3D scene of the last frame was written to %s\n", name.c_str());
  } else {
    log::error("3d", error);
    std::fprintf(stderr, "error: %s\n", error.c_str());
  }
}

void GameScreen::capture(bool last) {
  captured_this_frame_ = true;
  SDL_Surface* surface = SDL_RenderReadPixels(app_.renderer, nullptr);
  if (surface == nullptr) {
    log::error("window", std::string("cannot read the window back: ") + SDL_GetError());
    std::fprintf(stderr, "error: cannot read the window back: %s\n", SDL_GetError());
    return;
  }
  std::filesystem::path file = app_.options.capture;
  // Frame rate, unthrottled: a frame's later pictures are numbered after
  // its own (-1200.1).
  if (!last)
    file.replace_filename(file.stem().string() + "-" + std::to_string(view_.frame) +
                          (picture_in_frame_ > 0 ? "." + std::to_string(picture_in_frame_) : std::string()) +
                          file.extension().string());
  const std::string name = file.string();
  if (SDL_SaveBMP(surface, name.c_str())) {
    if (last) {
      captured_ = true;
      log::info("window", "the last frame was written to " + name);
      std::printf("The last frame was written to %s\n", name.c_str());
    }
  } else {
    log::error("window", "cannot write " + name + ": " + SDL_GetError());
    std::fprintf(stderr, "error: cannot write %s: %s\n", name.c_str(), SDL_GetError());
  }
  SDL_DestroySurface(surface);
}

// The window's title shows how many of the game's frames are run a second
// (59.83 on a console; fewer on a computer too slow for it) and how many
// pictures are shown (presented). Called once for every picture and once for
// every frame run unshown; `new_frame` says whether this is the first call
// for a frame, `shown` whether a picture was presented.
// The log has the same once a minute, and every second in detail.
void GameScreen::count_rates(bool new_frame, bool shown) {
  if (new_frame) ++frames_this_second_;
  if (shown) ++pictures_this_second_;
  const std::uint64_t now = SDL_GetTicksNS();
  if (now - second_started_ < 1'000'000'000ull) return;
  const double seconds = static_cast<double>(now - second_started_) / 1e9;
  const double frames = static_cast<double>(frames_this_second_) / seconds;
  const double pictures = static_cast<double>(pictures_this_second_) / seconds;
  char text[64];
  std::snprintf(text, sizeof text, " - game %.1f frames/s, %.1f pictures/s", frames, pictures);
  SDL_SetWindowTitle(app_.window, (title_ + text).c_str());
  ++rates_logged_;
  // Pipelined: how much of the second the game's thread worked, and waited
  // for the window's thread (which draws and shows): at 60 frames a second
  // with a share near 100 %, the game's own work is too much for this
  // processor; with a long wait, the drawing (or the graphics hardware) is.
  std::string threads;
  if (pipelined_) {
    const std::uint64_t busy = emulation_busy_ns_.load(std::memory_order_relaxed);
    const std::uint64_t full = emulation_full_ns_.load(std::memory_order_relaxed);
    char share[96];
    std::snprintf(share, sizeof share, " (the game's thread busy %.0f %%, waiting for the window's %.0f %%)",
                  100.0 * static_cast<double>(busy - busy_seen_ns_) / (seconds * 1e9),
                  100.0 * static_cast<double>(full - full_seen_ns_) / (seconds * 1e9));
    threads = share;
    busy_seen_ns_ = busy;
    full_seen_ns_ = full;
  }
  const bool slow_now = !app_.options.unthrottled && frames > 1 && frames < kSlowFrames;
  // Each minute; while slow, each ten seconds.
  const log::Level level =
      rates_logged_ % 60 == 0 || (slow_now && rates_logged_ % 10 == 0) ? log::Level::Info : log::Level::Debug;
  log::writef(level, "game", "frame %" PRIu64 ": %.1f frames/s, %.1f pictures/s%s", view_.frame, frames, pictures,
              threads.c_str());
  // Slower than the console for kSlowSeconds seconds in a row (not after a
  // pause, a menu, or while fast or unthrottled): told once, with the
  // settings that cost most.
  const bool normal = !app_.options.unthrottled && clock_.speed() == 1 && emulation_clock_.speed() == 1;
  slow_seconds_ = normal && seconds < 1.5 && frames > 1 && frames < kSlowFrames ? slow_seconds_ + 1 : 0;
  if (slow_seconds_ == kSlowSeconds && !slow_told_) {
    slow_told_ = true;
    log::writef(log::Level::Warning, "game",
                "the game runs slower than the console (%.1f of 59.8 frames a second for %d seconds); "
                "its sound is stretched. Settings that cost most here: %s",
                frames, kSlowSeconds, heavy_settings().c_str());
  }
  second_started_ = now;
  frames_this_second_ = pictures_this_second_ = 0;
  // Half a minute below full speed in normal play: the hint, once a run
  // (ui::recommended::SlowHint), with the light settings it offers.
  const bool hint_counts = normal && seconds < 1.5 && frames > 1 && !menu_open_ && !stepper_.paused() &&
                           speed_now() <= 1 && pictures > 0;
  // For tests (SD_SLOW_HINT=SECONDS, or SECONDS,ask): shown at that second
  // of the run, as if the game ran slowly (asking already, with ask).
  bool hint_due = slow_hint_.second(frames, hint_counts);
  if (const char* e = std::getenv("SD_SLOW_HINT"); e != nullptr && !slow_hint_forced_ &&
      rates_logged_ >= static_cast<std::uint64_t>(std::max(1, std::atoi(e)))) {
    slow_hint_forced_ = true;
    hint_due = true;
  }
  if (hint_due) {
    if (app_.settings.toggle(key::kSlowHint)) {
      slow_hint_light_ = app_.settings_path.empty() ? std::vector<ui::Recommendation>{}
                                                    : ui::recommended::light_profile(app_.machine(), app_.settings);
      slow_hint_until_ = now + kSlowHintSeconds * 1'000'000'000ull;
      slow_hint_buttons_.show(!slow_hint_light_.empty(),
                              slow_hint_forced_ && std::strstr(std::getenv("SD_SLOW_HINT"), "ask") != nullptr);
      // For tests (SD_SLOW_HINT=SECONDS,focus): held for the keys at once,
      // as after Escape.
      if (slow_hint_forced_ && std::strstr(std::getenv("SD_SLOW_HINT"), "focus") != nullptr) {
        menu_first_page_ = MenuPage::SlowHint;
        menu_open_ = true;
      }
      log::writef(log::Level::Info, "game", "the hint that the game runs slowly is shown (%.1f frames a second); %zu "
                  "lighter settings offered", frames, slow_hint_light_.size());
    } else {
      log::info("game", "the game runs slowly; its hint is turned off");
    }
  }
  // A computer too slow for the graphics as they are (ui::recommended::
  // StepDown, at kSlowFrames as above): only the seconds counted above, and
  // not the first ten of a run (the game and its pictures being set up),
  // nor those with the menu open, held or fast.
  const bool counts = normal && seconds < 1.5 && frames > 1 && rates_logged_ > 10 && !menu_open_ &&
                      !stepper_.paused() && speed_now() <= 1 && pictures > 0 && !app_.settings_path.empty();
  if (!counts) {
    step_down_.skip();
    return;
  }
  const std::vector<ui::Recommendation> lowered = step_down_.second(app_.settings, frames, scale_3d());
  if (lowered.empty()) return;
  std::vector<std::string> keys;
  for (const ui::Recommendation& r : lowered) {
    log::info("settings", "lowered for a smooth game: " + r.key + " = " + r.value + " (" + r.why + ")");
    keys.push_back(r.key);
  }
  // Said once, for some seconds.
  if (!app_.settings.toggle(key::kLoweredNoted)) {
    (void)app_.settings.set(key::kLoweredNoted, "on");
    keys.emplace_back(key::kLoweredNoted);
    note_ = i18n::tr("Silver Dawn has lowered the graphics a little so that the game runs smoothly; you can change "
                     "them in the settings.");
    note_until_ = now + 8'000'000'000ull;
  }
  app_.settings_changed(keys, false);
}

std::string GameScreen::heavy_settings() const {
  const platform::Settings& s = app_.settings;
  const bool hardware = hardware_.is_open() && !hardware_failed_ && ui::hardware_3d(s);
  std::string out;
  const auto add = [&out](const std::string& what) { out += (out.empty() ? "" : "; ") + what; };
  if (!hardware) {
    add("3D drawn by the processor (Graphics, 3D drawing: the graphics hardware is faster)");
  } else {
    if (scale_3d() > 2)
      add("3D resolution " + std::to_string(scale_3d()) + " times (" + s.choice(key::k3DResolution) + ")");
    if (ui::msaa_samples(s) > 1) add("anti-aliasing " + std::to_string(ui::msaa_samples(s)) + " times");
    if (frame_rate_ != 0) add("frame rate above the game's");
    if (wide_) add("widescreen");
    if (side_camera_) add("the side column's second camera");
  }
  if (title_shown_ && title_logo_ && !logo_.empty()) add("the title logo on the touch screen (on the title)");
  if (texture_pack_.size() != 0) add("a texture pack");
  if (ui::texture_filter(s) != ui::TextureFilter::Sharp) add("smoothed 3D textures");
  if (s.choice(key::kWorkerThreads) == "off") add("worker threads off");
  if (out.empty()) out = "none in particular (the computer may be busy, or too slow for the game)";
  return out;
}

bool GameScreen::run_menu() {
  log::info("game", "paused: the menu is open");
  // Opened on a page of its own (the side column's Djinn line), or on the
  // first; from a page opened so, Back and Escape close the menu.
  menu_page_ = menu_first_page_;
  menu_page_alone_ = menu_first_page_ != MenuPage::Main;
  menu_first_page_ = MenuPage::Main;
  // The treasure page opens on the place the player was last at.
  treasure_place_chosen_ = false;
  // The menu in the launcher's look while it is open; the game's own
  // overlays keep the program's.
  app_.gui.set_game_look(true);
  struct OwnLookAgain {
    Gui& gui;
    ~OwnLookAgain() { gui.set_game_look(false); }
  } own_look_again{app_.gui};
  // Nothing held while the menu is open.
  console_->keypad().set_held(0);
  if (touching_) {
    touching_ = false;
    console_->set_touch(false, 0, 0);
  }
  while (menu_open_) {
    if (scripted_menu_pictures_ > 0 && --scripted_menu_pictures_ == 0) {
      log::info("game", "the menu closes by itself, for a test");
      menu_open_ = false;
      break;
    }
    send_menu_click();
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
      // The mouse wheel scrolls what is under it, as anywhere else.
      app_.gui.process_event(event);
      if (event.type == SDL_EVENT_QUIT && leave_anyway(false)) {
        log::info("window", "closed");
        end_ = GameEnd::Quit;
        return false;
      }
      // The hint that the game runs slowly takes the keys, the buttons of a
      // controller and the clicks.
      if (menu_page_ == MenuPage::SlowHint && slow_hint_key(event)) continue;
      if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat && !book_.waiting_for_input()) {
        if (event.key.scancode == SDL_SCANCODE_ESCAPE) {
          // Escape goes back a page, and from the first closes the menu.
          if (menu_page_ != MenuPage::Main && !menu_page_alone_) menu_page_ = MenuPage::Main;
          else menu_open_ = false;
        } else if (!ImGui::GetIO().WantTextInput) {
          // The key bound to the menu closes it, as it opened it.
          if (ui::opens_menu(app_.settings, SDL_GetScancodeName(event.key.scancode), true)) menu_open_ = false;
          else handle_window_key(event.key);
        }
      }
      // Guide, or the button bound to the menu, closes it.
      if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && opens_menu(event.gbutton) && !book_.waiting_for_input())
        menu_open_ = false;
      if (event.type == SDL_EVENT_RENDER_TARGETS_RESET || event.type == SDL_EVENT_RENDER_DEVICE_RESET)
        enlarged_stale_ = {true, true};
      if (event.type == SDL_EVENT_GAMEPAD_ADDED) add_gamepad(event.gdevice.which);
      if (event.type == SDL_EVENT_GAMEPAD_REMOVED) remove_gamepad(event.gdevice.which);
    }
    if (settings_stale()) apply_settings(false);
    // One ImGui frame for each picture, the menu's: the window's events
    // given to ImGui above are taken by the next frame begun, and a frame of
    // the HD text's own begun in draw() took the clicks, so that the menu
    // never saw one (only the pointer's place, which stays).
    hd_text_in_menu_ = true;
    draw();
    hd_text_in_menu_ = false;
    app_.gui.begin_frame();
    if (app_.settings.toggle(key::kHdText)) hd_text_.draw(app_.renderer, screens_);
    draw_menu();
    app_.gui.end_frame();
    // A video clip goes on while the menu shows: its picture, with the menu.
    clip_picture();
    draw_clip(false);
    // --menu-page: each page's picture once the menu has settled (ImGui
    // lays out a window in its first frames); after the last, the end.
    if (menu_shot_ && !menu_shots_.empty() && ++menu_shot_frames_ == 4) {
      write_menu_shot();
      menu_shot_frames_ = 0;
      if (menu_shot_index_ + 1 < menu_shots_.size()) {
        ++menu_shot_index_;
        start_menu_shot();
      } else {
        end_ = GameEnd::Quit;
      }
    }
    SDL_RenderPresent(app_.renderer);
    if (!vsync_) SDL_Delay(15);
    // Quit or Back to the launcher clicked in the menu: asked first where
    // the game was not saved for a while.
    if (const int asked = std::exchange(leave_asked_, 0); asked != 0 && leave_anyway(asked == 1)) {
      if (asked == 1) {
        log::info("game", "back to the launcher");
        end_ = GameEnd::ToLauncher;
      } else {
        log::info("game", "quit from the menu");
        end_ = GameEnd::Quit;
      }
    }
    if (end_ != GameEnd::Running) return false;
  }
  log::info("game", "continued");
  clock_.restart(SDL_GetTicksNS());
  if (!pipelined_) audio_.restart();  // Pipelined, the emulation thread does (emulation_frame).
  second_started_ = SDL_GetTicksNS();
  frames_this_second_ = pictures_this_second_ = 0;
  return true;
}

// For tests (SD_MENU_CLICK): the pointer moved to the point, pressed and let
// go a few pictures apart, as the window's events, which the menu's loop takes
// as a player's.
void GameScreen::send_menu_click() {
  if (!menu_click_ || scripted_menu_pictures_ <= 0) return;
  SDL_Event event{};
  const SDL_WindowID window = SDL_GetWindowID(app_.window);
  if (scripted_menu_pictures_ == 7) {
    event.type = SDL_EVENT_MOUSE_MOTION;
    event.motion.windowID = window;
    event.motion.x = menu_click_x_;
    event.motion.y = menu_click_y_;
  } else if (scripted_menu_pictures_ == 5 || scripted_menu_pictures_ == 3) {
    event.type = scripted_menu_pictures_ == 5 ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    event.button.windowID = window;
    event.button.button = SDL_BUTTON_LEFT;
    event.button.down = scripted_menu_pictures_ == 5;
    event.button.clicks = 1;
    event.button.x = menu_click_x_;
    event.button.y = menu_click_y_;
    log::info("game", std::string("the left button ") + (event.button.down ? "pressed" : "let go") + " in the menu, for a test");
  } else {
    return;
  }
  SDL_PushEvent(&event);
}

// For tests (SD_CLICKS): a click pressed at its frame and let go a few
// frames later, or a drag pressed, moved along and let go, as the window's
// events, which handle_events takes as a player's; the mouse is where the
// script put it (sample_input).
void GameScreen::send_scripted_clicks() {
  if (scripted_click_next_ >= scripted_clicks_.size()) return;
  const ScriptedClick& c = scripted_clicks_[scripted_click_next_];
  constexpr std::uint64_t kHeldFrames = 6, kDragFrames = 30, kDragHeldFrames = 40;
  const float x = c.x < 0 ? scripted_click_x_ : c.x, y = c.y < 0 ? scripted_click_y_ : c.y;
  const SDL_WindowID window = SDL_GetWindowID(app_.window);
  const bool down = view_.frame >= c.frame && !scripted_click_down_;
  const bool up = scripted_click_down_ && view_.frame >= c.frame + (c.drag ? kDragHeldFrames : kHeldFrames);
  if (c.drag && scripted_click_down_ && !up) {
    // Along the way, a step each frame.
    const float part = std::min(1.0f, static_cast<float>(view_.frame - c.frame) / kDragFrames);
    scripted_mouse_.x = x + (c.to_x - x) * part;
    scripted_mouse_.y = y + (c.to_y - y) * part;
    SDL_Event event{};
    event.type = SDL_EVENT_MOUSE_MOTION;
    event.motion.windowID = window;
    event.motion.x = scripted_mouse_.x;
    event.motion.y = scripted_mouse_.y;
    SDL_PushEvent(&event);
    return;
  }
  if (!down && !up) return;
  scripted_mouse_.on = true;
  if (down) {
    scripted_mouse_.x = x;
    scripted_mouse_.y = y;
  }
  const bool left = c.button == SDL_BUTTON_LEFT;
  if (left) scripted_mouse_.left = down;
  SDL_Event event{};
  event.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
  event.button.windowID = window;
  event.button.button = static_cast<Uint8>(c.button);
  event.button.down = down;
  event.button.clicks = 1;
  event.button.x = scripted_mouse_.x;
  event.button.y = scripted_mouse_.y;
  log::info("game", std::string("the ") + (left ? "left" : "right") + " button " + (down ? "pressed" : "let go") +
                        (c.drag ? " (a drag)" : "") + ", for a test, at " + std::to_string(static_cast<int>(scripted_mouse_.x)) +
                        "," + std::to_string(static_cast<int>(scripted_mouse_.y)));
  scripted_click_down_ = down;
  if (up) ++scripted_click_next_;
  SDL_PushEvent(&event);
}

void GameScreen::draw_menu() {
  const menu::Look* look = &menu_look_;
  const ImGuiViewport* view = ImGui::GetMainViewport();
  const float em = ImGui::GetFontSize();
  // The game is dimmed behind the menu, more and more as it opens.
  ImDrawList* back = ImGui::GetBackgroundDrawList();
  back->AddRectFilled(view->Pos, ImVec2(view->Pos.x + view->Size.x, view->Pos.y + view->Size.y),
                      IM_COL32(10, 15, 28, static_cast<int>(160 * menu::appear("menu dim"))));
  const ImGuiWindowFlags flags = ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                                 ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoBackground;
  if (menu_page_ == MenuPage::Main) {
    draw_main_menu(flags);
    return;
  }
  if (menu_page_ == MenuPage::SlowHint) {
    slow_hint_box(true);
    return;
  }
  // The other pages fade in as they open (they have windows in them, which
  // a page that grows would leave behind).
  const float shown = menu::appear(menu_page_ == MenuPage::Djinn      ? "menu djinn"
                                   : menu_page_ == MenuPage::Treasure ? "menu treasure"
                                   : menu_page_ == MenuPage::Practice ? "menu practice"
                                                                      : "menu settings");
  ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * shown);
  struct AlphaBack {
    ~AlphaBack() { ImGui::PopStyleVar(); }
  } alpha_back;
  if (menu_page_ == MenuPage::Djinn || menu_page_ == MenuPage::Treasure) {
    // The trackers: a board of the design's shape (4:3), as large as the
    // window allows, that draws its own background and frame.
    const float w = std::min(view->Size.x * 0.9f, view->Size.y * 0.9f * 4 / 3);
    ImGui::SetNextWindowPos(ImVec2(view->Pos.x + (view->Size.x - w) / 2, view->Pos.y + (view->Size.y - w * 3 / 4) / 2));
    ImGui::SetNextWindowSize(ImVec2(w, w * 3 / 4));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
    ImGui::Begin(menu_page_ == MenuPage::Djinn ? "###djinn" : "###treasure", nullptr,
                 flags | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar(2);
    if (menu_page_ == MenuPage::Djinn) draw_djinn_page();
    else draw_treasure_page();
    ImGui::End();
    return;
  }
  // Settings and the practice battle: the launcher's planks on a board in a
  // gold frame, nearly as large as the window.
  const float margin = std::floor(std::max(em * 0.6f, std::min(view->Size.x, view->Size.y) * 0.035f));
  const ImRect board(ImVec2(view->Pos.x + margin, view->Pos.y + margin),
                     ImVec2(view->Pos.x + view->Size.x - margin, view->Pos.y + view->Size.y - margin));
  menu::draw_board(back, board, true);
  ImGui::SetNextWindowPos(board.Min);
  ImGui::SetNextWindowSize(board.GetSize());
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(std::floor(em * 1.2f), std::floor(em * 1.0f)));
  ImGui::Begin(menu_page_ == MenuPage::Practice ? "###practice" : "###settings", nullptr,
               flags | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
  ImGui::PopStyleVar();
  if (menu_page_ == MenuPage::Practice) {
    draw_practice_page();
    ImGui::End();
    return;
  }
  // The head: Back, and the page's name; below it the book, as the
  // launcher's settings page has it; at the foot the message bar, with the
  // help of the setting under the pointer.
  {
    // Above the book's column, in the middle with it.
    const float room = ImGui::GetContentRegionAvail().x;
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::floor((room - std::min(room, std::floor(em * SettingsBook::kLineWidth))) / 2));
  }
  if (menu::ribbon_button(look, "Back", false, ImVec2(0.0f, std::floor(em * 2.1f)), true)) menu_page_ = MenuPage::Main;
  ImGui::SameLine(0.0f, em);
  ImGui::BeginGroup();
  ImGui::PushTextWrapPos(0.0f);
  ImGui::PushFont(app_.gui.outlined_font(), em * 1.3f);
  ImGui::PushStyleColor(ImGuiCol_Text, menu::colour::kLight);
  ImGui::TextUnformatted(i18n::tr("Settings"));
  ImGui::PopStyleColor();
  ImGui::PopFont();
  ImGui::PopTextWrapPos();
  ImGui::EndGroup();
  ImGui::Dummy(ImVec2(0, std::floor(em * 0.2f)));
  const float bar_height = std::floor(em * 2.7f);
  ImGui::BeginChild("book", ImVec2(0, std::max(em * 4, ImGui::GetContentRegionAvail().y - bar_height - em * 0.6f)),
                    ImGuiChildFlags_NavFlattened, ImGuiWindowFlags_NoBackground);
  app_.settings_changed(book_.draw(app_.settings));
  ImGui::EndChild();
  const std::string& help = book_.hovered_help();
  const ImVec2 bar_min(ImGui::GetCursorScreenPos().x, ImGui::GetCursorScreenPos().y + em * 0.6f - ImGui::GetStyle().ItemSpacing.y);
  // As wide as the book's lines, under them.
  const float bar_room = ImGui::GetContentRegionAvail().x;
  const float bar_width = std::min(bar_room, std::floor(em * SettingsBook::kLineWidth));
  const float bar_left = bar_min.x + std::floor((bar_room - bar_width) / 2);
  const ImRect bar(ImVec2(bar_left, bar_min.y), ImVec2(bar_left + bar_width, bar_min.y + bar_height));
  menu::message_bar(look, ImGui::GetWindowDrawList(), bar, help.empty() ? std::string(i18n::tr("Changes take effect at once and are kept.")) : help);
  ImGui::End();
}

// The menu's first page, as the design has it: a board of dark wood with a
// card of parchment on it, the pages as ribbons, and below a line the
// buttons that leave.
void GameScreen::draw_main_menu(ImGuiWindowFlags flags) {
  namespace colour = menu::colour;
  using Djinn = game::DjinnCount;
  const menu::Look* look = &menu_look_;
  const ImGuiViewport* view = ImGui::GetMainViewport();
  const float em = ImGui::GetFontSize();
  const float width = std::floor(std::min(view->Size.x - em * 2, em * 27));
  ImGui::SetNextWindowPos(ImVec2(view->Pos.x + view->Size.x / 2, view->Pos.y + view->Size.y / 2), ImGuiCond_Always,
                          ImVec2(0.5f, 0.5f));
  ImGui::SetNextWindowSizeConstraints(ImVec2(width, 0), ImVec2(width, std::max(em * 6, view->Size.y - em * 2)));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(std::floor(em * 0.9f), std::floor(em * 0.9f)));
  // The window's title in the program's language; its id stays the same.
  ImGui::Begin((std::string(i18n::tr("Paused")) + "###paused").c_str(), nullptr, flags | ImGuiWindowFlags_AlwaysAutoResize);
  ImGui::PopStyleVar();
  {
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    ImDrawList* list = ImGui::GetWindowDrawList();
    list->PushClipRect(window->Pos, ImVec2(window->Pos.x + window->Size.x, window->Pos.y + window->Size.y), false);
    menu::draw_board(list, ImRect(window->Pos, ImVec2(window->Pos.x + window->Size.x, window->Pos.y + window->Size.y)), false);
    list->PopClipRect();
  }
  menu::begin_card(look, menu::Card::Paper);
  menu::heading(look, "Paused");
  ImGui::Dummy(ImVec2(0, std::floor(em * 0.1f)));
  // Lower ribbons where the window is short, so that all of it shows.
  const ImVec2 ribbon(-1.0f, std::floor(em * (view->Size.y < em * 34 ? 2.1f : 2.6f)));
  if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
  if (menu::ribbon_button(look, "Continue", true, ribbon, true)) menu_open_ = false;
  if (djinn_known_.load()) {
    const Djinn::Found found = djinn_found();
    const std::string count = i18n::trf("{0} of {1}", {std::to_string(Djinn::staying(found)), std::to_string(Djinn::kInGame)});
    if (menu::ribbon_button(look, "Djinn", false, ribbon, true, count.c_str())) menu_page_ = MenuPage::Djinn;
    // Each element's Djinn found, in its colour, under the count.
    std::string counts[4];
    float room = 0;
    for (int e = 0; e < 4; ++e) {
      int have = 0;
      for (int n = 0; n < Djinn::kPerElement; ++n)
        have += found.test(static_cast<std::size_t>(Djinn::bit(Djinn::kElements[static_cast<std::size_t>(e)], n))) ? 1 : 0;
      counts[e] = std::to_string(have);
      room += em * 1.3f + ImGui::CalcTextSize(counts[e].c_str()).x;
    }
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImGui::Dummy(ImVec2(ImGui::GetContentRegionAvail().x, em));
    ImDrawList* list = ImGui::GetWindowDrawList();
    float x = at.x + ImGui::GetItemRectSize().x - em * 0.9f - room;
    for (int e = 0; e < 4; ++e) {
      list->AddCircleFilled(ImVec2(x + em * 0.35f, at.y + em * 0.5f), em * 0.35f, seal::kElements[e], 16);
      list->AddText(ImVec2(x + em * 0.85f, at.y), ImGui::GetColorU32(colour::kInk), counts[e].c_str());
      x += em * 1.3f + ImGui::CalcTextSize(counts[e].c_str()).x;
    }
  }
  if (treasure_known_.load() && !chests_.empty()) {
    const std::string count = i18n::trf("{0} of {1}", {std::to_string(treasure_found()), std::to_string(chests_.size())});
    if (menu::ribbon_button(look, "Chests", false, ribbon, true, count.c_str())) menu_page_ = MenuPage::Treasure;
  }
  if (menu::ribbon_button(look, "Settings", false, ribbon, true)) menu_page_ = MenuPage::Settings;
  menu::rule(look);
  // The buttons that leave the game, in a row where they fit, else one
  // above the other.
  struct Leave {
    const char* label;
    int what;
  };
  std::vector<Leave> leave = {{"Report a problem", 0}};
  if (can_go_back_) leave.push_back({"Back to the launcher", 1});
  leave.push_back({"Quit", 2});
  const float spacing = ImGui::GetStyle().ItemSpacing.x;
  const float room = ImGui::GetContentRegionAvail().x;
  const float each = std::floor((room - spacing * static_cast<float>(leave.size() - 1)) / static_cast<float>(leave.size()));
  bool row = true;
  for (const Leave& l : leave)
    if (ImGui::CalcTextSize(i18n::tr(l.label)).x + em * 1.8f > each) row = false;
  for (std::size_t i = 0; i < leave.size(); ++i) {
    if (row && i != 0) ImGui::SameLine();
    const bool pressed = menu::choice_button(look, leave[i].label, false, ImVec2(row ? each : -FLT_MIN, std::floor(em * 2.2f)));
    if (leave[i].what == 0) {
      if (pressed) report_problem(app_);
      if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", i18n::tr("Opens the form for a problem report on GitHub, and the log folder.\n"
                                         "Attach the log; never the ROM, saves or other game files."));
    } else if (pressed) {
      // Asked once this frame has ended: the warning about unsaved play is
      // a dialog with ImGui frames of its own (leave_asked).
      leave_asked_ = leave[i].what;
    }
  }
  menu::end_card(look);
  // How to go back, on the wood below the card.
  ImGui::Dummy(ImVec2(0, std::floor(em * 0.05f)));
  const char* esc = i18n::tr("Esc: back to the game");
  ImGui::PushFont(app_.gui.plain_font(), std::floor(em * 0.86f));
  const float esc_width = ImGui::CalcTextSize(esc).x;
  if (esc_width < ImGui::GetContentRegionAvail().x)
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::floor((ImGui::GetContentRegionAvail().x - esc_width) / 2));
  ImGui::PushStyleColor(ImGuiCol_Text, colour::kPaper);
  ImGui::TextUnformatted(esc);
  ImGui::PopStyleColor();
  ImGui::PopFont();
  // It grows from the middle of the window as it opens.
  menu::grow_window(ImVec2(view->Pos.x + view->Size.x / 2, view->Pos.y + view->Size.y / 2));
  ImGui::End();
}

void GameScreen::draw_practice_page() {
  using game::PracticeBattle;
  using game::PracticeSetup;
  const menu::Look* look = &menu_look_;
  const float em = ImGui::GetFontSize();
  PracticeSetup& c = practice_choice_;
  if (!practice_choice_loaded_) {
    c = practice_.setup();
    practice_choice_loaded_ = true;
  }
  const std::vector<ui::PartyMember> party =
      ui::read_party(std::span<const std::uint8_t>(console_->bus().main_memory(), nds::Arm9Bus::kMainRamSize));
  const std::map<std::uint32_t, std::string> fought = fought_.all();
  const game::PracticeBattle::Records records = practice_.records();
  int total = 0;
  for (const PracticeSetup::Enemy& e : c.enemies) total += e.count;

  // All of it in one column in the middle, no wider than reads well.
  {
    const float room = ImGui::GetContentRegionAvail().x;
    const float column = std::min(room, std::floor(em * 80));
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::floor((room - column) / 2));
    ImGui::BeginChild("column", ImVec2(column, 0), ImGuiChildFlags_NavFlattened,
                      ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
  }
  // The head: the page's name, and what a practice battle gives.
  menu::heading(look, "Practice battle");
  menu::begin_card(look, menu::Card::Paper);
  menu::small_text(look, i18n::tr("A practice battle: choose the enemies, their strength and who fights. "
                                  "It gives a quarter of the experience, times the strength. The first win over "
                                  "a kind of enemy at 200 percent or more also gives its coins (times the strength) and its item, once."));
  menu::end_card(look);

  // Left: the enemies the save has fought; right: the battle. One above
  // the other where the window is narrow. Each on a card, its list scrolled.
  const ImGuiStyle& style = ImGui::GetStyle();
  const float foot = std::floor(em * 2.5f) + style.ItemSpacing.y * 2;
  const ImVec2 room = ImGui::GetContentRegionAvail();
  const bool stacked = room.x < em * 32;
  const float area = std::max(em * 8, room.y - foot);
  const ImVec2 column(stacked ? room.x : std::floor((room.x - style.ItemSpacing.x) / 2),
                      stacked ? std::floor((area - style.ItemSpacing.y) / 2) : area);
  const auto begin_column = [&](const char* id, const char* title) {
    ImGui::BeginChild(id, column, ImGuiChildFlags_NavFlattened, ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar);
    menu::begin_card(look, menu::Card::Paper);
    menu::title(look, title);
    const float inner = ImGui::GetContentRegionAvail().y - std::floor(em * 0.85f) - style.ItemSpacing.y;
    ImGui::BeginChild("list", ImVec2(0, std::max(em * 3, inner)), ImGuiChildFlags_NavFlattened, ImGuiWindowFlags_NoBackground);
    ImGui::PushTextWrapPos(0.0f);
  };
  const auto end_column = [&] {
    ImGui::PopTextWrapPos();
    ImGui::EndChild();
    menu::end_card(look);
    ImGui::EndChild();
  };

  begin_column("fought", "Enemies you have fought");
  if (fought.empty()) menu::small_text(look, "None yet: enemies are listed once you have fought them.");
  for (const auto& [id, name] : fought) {
    if (id < PracticeBattle::kFirstEnemy || id >= PracticeBattle::kFirstEnemy + PracticeBattle::kEnemyCount) continue;
    const bool full = total >= PracticeBattle::kMostEnemies || static_cast<int>(c.enemies.size()) >= PracticeBattle::kSlots;
    const bool in = std::any_of(c.enemies.begin(), c.enemies.end(), [&](const PracticeSetup::Enemy& e) { return e.id == id; });
    std::string detail;
    if (const auto b = records.beaten.find(id); b != records.beaten.end())
      detail = i18n::trf("beaten at {0}%", {std::to_string(b->second)});
    if (const auto r = records.rewarded.find(id); r == records.rewarded.end() || !r->second) detail += detail.empty() ? "*" : "  *";
    ImGui::BeginDisabled(full || in);
    if (menu::list_button(look, ("##e" + std::to_string(id)).c_str(), name, in, detail)) c.enemies.push_back({id, 1});
    ImGui::EndDisabled();
  }
  if (!fought.empty()) menu::small_text(look, "*: its reward is still to be won");
  end_column();

  if (!stacked) ImGui::SameLine();
  begin_column("battle", i18n::trf("The enemies ({0} of {1})", {std::to_string(total), std::to_string(PracticeBattle::kMostEnemies)}).c_str());
  const float step = std::floor(em * 2.0f);
  for (std::size_t i = 0; i < c.enemies.size(); ++i) {
    PracticeSetup::Enemy& e = c.enemies[i];
    ImGui::PushID(static_cast<int>(i));
    const auto name = fought.find(e.id);
    // The name, and at the right how many: fewer, more, or none.
    const std::string count = std::to_string(e.count);
    const float controls = step * 3 + ImGui::CalcTextSize("00").x + style.ItemSpacing.x * 4;
    // In line with the buttons' text (theirs is padded so).
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(em * 0.95f, em * 0.42f));
    ImGui::AlignTextToFramePadding();
    ImGui::PopStyleVar();
    ImGui::PushTextWrapPos(std::max(ImGui::GetCursorPosX() + em * 4, ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - controls));
    menu::label(look, name != fought.end() ? name->second.c_str() : std::to_string(e.id).c_str());
    ImGui::PopTextWrapPos();
    ImGui::SameLine();
    const float left = ImGui::GetContentRegionAvail().x;
    if (left > controls) ImGui::SetCursorPosX(ImGui::GetCursorPosX() + left - controls);
    ImGui::BeginDisabled(e.count <= 1);
    if (menu::action_button(look, "-", ImVec2(step, 0))) --e.count;
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(em * 0.95f, em * 0.42f));
    ImGui::AlignTextToFramePadding();
    ImGui::PopStyleVar();
    menu::label(look, count.c_str());
    ImGui::SameLine();
    ImGui::BeginDisabled(e.count >= PracticeBattle::kMostOfOne || total >= PracticeBattle::kMostEnemies);
    if (menu::action_button(look, "+", ImVec2(step, 0))) ++e.count;
    ImGui::EndDisabled();
    ImGui::SameLine();
    const bool gone = menu::action_button(look, "x", ImVec2(step, 0));
    ImGui::PopID();
    if (gone) {
      c.enemies.erase(c.enemies.begin() + static_cast<std::ptrdiff_t>(i));
      break;
    }
  }
  menu::rule(look);
  menu::title(look, "Strength of the enemies (level and stats)");
  ImGui::SetNextItemWidth(-FLT_MIN);
  ImGui::SliderInt("##strength", &c.strength, PracticeBattle::kLeastStrength, PracticeBattle::kMostStrength, "%d %%");
  if (!c.enemies.empty()) {
    const auto f = records.fastest.find(PracticeBattle::key(c));
    if (f != records.fastest.end()) {
      const std::uint64_t seconds = f->second / 60;
      char time[32];
      std::snprintf(time, sizeof time, "%llu:%02llu", static_cast<unsigned long long>(seconds / 60),
                    static_cast<unsigned long long>(seconds % 60));
      menu::label(look, i18n::trf("Quickest win with this choice: {0}", {time}).c_str());
    } else {
      menu::small_text(look, "Not won yet with this choice.");
    }
  }
  menu::rule(look);
  menu::title(look, "Who fights (click in the order they are to stand; up to four)");
  for (const ui::PartyMember& m : party) {
    const auto at = std::find(c.party.begin(), c.party.end(), m.who);
    const bool in = at != c.party.end();
    const std::string label = in ? std::to_string(at - c.party.begin() + 1) + ". " + m.name : m.name;
    ImGui::BeginDisabled(!in && c.party.size() >= 4);
    if (menu::list_button(look, ("##p" + std::to_string(m.who)).c_str(), label, in, i18n::trf("Lv {0}", {std::to_string(m.level)}))) {
      if (in) c.party.erase(at);
      else c.party.push_back(m.who);
    }
    ImGui::EndDisabled();
  }
  if (c.party.empty()) menu::small_text(look, "None chosen: the party as it stands.");
  end_column();

  // The foot: Done (once an enemy is chosen), Cancel, and what comes next.
  const float button = std::floor(em * 2.5f);
  ImGui::BeginDisabled(c.enemies.empty());
  if (menu::gold_button(look, "Done", ImVec2(0, button), false)) {
    practice_.set(c);
    log::info("game", "practice battle chosen");
    menu_open_ = false;
  }
  ImGui::EndDisabled();
  ImGui::SameLine();
  if (menu::action_button(look, "Cancel", ImVec2(0, button))) menu_open_ = false;
  ImGui::SameLine(0.0f, em);
  const char* next = i18n::tr("Then answer the keeper in the game.");
  ImGui::PushFont(app_.gui.plain_font(), std::floor(em * 0.9f));
  const float y = ImGui::GetCursorPosY();
  const float wrap = ImGui::GetContentRegionAvail().x;
  const float h = ImGui::CalcTextSize(next, nullptr, false, wrap).y;
  ImGui::SetCursorPosY(y + std::max(0.0f, (button - h) / 2));
  ImGui::PushTextWrapPos(0.0f);
  ImGui::PushStyleColor(ImGuiCol_Text, menu::colour::kLight);
  ImGui::TextUnformatted(next);
  ImGui::PopStyleColor();
  ImGui::PopTextWrapPos();
  ImGui::PopFont();
  ImGui::EndChild();
}

game::Treasure::Opened GameScreen::treasure_opened() const {
  game::Treasure::Opened opened;
  for (std::size_t w = 0; w < treasure_words_.size(); ++w) {
    const std::uint32_t bits = treasure_words_[w].load();
    for (int b = 0; b < 32; ++b)
      if ((bits >> b) & 1u) opened.set(w * 32 + static_cast<std::size_t>(b));
  }
  return opened;
}

int GameScreen::treasure_found() const {
  const game::Treasure::Opened opened = treasure_opened();
  int count = 0;
  for (const game::Chest& chest : chests_)
    count += opened.test(static_cast<std::size_t>(chest.flag - game::Treasure::kFirstFlag)) ? 1 : 0;
  return count;
}

// The trackers' Back: to the menu's first page, or out of the menu when it
// was opened on the tracker (from the side column).
void GameScreen::leave_tracker() {
  if (menu_page_alone_) menu_open_ = false;
  else menu_page_ = MenuPage::Main;
}

namespace {

// A title as the design has it, in capitals (the program's languages need
// no more than A to Z for that).
std::string capitals(std::string text) {
  for (char& c : text)
    if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
  return text;
}

// The trackers' left column's head: Back at its left, the page's title in
// the middle of the column (moved right if Back is in its way).
bool tracker_head(const seal::Look& look, float column_width, const std::string& title) {
  ImDrawList* draw = ImGui::GetWindowDrawList();
  const char* back = i18n::tr("Back");
  const float back_width = seal::text_size(look, 13, back, true).x / look.u + 26;
  const bool pressed =
      seal::pill(look, "##back", look.at(38, 40), look.at(38 + back_width, 66), back, 13, seal::kGold, 0, seal::kBright);
  const ImVec2 size = seal::text_size(look, 22, title, true, 1.8f);
  const float x = std::max(38 + column_width / 2 - size.x / look.u / 2, 38 + back_width + 10);
  seal::text(draw, look, look.at(x, 38), 22, seal::kBright, title, true, 1.8f);
  return pressed;
}

// The middle of a seal: the number found, large, and below it "of n ...".
void seal_middle(const seal::Look& look, ImVec2 centre, int found, const std::string& below) {
  ImDrawList* draw = ImGui::GetWindowDrawList();
  const std::string number = std::to_string(found);
  const ImVec2 n = seal::text_size(look, 40, number, true), b = seal::text_size(look, 15, below);
  const float top = centre.y - (n.y + b.y) / 2;
  seal::text(draw, look, ImVec2(centre.x - n.x / 2, top), 40, seal::kStrong, number, true);
  seal::text(draw, look, ImVec2(centre.x - b.x / 2, top + n.y), 15, seal::kQuiet, below);
}

// The scrollbars of the trackers' lists, in the board's colours.
void push_tracker_scrollbar(const seal::Look& look) {
  ImGui::PushStyleColor(ImGuiCol_ScrollbarBg, IM_COL32(0, 0, 0, 0));
  ImGui::PushStyleColor(ImGuiCol_ScrollbarGrab, seal::kDarkGold);
  ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabHovered, seal::kGold);
  ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabActive, seal::kBright);
  ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, look.s(8));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
}

void pop_tracker_scrollbar() {
  ImGui::PopStyleVar(2);
  ImGui::PopStyleColor(4);
}

}  // namespace

void GameScreen::draw_treasure_page() {
  ImDrawList* draw = ImGui::GetWindowDrawList();
  const seal::Look look = seal::board(draw, ImGui::GetWindowPos(), ImGui::GetWindowSize());
  const game::Treasure::Opened opened = treasure_opened();
  const auto is_open = [&](const game::Chest& chest) {
    return opened.test(static_cast<std::size_t>(chest.flag - game::Treasure::kFirstFlag));
  };
  // The name of what is in a chest, from the game's kernel text.
  const auto content = [&](const game::Chest& chest) -> std::string {
    if (chest.coins()) return i18n::tr("Coins");
    const std::size_t at = static_cast<std::size_t>(kFirstItemName + chest.item);
    if (chest.item == 0 || at >= kernel_text_.size() || kernel_text_[at].empty()) return i18n::tr("Treasure");
    std::string name = kernel_text_[at];
    if (name[0] >= 'a' && name[0] <= 'z') name[0] = static_cast<char>(name[0] - 'a' + 'A');
    return name;
  };
  // The places in the order of the story (the game's place names are in
  // that order), the chests without a known place last; how many chests
  // each has, and how many of them are open.
  struct Place {
    int place = -1, have = 0, all = 0;
  };
  std::vector<Place> places;
  for (const game::Chest& chest : chests_) {
    auto p = std::find_if(places.begin(), places.end(), [&](const Place& q) { return q.place == chest.place; });
    if (p == places.end()) p = places.insert(places.end(), Place{chest.place});
    ++p->all;
    p->have += is_open(chest) ? 1 : 0;
  }
  std::sort(places.begin(), places.end(), [](const Place& a, const Place& b) {
    const auto key = [](int p) {
      if (p == game::Treasure::kIslandNearTonfon) return 65.5;  // After Tonfon.
      return p < 0 ? 1e9 : static_cast<double>(p);
    };
    return key(a.place) < key(b.place);
  });
  const auto place_name = [&](int place) -> std::string {
    if (place == game::Treasure::kIslandNearTonfon) return i18n::tr("An island near Tonfon");
    if (place >= 0 && static_cast<std::size_t>(place) < place_names_.size() && !place_names_[static_cast<std::size_t>(place)].empty())
      return place_names_[static_cast<std::size_t>(place)];
    return i18n::tr("Other places");
  };
  // On opening, the last place in the story with a chest opened: where the
  // player is most likely to be.
  const bool scroll_to_chosen = !treasure_place_chosen_;
  if (!treasure_place_chosen_ && !places.empty()) {
    treasure_place_ = places.front().place;
    for (const Place& p : places)
      if (p.have > 0 && p.place >= 0) treasure_place_ = p.place;
    treasure_place_chosen_ = true;
  }
  int total = 0;
  for (const Place& p : places) total += p.have;

  // Left: the title, a ring of all the chests opened, and the chosen
  // place's chests with what was in them.
  if (tracker_head(look, 250, capitals(i18n::tr("Chests")))) leave_tracker();
  const ImVec2 centre = look.at(163, 193);
  draw->AddCircleFilled(centre, look.s(110), seal::kPanel, 96);
  draw->AddCircle(centre, look.s(110), seal::kDarkGold, 96, look.s(2));
  draw->AddCircle(centre, look.s(92), seal::kPanelEdge, 96, look.s(14));
  if (total > 0 && !chests_.empty())
    seal::arc(draw, centre, look.s(92), -90, -90 + 360.0f * static_cast<float>(total) / static_cast<float>(chests_.size()), seal::kBright,
              look.s(14));
  seal_middle(look, centre, total, i18n::trf("of {0} opened", {std::to_string(chests_.size())}));

  draw->AddRectFilled(look.at(38, 320), look.at(288, 538), seal::kPanel, look.s(10));
  draw->AddRect(look.at(38, 320), look.at(288, 538), seal::kPanelEdge, look.s(10), 0, std::max(1.0f, look.s(1)));
  push_tracker_scrollbar(look);
  ImGui::SetCursorScreenPos(look.at(50, 330));
  ImGui::BeginChild("##chests", ImVec2(look.s(232), look.s(200)), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
  {
    ImDrawList* list = ImGui::GetWindowDrawList();
    const float width = 232 - 10;  // Room for the scrollbar.
    ImVec2 at = ImGui::GetCursorScreenPos();
    const float name_height = seal::wrapped(list, look, at, width, 16, seal::kBright, place_name(treasure_place_));
    seal::wrapped(list, look, ImVec2(at.x + 1, at.y), width, 16, seal::kBright, place_name(treasure_place_));  // Bold.
    float y = name_height + 8;
    for (const game::Chest& chest : chests_) {
      if (chest.place != treasure_place_) continue;
      const bool open = is_open(chest);
      const ImVec2 row(at.x, at.y + look.s(y));
      seal::chest(list, row, ImVec2(row.x + look.s(28), row.y + look.s(24)), open);
      const std::string label = open ? content(chest) : std::string(i18n::tr("Not opened yet"));
      const float h = seal::text_size(look, 14, label, true).y / look.u;
      seal::text(list, look, ImVec2(row.x + look.s(36), row.y + look.s((24 - h) / 2)), 14, open ? seal::kText : seal::kUnknown,
                 label, true);
      y += 24 + 8;
    }
    ImGui::Dummy(ImVec2(look.s(width), look.s(y)));
  }
  ImGui::EndChild();

  // Right: every place, a line each with its count and a bar, to choose.
  seal::text(draw, look, look.at(314, 38), 13, seal::kQuiet, i18n::tr("Places in the order of the story"));
  ImGui::SetCursorScreenPos(look.at(306, 62));
  ImGui::BeginChild("##places", ImVec2(look.s(424), look.s(476)), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
  {
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, look.s(4)));
    ImDrawList* list = ImGui::GetWindowDrawList();
    const float width = 424 - 12;
    for (const Place& p : places) {
      const ImVec2 at = ImGui::GetCursorScreenPos();
      const ImVec2 end(at.x + look.s(width), at.y + look.s(50));
      const bool chosen = p.place == treasure_place_;
      if (ImGui::InvisibleButton(("##place" + std::to_string(p.place)).c_str(), ImVec2(end.x - at.x, end.y - at.y)))
        treasure_place_ = p.place;
      const bool hovered = ImGui::IsItemHovered() || ImGui::IsItemFocused();
      if (chosen && scroll_to_chosen) ImGui::SetScrollHereY(0.3f);
      if (chosen) list->AddRectFilled(at, end, seal::kChosen, look.s(10));
      else if (hovered) list->AddRectFilled(at, end, seal::faded(seal::kChosen, 0.5f), look.s(10));
      if (chosen || hovered)
        list->AddRect(at, end, chosen ? seal::kRing : seal::faded(seal::kRing, 0.45f), look.s(10), 0, look.s(2));
      // The name and count, and below them the bar of the chests opened.
      const std::string count = std::to_string(p.have) + " / " + std::to_string(p.all);
      const bool done = p.have == p.all;
      const ImVec2 c = seal::text_size(look, 15, count, true);
      const float star = done ? 18 : 0;
      const float right = at.x + look.s(width - 14 - star);
      seal::text(list, look, ImVec2(right - c.x, at.y + look.s(7)), 15, seal::kStrong, count, true);
      if (done) seal::star(list, ImVec2(right + look.s(10), at.y + look.s(7) + c.y / 2), look.s(7), seal::kStrong);
      list->PushClipRect(at, ImVec2(right - c.x - look.s(8), end.y), true);
      seal::text(list, look, ImVec2(at.x + look.s(14), at.y + look.s(7)), 15, done ? seal::kBright : seal::kText,
                 place_name(p.place), true);
      list->PopClipRect();
      const ImVec2 bar(at.x + look.s(14), at.y + look.s(36));
      const float bar_width = look.s(width - 28);
      list->AddRectFilled(bar, ImVec2(bar.x + bar_width, bar.y + look.s(6)), seal::kPanelEdge, look.s(3));
      if (p.have > 0)
        list->AddRectFilled(bar, ImVec2(bar.x + bar_width * static_cast<float>(p.have) / static_cast<float>(p.all), bar.y + look.s(6)),
                            seal::kBright, look.s(3));
    }
    ImGui::PopStyleVar();
  }
  ImGui::EndChild();
  pop_tracker_scrollbar();
}

game::DjinnCount::Found GameScreen::djinn_found() const {
  return game::DjinnCount::Found(djinn_low_.load()) | (game::DjinnCount::Found(djinn_high_.load()) << 64);
}

void GameScreen::draw_djinn_page() {
  using Djinn = game::DjinnCount;
  ImDrawList* draw = ImGui::GetWindowDrawList();
  const seal::Look look = seal::board(draw, ImGui::GetWindowPos(), ImGui::GetWindowSize());
  const Djinn::Found found = djinn_found();
  static constexpr const char* kElementNames[] = {"Venus", "Mercury", "Mars", "Jupiter"};
  const auto has = [&](int bit) { return found.test(static_cast<std::size_t>(bit)); };
  const auto name_of = [&](int bit) {
    const std::size_t at = static_cast<std::size_t>(Djinn::kFirstName + bit);
    return at < kernel_text_.size() ? kernel_text_[at] : std::string();
  };
  int have[4] = {};
  for (int e = 0; e < 4; ++e)
    for (int n = 0; n < Djinn::kPerElement; ++n) have[e] += has(Djinn::bit(Djinn::kElements[static_cast<std::size_t>(e)], n)) ? 1 : 0;
  Djinn::agree(djinn_element_, djinn_chosen_);

  // Left: the title; the seal, a quarter for each element filled as far as
  // its Djinn are found, around the number found; each element's count.
  if (tracker_head(look, 270, capitals(i18n::tr("Djinn")))) leave_tracker();
  const ImVec2 centre = look.at(173, 208);
  draw->AddCircleFilled(centre, look.s(124), seal::kPanel, 96);
  draw->AddCircle(centre, look.s(124), seal::kDarkGold, 96, look.s(2));
  seal::dashed_circle(draw, centre, look.s(84), look.s(3), look.s(5), seal::kDarkGold, look.s(1.5f));
  for (int e = 0; e < 4; ++e) {
    const float from = -90.0f + 90.0f * static_cast<float>(e) + 3;
    const float part = std::max(static_cast<float>(have[e]) / Djinn::kPerElement, 0.001f);
    seal::arc(draw, centre, look.s(104), from, from + 84, seal::mixed(seal::kElements[e], seal::kPanel, 0.22f), look.s(16));
    seal::arc(draw, centre, look.s(104), from, from + 84 * part, seal::kElements[e], look.s(16));
  }
  seal_middle(look, centre, Djinn::staying(found), i18n::trf("of {0} found", {std::to_string(Djinn::kInGame)}));
  for (int e = 0; e < 4; ++e) {
    const float x = 38 + static_cast<float>(e % 2) * 142, y = 352 + static_cast<float>(e / 2) * 26;
    draw->AddCircleFilled(look.at(x + 6, y + 9), look.s(6), seal::kElements[e], 16);
    seal::text(draw, look, look.at(x + 18, y), 14, seal::kText, i18n::tr(kElementNames[e]));
    const std::string count = std::to_string(have[e]) + " / " + std::to_string(Djinn::kPerElement);
    const ImVec2 c = seal::text_size(look, 14, count, true);
    seal::text(draw, look, ImVec2(look.at(x + 128, y).x - c.x, look.at(x, y).y), 14, seal::kStrong, count, true);
  }

  // Right: a tab for each element, and its Djinn, two to a line.
  const float tab = (404.0f - 18) / 4;
  {
    // The chosen element's fill glides to the one chosen next (app/menu_widgets.h).
    const float x = 326 + static_cast<float>(djinn_element_) * (tab + 6);
    const ImRect at = menu::glide_rect("element pill", ImRect(look.at(x, 38), look.at(x + tab, 74)));
    draw->AddRectFilled(at.Min, at.Max, seal::kElements[djinn_element_], at.GetHeight() / 2);
  }
  for (int e = 0; e < 4; ++e) {
    const float x = 326 + static_cast<float>(e) * (tab + 6);
    const bool on = e == djinn_element_;
    if (seal::pill(look, ("##element" + std::to_string(e)).c_str(), look.at(x, 38), look.at(x + tab, 74), i18n::tr(kElementNames[e]),
                   14, seal::kElements[e], 0, on ? IM_COL32_WHITE : seal::kElements[e]) &&
        e != djinn_element_) {
      // Another element: its first Djinn is the chosen one.
      djinn_element_ = e;
      djinn_chosen_ = -1;
      djinn_hint_ = false;
      Djinn::agree(djinn_element_, djinn_chosen_);
    }
  }
  draw->AddRectFilled(look.at(326, 84), look.at(730, 388), seal::kPanel, look.s(10));
  draw->AddRect(look.at(326, 84), look.at(730, 388), seal::kPanelEdge, look.s(10), 0, std::max(1.0f, look.s(1)));
  const auto element = Djinn::kElements[static_cast<std::size_t>(djinn_element_)];
  for (int n = 0; n < Djinn::kPerElement; ++n) {
    const int bit = Djinn::bit(element, n);
    const bool got = has(bit);
    const float x = 337 + static_cast<float>(n % 2) * 196, y = 93 + static_cast<float>(n / 2) * 32;
    const ImVec2 at = look.at(x, y), end = look.at(x + 186, y + 30);
    ImGui::SetCursorScreenPos(at);
    if (ImGui::InvisibleButton(("##djinn" + std::to_string(bit)).c_str(), ImVec2(end.x - at.x, end.y - at.y))) {
      djinn_chosen_ = bit;
      djinn_hint_ = false;
    }
    const bool hovered = ImGui::IsItemHovered() || ImGui::IsItemFocused();
    if (bit == djinn_chosen_) draw->AddRect(at, end, seal::kRing, look.s(8), 0, look.s(2));
    else if (hovered) draw->AddRect(at, end, seal::faded(seal::kRing, 0.45f), look.s(8), 0, look.s(2));
    // The element's Djinn from the game's guide: in colour when found, its
    // shape in pale ink when not.
    SDL_Texture* picture = got ? djinn_pictures_[static_cast<std::size_t>(djinn_element_)]
                               : djinn_shapes_[static_cast<std::size_t>(djinn_element_)];
    if (picture != nullptr) {
      const ImTextureRef tex(static_cast<ImTextureID>(reinterpret_cast<std::intptr_t>(picture)));
      draw->AddImage(tex, look.at(x + 7, y + 2), look.at(x + 33, y + 28), ImVec2(0, 0), ImVec2(1, 1),
                     got ? IM_COL32_WHITE : seal::faded(seal::kUnknown, 0.6f));
    }
    const std::string label = got ? name_of(bit) : std::string("???");
    const ImVec2 t = seal::text_size(look, 14, label, true);
    seal::text(draw, look, ImVec2(look.at(x + 40, 0).x, at.y + (end.y - at.y - t.y) / 2), 14, got ? seal::kText : seal::kUnknown,
               label, true);
    if (got) seal::tick(draw, look.at(x + 164, y + 8), look.at(x + 178, y + 22), seal::kTick, look.s(2.4f));
  }

  // Below: the chosen Djinn, and where it is found (for one still to find,
  // only when asked: the hint would give it away).
  draw->AddLine(look.at(326, 400), look.at(730, 400), seal::kDarkGold, std::max(1.0f, look.s(1)));
  Djinn::agree(djinn_element_, djinn_chosen_);
  const int chosen_element = djinn_element_;
  const bool got = has(djinn_chosen_);
  const std::string name = got ? name_of(djinn_chosen_) : std::string(i18n::tr("Unknown Djinn"));
  const ImVec2 n = seal::text_size(look, 20, name, true);
  seal::text(draw, look, look.at(326, 408), 20, seal::kElements[chosen_element], name, true);
  const std::string state =
      std::string(i18n::tr(kElementNames[chosen_element])) + " \xC2\xB7 " + i18n::tr(got ? "Found" : "Not found yet");
  const ImVec2 st = seal::text_size(look, 13, state);
  seal::text(draw, look, ImVec2(look.at(326, 0).x + n.x + look.s(10), look.at(0, 408).y + n.y - st.y - look.s(2)), 13, seal::kQuiet,
             state);
  const char* place = game::djinn_place(djinn_chosen_);
  push_tracker_scrollbar(look);
  ImGui::SetCursorScreenPos(look.at(326, 408 + n.y / look.u + 4));
  ImGui::BeginChild("##about", ImVec2(look.s(404), look.at(0, 538).y - ImGui::GetCursorScreenPos().y), ImGuiChildFlags_None,
                    ImGuiWindowFlags_NoBackground);
  {
    ImDrawList* list = ImGui::GetWindowDrawList();
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float width = 404 - 12;
    float y = 0;
    if (place != nullptr && (got || djinn_hint_))
      y += seal::wrapped(list, look, at, width, 14, seal::kText, i18n::trf("Where: {0}", {i18n::tr(place)})) + 4;
    if (got) {
      const std::size_t about = static_cast<std::size_t>(Djinn::kFirstAbout + djinn_chosen_);
      if (about < kernel_text_.size()) {
        // The guide's lines are broken for the DS's box: here they flow.
        std::string words = kernel_text_[about];
        std::replace(words.begin(), words.end(), '\n', ' ');
        y += seal::wrapped(list, look, ImVec2(at.x, at.y + look.s(y)), width, 14, seal::kQuiet, words);
      }
    } else if (place != nullptr && !djinn_hint_) {
      const char* ask = i18n::tr("Show a hint to where it is");
      const float w = seal::text_size(look, 13, ask, true).x / look.u + 28;
      if (seal::pill(look, "##hint", ImVec2(at.x, at.y + look.s(2)), ImVec2(at.x + look.s(w), at.y + look.s(30)), ask, 13, seal::kGold, 0,
                     seal::kBright))
        djinn_hint_ = true;
      y += 32;
      ImGui::SetCursorScreenPos(at);
    }
    ImGui::Dummy(ImVec2(look.s(width), look.s(y)));
  }
  ImGui::EndChild();
  pop_tracker_scrollbar();
}

bool GameScreen::debug_hotkey(SDL_Scancode code, SDL_GamepadButton button) {
  for (const DebugKey& d : debug_keys_) {
    if (!((code != SDL_SCANCODE_UNKNOWN && d.code == code) || (button != SDL_GAMEPAD_BUTTON_INVALID && d.button == button)))
      continue;
    switch (d.hotkey) {
      case ui::Hotkey::SpeedNormal:
        set_speed(1);
        break;
      case ui::Hotkey::SpeedTwice:
        set_speed(2);
        break;
      case ui::Hotkey::SpeedThrice:
        set_speed(3);
        break;
      case ui::Hotkey::PauseFrame:
        stepper_.pause();
        break;
      case ui::Hotkey::StepFrame:
        stepper_.step();
        break;
      case ui::Hotkey::ResumeFrame:
        if (stepper_.paused()) log::info("game", "frame by frame: runs on");
        stepper_.resume();
        break;
      case ui::Hotkey::FrameOverlay:
        overlay_shown_ = !overlay_shown_;
        break;
      case ui::Hotkey::CaptureFrame:
        capture_asked_ = true;
        break;
      default:
        break;
    }
    return true;
  }
  return false;
}

bool GameScreen::hold_if_paused() {
  if (!stepper_.after_frame(frames_run_)) return true;
  log::writef(log::Level::Debug, "game", "frame by frame: held after frame %" PRIu64, frames_run_);
  // Nothing of the game runs: no code, timing, sound or input. The window
  // is redrawn, from the screens as they are, and the hotkeys read.
  for (;;) {
    if (!handle_events()) return false;
    if (menu_open_ && !run_menu()) return false;
    if (settings_stale()) apply_settings(false);
    draw();
    if (capture_asked_) capture_this_frame();
    if (overlay_shown_) draw_overlay();
    SDL_RenderPresent(app_.renderer);
    if (stepper_.held_redrawn()) break;
    if (!vsync_) SDL_Delay(15);
  }
  // The time held is no frame's.
  clock_.restart(SDL_GetTicksNS());
  second_started_ = SDL_GetTicksNS();
  frames_this_second_ = pictures_this_second_ = 0;
  if (frame_log::enabled()) {
    frame_log::State& s = frame_log::state();
    s.since = frame_log::ticks();
    for (std::uint64_t& t : s.spent) t = 0;
    s.switches = 0;
  }
  return true;
}

void GameScreen::draw_overlay() {
  draw_frame_overlay(app_.renderer, frame_overlay_lines(view_.frame, row_names_, row_values_, gpu_.name, stepper_.paused()));
}

void GameScreen::draw_psynergy_wheel() {
  // A script's hold (--psynergy-wheel): opened at the window's middle as it
  // begins, let go when it ends.
  const Options::WheelHold* held = nullptr;
  for (const Options::WheelHold& hold : app_.options.psynergy_wheel)
    if (frames_run_ >= hold.first && frames_run_ <= hold.last) held = &hold;
  if (held != nullptr && !wheel_view_.is_open() && !wheel_scripted_ && wheel_ready_.load() && !menu_open_) {
    int ww = 0, wh = 0;
    SDL_GetWindowSize(app_.window, &ww, &wh);
    wheel_view_.open(ImVec2(static_cast<float>(ww) / 2, static_cast<float>(wh) / 2));
    wheel_open_.store(true);
    wheel_scripted_ = true;
  }
  if (held == nullptr && wheel_scripted_) {
    wheel_scripted_ = false;
    if (wheel_view_.is_open()) {
      if (const std::uint16_t chosen = wheel_view_.chosen(); chosen != 0) wheel_cast_.store(chosen);
      wheel_view_.close();
      wheel_open_.store(false);
    }
  }
  if (!wheel_view_.is_open()) {
    // Let go of: it shrinks away for a moment.
    if (wheel_view_.closing() && !menu_open_) {
      app_.gui.begin_frame();
      wheel_view_.draw_closing();
      app_.gui.end_frame();
    }
    return;
  }
  // Shut when the field is no longer free to act on (a message, a scene, the
  // menu) or the setting is off.
  if (!wheel_ready_.load() || menu_open_) {
    wheel_view_.close();
    wheel_open_.store(false);
    return;
  }
  std::vector<game::WheelPsynergy> list;
  std::array<std::string, 8> members;
  {
    const std::lock_guard<std::mutex> lock(wheel_mutex_);
    list = wheel_list_;
    members = wheel_members_;
  }
  std::vector<std::string> spells;
  if (kernel_text_.size() > game::QuickHeal::kAbilityNames)
    spells.assign(kernel_text_.begin() + static_cast<std::ptrdiff_t>(game::QuickHeal::kAbilityNames), kernel_text_.end());
  int w = 0, h = 0;
  SDL_GetWindowSize(app_.window, &w, &h);
  app_.gui.begin_frame();
  // The mouse from SDL: ImGui is not given the window's events while the game runs.
  float mx = 0, my = 0;
  SDL_GetMouseState(&mx, &my);
  if (held != nullptr) {
    mx = static_cast<float>(held->x);
    my = static_cast<float>(held->y);
  }
  wheel_view_.draw(app_.renderer, app_.gui.plain_font(), list, spells, members, ImVec2(mx, my),
                   static_cast<float>(h));
  app_.gui.end_frame();
}

void GameScreen::draw_hd_text() {
  if (!app_.settings.toggle(key::kHdText)) return;
  hd_text_.prepare();
  if (hd_text_in_menu_) return;  // Drawn in the menu's frame (run_menu).
  app_.gui.begin_frame();
  hd_text_.draw(app_.renderer, screens_);
  app_.gui.end_frame();
}

void GameScreen::draw_speed() {
  draw_psynergy_wheel();
  clip_picture();
  if (overlay_shown_) {
    frame_log::Scope frame_log_scope(frame_log::kFilter);
    draw_overlay();
  }
  // A note at the foot of the window, in the program's own text (umlauts
  // too): the graphics lowered (count_rates()), or the settings set anew at
  // this start (App::settings_note).
  if (note_until_ == 0 && !app_.settings_note.empty()) {
    note_ = std::move(app_.settings_note);
    app_.settings_note.clear();
    note_until_ = SDL_GetTicksNS() + 12'000'000'000ull;
  }
  if (note_until_ != 0 && !menu_open_) {
    if (SDL_GetTicksNS() >= note_until_) {
      note_until_ = 0;
    } else {
      app_.gui.begin_frame();
      const ImGuiViewport* view = ImGui::GetMainViewport();
      // It fades in rising a little, and fades out in its last moment.
      const float left = static_cast<float>(static_cast<std::int64_t>(note_until_ - SDL_GetTicksNS())) / 1e9f;
      const float shown = std::min(menu::appear("note"), std::clamp(left / ui::motion::fade(0.3f), 0.0f, 1.0f));
      const float rise = ui::motion::reduced() ? 0.0f : (1.0f - shown) * 10.0f;
      ImGui::SetNextWindowPos(ImVec2(view->WorkPos.x + view->WorkSize.x * 0.5f, view->WorkPos.y + view->WorkSize.y - 12 + rise),
                              ImGuiCond_Always, ImVec2(0.5f, 1.0f));
      ImGui::SetNextWindowBgAlpha(0.85f);
      ImGui::PushStyleVar(ImGuiStyleVar_Alpha, shown);
      ImGui::SetNextWindowSizeConstraints(ImVec2(0, 0), ImVec2(view->WorkSize.x * 0.9f, FLT_MAX));
      ImGui::Begin("##note", nullptr,
                   ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_AlwaysAutoResize |
                       ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoSavedSettings);
      // Wrapped within the window's own width (the wrap is the window's: set
      // after Begin).
      ImGui::PushTextWrapPos(view->WorkSize.x * 0.8f);
      ImGui::TextUnformatted(note_.c_str());
      ImGui::PopTextWrapPos();
      ImGui::End();
      ImGui::PopStyleVar();
      app_.gui.end_frame();
    }
  }
  draw_slow_hint();
  const unsigned speed = speed_now();
  if (speed > 1 && !overlay_shown_) draw_frame_overlay(app_.renderer, {">> " + std::to_string(speed) + "x"});
  draw_clip(!menu_open_);
}

std::uint64_t GameScreen::game_ns(std::uint64_t frame) const {
  return static_cast<std::uint64_t>(static_cast<double>(frame) * 1e9 *
                                    static_cast<double>(platform::FrameClock::kCyclesPerFrame) /
                                    static_cast<double>(platform::FrameClock::kCyclesPerSecond));
}

void GameScreen::toggle_clip() {
  if (clip_.recording()) {
    (void)clip_.stop(ClipRecorder::End::Asked);
    return;
  }
  ClipRecorder::Start start;
  start.folder = ClipRecorder::folder_of(app_.user_data);
  start.high = app_.settings.choice(key::kClipQuality) == "high";
  start.longest_ns = static_cast<std::uint64_t>(std::max(1, std::atoi(app_.settings.choice(key::kClipLongest).c_str()))) *
                     60000000000ull;
  start.game_clock = app_.options.unthrottled;
  clip_.start(app_.renderer, start, game_ns(view_.frame));
}

// The window's picture as drawn, for the clip; --record's clip started at
// its frame.
void GameScreen::clip_picture() {
  if (!app_.options.record.file.empty() && !record_started_ && view_.frame >= app_.options.record.from) {
    record_started_ = true;
    ClipRecorder::Start start;
    start.file = app_.options.record.file;
    start.high = app_.settings.choice(key::kClipQuality) == "high";
    start.longest_ns = static_cast<std::uint64_t>(app_.options.record.seconds * 1e9);
    start.game_clock = app_.options.unthrottled;
    clip_.start(app_.renderer, start, game_ns(view_.frame));
  }
  const bool was = clip_.recording();
  clip_.picture(app_.renderer, game_ns(view_.frame));
  if (was && !clip_.recording() && record_started_ && !clip_.saved().empty()) record_status_ = Status{};
}

void GameScreen::draw_clip(bool toast) {
  if (!clip_.recording() && !toast) return;
  app_.gui.begin_frame();
  clip_.draw(app_.window, toast, game_ns(view_.frame));
  app_.gui.end_frame();
}

namespace {

// A setting and its value as the settings book names them ("3D resolution:
// 2x").
std::string setting_and_value(const platform::Settings& settings, const std::string& k, const std::string& value) {
  const platform::SettingDef* def = settings.find(k);
  if (def == nullptr) return k + ": " + value;
  std::string shown = value;
  for (const platform::SettingChoice& c : def->choices)
    if (c.value == value) shown = i18n::tr(c.label.c_str());
  return std::string(i18n::tr(def->label.c_str())) + ": " + shown;
}

}  // namespace

void GameScreen::draw_slow_hint() {
  mouse_on_hint_.store(false);
  if (slow_hint_until_ == 0) return;
  const std::uint64_t now = SDL_GetTicksNS();
  // While it asks, it stays.
  if (now >= slow_hint_until_ && !slow_hint_buttons_.asking()) {
    slow_hint_until_ = 0;
    return;
  }
  if (menu_open_) return;
  app_.gui.begin_frame();
  slow_hint_box(false);
  app_.gui.end_frame();
  float mx = 0, my = 0;
  SDL_GetMouseState(&mx, &my);
  const SDL_FPoint at{mx, my};
  mouse_on_hint_.store(SDL_GetMouseFocus() == app_.window && SDL_PointInRectFloat(&at, &slow_hint_box_));
}

void GameScreen::slow_hint_box(bool focused) {
  using Button = ui::recommended::SlowHintButtons::Button;
  const ImGuiViewport* view = ImGui::GetMainViewport();
  const float em = ImGui::GetFontSize();
  ImGui::SetNextWindowPos(ImVec2(view->WorkPos.x + view->WorkSize.x * 0.5f, view->WorkPos.y + 12), ImGuiCond_Always,
                          ImVec2(0.5f, 0.0f));
  ImGui::SetNextWindowBgAlpha(0.9f);
  ImGui::SetNextWindowSizeConstraints(ImVec2(0, 0), ImVec2(std::min(view->WorkSize.x * 0.9f, em * 34), FLT_MAX));
  ImGui::Begin("##slow hint", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_AlwaysAutoResize |
                   ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoSavedSettings);
  ImGui::PushTextWrapPos(std::min(view->WorkSize.x * 0.85f, em * 32));
  const auto rect = [] { return SDL_FRect{ImGui::GetItemRectMin().x, ImGui::GetItemRectMin().y,
                                          ImGui::GetItemRectSize().x, ImGui::GetItemRectSize().y}; };
  // A button; the one with the focus (keys or a controller) lit and framed,
  // as ImGui marks the focus elsewhere.
  const auto button = [&](Button which, const char* label, SDL_FRect& where) {
    const bool lit = focused && slow_hint_buttons_.focused() == which;
    if (lit) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonHovered));
    ImGui::Button(label);
    if (lit) {
      ImGui::PopStyleColor();
      const float pad = std::max(1.0f, em * 0.12f);
      ImGui::GetWindowDrawList()->AddRect(ImVec2(ImGui::GetItemRectMin().x - pad, ImGui::GetItemRectMin().y - pad),
                                          ImVec2(ImGui::GetItemRectMax().x + pad, ImGui::GetItemRectMax().y + pad),
                                          ImGui::GetColorU32(ImGuiCol_NavCursor), ImGui::GetStyle().FrameRounding,
                                          0, std::max(1.0f, em * 0.12f));
    }
    where = rect();
  };
  slow_hint_take_ = slow_hint_yes_ = slow_hint_no_ = slow_hint_close_ = SDL_FRect{};
  if (!slow_hint_buttons_.asking()) {
    ImGui::TextUnformatted(i18n::tr("Your PC cannot quite keep the game at full speed, so the music is stretched."));
    for (const Button b : slow_hint_buttons_.buttons()) {
      if (b != slow_hint_buttons_.buttons().front()) ImGui::SameLine();
      if (b == Button::Take) button(b, i18n::tr("Use lighter settings"), slow_hint_take_);
      else button(b, i18n::tr("Close"), slow_hint_close_);
    }
  } else {
    std::string list;
    for (const ui::Recommendation& r : slow_hint_light_)
      list += (list.empty() ? "" : ", ") + setting_and_value(app_.settings, r.key, r.value);
    ImGui::TextUnformatted(i18n::trf("Change these settings? {0}", {list}).c_str());
    button(Button::Yes, i18n::tr("Yes"), slow_hint_yes_);
    ImGui::SameLine();
    button(Button::No, i18n::tr("No"), slow_hint_no_);
  }
  // How to reach the buttons without the mouse, and, held, how to use them:
  // with a controller used last, its buttons as printed on it
  // (input/pad_glyphs.h), else the keys.
  ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
  if (app_.gui.controller_last()) {
    const input::PadStyle style = app_.gui.pad_style();
    const float line = ImGui::GetTextLineHeight(), h = line * 1.15f;
    const auto glyph_and = [&](const char* pad_button, const char* text, bool first) {
      if (!first) ImGui::SameLine(0.0f, em);
      const input::Glyph glyph = input::pad_glyph(pad_button, style);
      const ImVec2 at = ImGui::GetCursorScreenPos();
      const float w = menu::pad_glyph(ImGui::GetWindowDrawList(), ImVec2(at.x, at.y - (h - line) / 2), h, glyph);
      ImGui::Dummy(ImVec2(w + em * 0.3f, line));
      ImGui::SameLine(0.0f, 0.0f);
      ImGui::TextUnformatted(text);
    };
    if (focused) {
      glyph_and("dpleft", i18n::tr("Choose"), true);
      glyph_and("a", i18n::tr("Confirm"), false);
      glyph_and("b", i18n::tr("Close"), false);
    } else {
      glyph_and("guide", i18n::tr("Choose without the mouse"), true);
    }
  } else {
    ImGui::TextUnformatted(focused ? i18n::tr("Arrows or d-pad: choose. Enter or A: confirm. Escape or B: close.")
                                   : i18n::tr("Escape or the Guide button of a controller: choose without the mouse."));
  }
  ImGui::PopStyleColor();
  slow_hint_box_ = SDL_FRect{ImGui::GetWindowPos().x, ImGui::GetWindowPos().y, ImGui::GetWindowSize().x,
                             ImGui::GetWindowSize().y};
  ImGui::PopTextWrapPos();
  ImGui::End();
}

bool GameScreen::slow_hint_click(float x, float y) {
  if (slow_hint_until_ == 0 || (menu_open_ && menu_page_ != MenuPage::SlowHint)) return false;
  const SDL_FPoint at{x, y};
  if (!SDL_PointInRectFloat(&at, &slow_hint_box_)) return false;
  using Button = ui::recommended::SlowHintButtons::Button;
  const auto on = [&](const SDL_FRect& r) { return r.w > 0 && SDL_PointInRectFloat(&at, &r); };
  if (on(slow_hint_take_)) slow_hint_outcome(slow_hint_buttons_.press(Button::Take));
  else if (on(slow_hint_yes_)) slow_hint_outcome(slow_hint_buttons_.press(Button::Yes));
  else if (on(slow_hint_no_)) slow_hint_outcome(slow_hint_buttons_.press(Button::No));
  else if (on(slow_hint_close_)) slow_hint_outcome(slow_hint_buttons_.press(Button::Close));
  return true;
}

bool GameScreen::slow_hint_key(const SDL_Event& event) {
  using HintKey = ui::recommended::SlowHintButtons::Key;
  std::optional<HintKey> key;
  switch (event.type) {
    case SDL_EVENT_KEY_DOWN:
      switch (event.key.scancode) {
        case SDL_SCANCODE_LEFT: key = HintKey::Left; break;
        case SDL_SCANCODE_RIGHT: key = HintKey::Right; break;
        case SDL_SCANCODE_UP: key = HintKey::Up; break;
        case SDL_SCANCODE_DOWN: key = HintKey::Down; break;
        case SDL_SCANCODE_RETURN:
        case SDL_SCANCODE_KP_ENTER:
        case SDL_SCANCODE_SPACE:
          if (!event.key.repeat) key = HintKey::Confirm;
          break;
        case SDL_SCANCODE_ESCAPE:
        case SDL_SCANCODE_BACKSPACE:
          if (!event.key.repeat) key = HintKey::Back;
          break;
        default: return false;
      }
      break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
      // As the pages of ImGui take a controller: the bottom face button
      // confirms, the right one goes back; the Guide button, which held the
      // hint, lets it go again.
      switch (event.gbutton.button) {
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT: key = HintKey::Left; break;
        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: key = HintKey::Right; break;
        case SDL_GAMEPAD_BUTTON_DPAD_UP: key = HintKey::Up; break;
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN: key = HintKey::Down; break;
        case SDL_GAMEPAD_BUTTON_SOUTH: key = HintKey::Confirm; break;
        case SDL_GAMEPAD_BUTTON_EAST:
        case SDL_GAMEPAD_BUTTON_GUIDE: key = HintKey::Back; break;
        default:
          // The button bound to the menu, as Guide.
          if (!opens_menu(event.gbutton)) return false;
          key = HintKey::Back;
          break;
      }
      break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
      return event.button.button == SDL_BUTTON_LEFT && slow_hint_click(event.button.x, event.button.y);
    default: return false;
  }
  if (key) slow_hint_outcome(slow_hint_buttons_.key(*key));
  return true;
}

void GameScreen::slow_hint_outcome(ui::recommended::SlowHintButtons::Outcome outcome) {
  using Outcome = ui::recommended::SlowHintButtons::Outcome;
  if (outcome == Outcome::None || outcome == Outcome::Asking) return;
  if (outcome == Outcome::Take) take_light_settings();
  else log::info("game", "the hint that the game runs slowly: closed");
  slow_hint_until_ = 0;
  // Held for the keys: the game goes on.
  if (menu_open_ && menu_page_ == MenuPage::SlowHint) menu_open_ = false;
}

void GameScreen::take_light_settings() {
  std::vector<std::string> keys;
  bool after_restart = false;
  for (const ui::Recommendation& r : slow_hint_light_) {
    if (Status status = app_.settings.set(r.key, r.value); !status) {
      log::warning("settings", status.error().message);
      continue;
    }
    log::info("settings", "light settings: " + r.key + " = " + r.value + " (" + r.why + ")");
    keys.push_back(r.key);
    if (const platform::SettingDef* def = app_.settings.find(r.key); def != nullptr && def->after_restart)
      after_restart = true;
  }
  if (keys.empty()) return;
  // Chosen by the player, who said yes: saved, and the game follows them.
  app_.settings_changed(keys);
  note_ = i18n::tr(after_restart ? "Lighter settings taken; the worker threads follow at the next start."
                                 : "Lighter settings taken.");
  note_until_ = SDL_GetTicksNS() + 6'000'000'000ull;
}

void GameScreen::draw_enemy_hp() {
  if (!in_battle_ || !app_.settings.toggle(key::kEnemyHp)) return;
  std::vector<game::BattleEnemy> enemies;
  {
    const std::lock_guard<std::mutex> lock(enemies_mutex_);
    enemies = enemies_;
  }
  if (enemies.empty()) return;
  const gfx::Rect& r = screens_.bottom.w * screens_.bottom.h >= screens_.top.w * screens_.top.h ? screens_.bottom : screens_.top;
  if (r.w <= 0 || r.h <= 0) return;
  SDL_Renderer* renderer = app_.renderer;
  float scale_x = 1, scale_y = 1;
  SDL_GetRenderScale(renderer, &scale_x, &scale_y);
  SDL_BlendMode blend = SDL_BLENDMODE_NONE;
  SDL_GetRenderDrawBlendMode(renderer, &blend);
  // The glyphs (8 by 8) a whole number of times larger with the screen.
  const float k = std::max(1.0f, std::floor(static_cast<float>(r.h) / 384.0f));
  constexpr float kGlyph = SDL_DEBUG_TEXT_FONT_CHARACTER_SIZE, kPad = 3, kLine = kGlyph + 7, kBar = 64;
  std::size_t widest = 0;
  std::vector<std::string> names, numbers;
  for (const game::BattleEnemy& e : enemies) {
    // The debug font has ASCII only.
    std::string name;
    for (std::size_t i = 0; i < e.name.size(); ++i) {
      const unsigned char c = static_cast<unsigned char>(e.name[i]);
      if (c < 0x80) { name += static_cast<char>(c); continue; }
      const std::string_view rest(e.name.data() + i, e.name.size() - i);
      const char* swap = rest.rfind("\xC3\xA4", 0) == 0 ? "ae" : rest.rfind("\xC3\xB6", 0) == 0 ? "oe"
                       : rest.rfind("\xC3\xBC", 0) == 0 ? "ue" : rest.rfind("\xC3\x9F", 0) == 0 ? "ss"
                       : rest.rfind("\xC3\x84", 0) == 0 ? "Ae" : rest.rfind("\xC3\x96", 0) == 0 ? "Oe"
                       : rest.rfind("\xC3\x9C", 0) == 0 ? "Ue" : "?";
      name += swap;
      while (i + 1 < e.name.size() && (static_cast<unsigned char>(e.name[i + 1]) & 0xC0) == 0x80) ++i;
    }
    names.push_back(name);
    numbers.push_back(std::to_string(e.hp) + "/" + std::to_string(e.most_hp));
    widest = std::max(widest, name.size() + 1 + numbers.back().size());
  }
  const float w = kPad * 3 + kGlyph * static_cast<float>(widest) + kBar;
  const float h = kPad * 2 + kLine * static_cast<float>(names.size());
  const float x = (static_cast<float>(r.x + r.w) - 6 * k) / k - w, y = (static_cast<float>(r.y) + static_cast<float>(r.h) * 0.16f) / k;
  SDL_SetRenderScale(renderer, k, k);
  SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
  SDL_SetRenderDrawColor(renderer, 0, 0, 0, 160);
  const SDL_FRect box{x, y, w, h};
  SDL_RenderFillRect(renderer, &box);
  for (std::size_t i = 0; i < names.size(); ++i) {
    const float ly = y + kPad + kLine * static_cast<float>(i);
    const game::BattleEnemy& e = enemies[i];
    const bool down = e.hp <= 0;
    SDL_SetRenderDrawColor(renderer, down ? 140 : 255, down ? 140 : 255, down ? 140 : 255, 255);
    SDL_RenderDebugText(renderer, x + kPad, ly, (names[i] + " " + numbers[i]).c_str());
    const float bx = x + w - kPad - kBar, by = ly + 1, bh = kGlyph - 2;
    const SDL_FRect back{bx, by, kBar, bh};
    SDL_SetRenderDrawColor(renderer, 60, 20, 20, 255);
    SDL_RenderFillRect(renderer, &back);
    const float part = e.most_hp > 0 ? static_cast<float>(std::clamp(e.hp, 0, e.most_hp)) / static_cast<float>(e.most_hp) : 0;
    const SDL_FRect fill{bx, by, std::round(kBar * part), bh};
    if (part > 0.5f) SDL_SetRenderDrawColor(renderer, 70, 200, 90, 255);
    else if (part > 0.25f) SDL_SetRenderDrawColor(renderer, 230, 190, 60, 255);
    else SDL_SetRenderDrawColor(renderer, 220, 60, 50, 255);
    SDL_RenderFillRect(renderer, &fill);
  }
  SDL_SetRenderScale(renderer, scale_x, scale_y);
  SDL_SetRenderDrawBlendMode(renderer, blend);
}

void GameScreen::set_speed(unsigned speed) {
  if (speed == speed_.load()) return;
  speed_.store(speed);
  clock_.set_speed(speed_now());
  log::writef(log::Level::Info, "game", "speed: %ux", speed);
}

void GameScreen::play_sound() {
  const std::vector<float>& mix = mixer_.mix();
  const unsigned speed = speed_now();
  if (speed <= 1) {
    clip_.sound(mix, game_ns(frames_run_));
    audio_.play(mix);
    return;
  }
  std::vector<float> fast;
  fast.reserve(mix.size() / speed + 2);
  for (std::size_t i = 0; i + 1 < mix.size(); i += 2 * speed) {
    fast.push_back(mix[i]);
    fast.push_back(mix[i + 1]);
  }
  clip_.sound(fast, game_ns(frames_run_));
  audio_.play(fast);
}

bool GameScreen::write_window(const std::filesystem::path& file) {
  SDL_Surface* surface = SDL_RenderReadPixels(app_.renderer, nullptr);
  if (surface == nullptr) {
    log::error("window", std::string("cannot read the window back: ") + SDL_GetError());
    return false;
  }
  const bool written = SDL_SaveBMP(surface, utf8(file).c_str());
  if (!written) log::error("window", "cannot write " + utf8(file) + ": " + SDL_GetError());
  SDL_DestroySurface(surface);
  return written;
}

void GameScreen::save_screenshot() {
  screenshot_asked_ = false;
  if (app_.user_data.empty()) {
    log::warning("window", "screenshot: there is no user data folder to write it to");
    return;
  }
  // The window's picture as it is shown, without the notes and the debug
  // overlay drawn after it.
  SDL_Surface* surface = SDL_RenderReadPixels(app_.renderer, nullptr);
  if (surface == nullptr) {
    log::error("window", std::string("cannot read the window back: ") + SDL_GetError());
    return;
  }
  SDL_Surface* rgba = SDL_ConvertSurface(surface, SDL_PIXELFORMAT_RGBA32);
  SDL_DestroySurface(surface);
  if (rgba == nullptr) {
    log::error("window", std::string("cannot convert the window's picture: ") + SDL_GetError());
    return;
  }
  const std::filesystem::path folder = ui::screenshot_folder(app_.user_data);
  std::error_code error;
  std::filesystem::create_directories(folder, error);
  const std::time_t now = std::time(nullptr);
  std::tm local{};
#ifdef _WIN32
  localtime_s(&local, &now);
#else
  localtime_r(&now, &local);
#endif
  std::filesystem::path file;
  for (int number = 1;; ++number) {
    const std::string name = ui::screenshot_file_name(local.tm_year + 1900, local.tm_mon + 1, local.tm_mday, local.tm_hour,
                                                      local.tm_min, local.tm_sec, number);
    file = folder / name;
    if (!std::filesystem::exists(file, error)) break;
  }
  // The pixels as RGBA, opaque: the window's alpha says nothing.
  std::vector<std::uint32_t> pixels(static_cast<std::size_t>(rgba->w) * static_cast<std::size_t>(rgba->h));
  for (int y = 0; y < rgba->h; ++y)
    std::memcpy(&pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(rgba->w)],
                static_cast<const std::uint8_t*>(rgba->pixels) + static_cast<std::size_t>(y) * static_cast<std::size_t>(rgba->pitch),
                static_cast<std::size_t>(rgba->w) * 4);
  for (std::uint32_t& p : pixels) {
    std::uint8_t* bytes = reinterpret_cast<std::uint8_t*>(&p);
    bytes[3] = 0xFF;
  }
  const bool ok = gfx::write_png(file, rgba->w, rgba->h, pixels.data()).ok();
  SDL_DestroySurface(rgba);
  if (!ok) {
    log::error("window", "cannot write the screenshot " + utf8(file));
    return;
  }
  log::info("window", "screenshot written to " + utf8(file));
  // A short note at the window's foot (draw_speed()).
  note_ = i18n::tr("Picture saved");
  note_until_ = SDL_GetTicksNS() + 2'500'000'000ull;
}

void GameScreen::capture_this_frame() {
  capture_asked_ = false;
  captured_this_frame_ = true;
  if (app_.user_data.empty()) {
    log::warning("window", "capture this frame: there is no user data folder to write it to");
    return;
  }
  const std::filesystem::path folder = app_.user_data / "captures";
  std::error_code error;
  std::filesystem::create_directories(folder, error);
  const std::string name = "frame-" + std::to_string(view_.frame);
  if (write_window(folder / (name + ".bmp"))) log::info("window", "this frame was written to " + utf8(folder / (name + ".bmp")));
  // Its frame-log row: there if the game is held after it, else made at
  // the frame's end.
  const std::filesystem::path row = folder / (name + ".csv");
  if (!row_values_.empty() && static_cast<std::uint64_t>(row_values_[0]) == view_.frame) write_capture_row(row);
  else capture_row_pending_ = row;
}

void GameScreen::count_unsaved() {
  if (console_ == nullptr) return;
  const auto& saved = console_->save_memory().statistics();
  const std::uint64_t edits = saved.bytes_written + saved.sectors_erased;
  if (edits != save_edits_) {
    save_edits_ = edits;
    saved_at_frame_ = frames_run_;
  }
  unsaved_frames_.store(frames_run_ - saved_at_frame_);
}

bool GameScreen::leave_anyway(bool to_launcher) {
  if (!app_.settings.toggle(key::kUnsavedWarning)) return true;
  std::uint64_t frames = unsaved_frames_.load();
  if (test_unsaved_quit_ != 0 && view_.frame >= test_unsaved_quit_) frames = std::max(frames, 12 * kUnsavedFrames);
  if (frames < kUnsavedFrames) return true;
  const std::uint64_t minutes = frames / (60 * 60);
  // In the program's own dialog, over the game's picture, which waits.
  const ui::DialogAnswer chosen =
      show_dialog(app_, ui::unsaved_play_dialog(minutes, to_launcher), [this] { draw_behind_dialog(); });
  const bool leave = chosen == ui::DialogAnswer::Leave;
  log::info("game", leave ? "left with unsaved play" : "played on, not to lose unsaved play");
  return leave;
}

void GameScreen::draw_behind_dialog() {
  // The HD text is drawn in ImGui's frames of its own, which would take the
  // dialog's clicks (as in the menu, run_menu).
  hd_text_in_menu_ = true;
  draw();
  hd_text_in_menu_ = false;
}

void GameScreen::write_capture_row(const std::filesystem::path& file) {
  std::ofstream out(file, std::ios::binary);
  for (std::size_t i = 0; i < row_names_.size(); ++i) out << (i == 0 ? "" : ",") << row_names_[i];
  out << "\n";
  char text[32];
  for (std::size_t i = 0; i < row_values_.size(); ++i) {
    std::snprintf(text, sizeof text, "%.6g", row_values_[i]);
    out << (i == 0 ? "" : ",") << text;
  }
  out << "\n";
  if (!out) log::warning("window", "cannot write " + utf8(file));
}

void GameScreen::describe_gpu() {
  // The driver's own description (a Vulkan instance of its own) only where
  // it is used: the report, the overlay, or a table to match.
  const bool ask_driver = perf_ || app_.settings.toggle(key::kFrameOverlay) || !debug::known_gpu_issues().empty();
  gpu_ = app::describe_gpu(app_.gpu, ask_driver);
  if (app_.gpu == nullptr) return;
  const debug::DriverVersion version = debug::decode_driver_version(gpu_.vendor_id, gpu_.driver_id, gpu_.driver_version, gpu_.os);
  char ids[64] = "";
  if (gpu_.vendor_id != 0) std::snprintf(ids, sizeof ids, " (vendor 0x%04x, device 0x%04x)", gpu_.vendor_id, gpu_.device_id);
  log::info("window", "graphics card: " + (gpu_.name.empty() ? std::string("name unknown") : gpu_.name) + ids + ", " +
                          gpu_.backend + ", driver " +
                          (gpu_.driver_name.empty() ? gpu_.sdl_driver_name : gpu_.driver_name) + " " +
                          (gpu_.driver_version != 0 ? version.text() : gpu_.sdl_driver_version) +
                          (gpu_.driver_info.empty() ? gpu_.sdl_driver_info.empty() ? "" : " (" + gpu_.sdl_driver_info + ")"
                                                    : " (" + gpu_.driver_info + ")"));
  gpu_issues_ = debug::match_gpu_issues(gpu_, debug::known_gpu_issues());
  const bool apply = app_.settings.toggle(key::kGpuWorkarounds);
  for (const debug::GpuIssue* issue : gpu_issues_) {
    const std::string text = std::string("known GPU issue: ") + std::string(issue->problem) + "; workaround: " +
                             debug::workaround_names(issue->workarounds) + (apply ? "" : " (switched off on the Debug page)");
    log::warning("window", text);
    if (perf_) perf_->note(0, "known_gpu_issue", text);
  }
}

void GameScreen::write_perf_report() {
  if (!perf_) return;
  using Section = debug::PerfReport::Section;
  std::vector<Section> sections;
  sections.push_back(system_section());
  {
    Section g;
    g.name = "gpu";
    const debug::DriverVersion version = debug::decode_driver_version(gpu_.vendor_id, gpu_.driver_id, gpu_.driver_version, gpu_.os);
    const char* renderer = SDL_GetRendererName(app_.renderer);
    char hex[16];
    std::string summary = gpu_.backend.empty() ? std::string("no SDL GPU device; renderer ") + (renderer ? renderer : "none")
                                               : gpu_.backend + ": " + (gpu_.name.empty() ? "name unknown" : gpu_.name);
    if (!gpu_.device_type.empty()) summary += " (" + gpu_.device_type + ")";
    if (gpu_.driver_version != 0) summary += ", driver " + gpu_.driver_name + " " + version.text();
    else if (!gpu_.sdl_driver_version.empty()) summary += ", driver " + gpu_.sdl_driver_name + " " + gpu_.sdl_driver_version;
    if (gpu_.vram_bytes != 0) summary += ", " + std::to_string(gpu_.vram_bytes >> 20) + " MB";
    g.text("summary", summary);
    g.text("backend", gpu_.backend.empty() ? "none" : gpu_.backend);
    g.text("renderer", renderer != nullptr ? renderer : "none");
    g.text("name", gpu_.name);
    g.text("vendor", debug::vendor_name(gpu_.vendor_id));
    std::snprintf(hex, sizeof hex, "0x%04x", gpu_.vendor_id);
    g.text("vendor_id", hex);
    std::snprintf(hex, sizeof hex, "0x%04x", gpu_.device_id);
    g.text("device_id", hex);
    g.text("device_type", gpu_.device_type.empty() ? "unknown" : gpu_.device_type);
    g.number("driver_id", gpu_.driver_id);
    g.text("driver_name", gpu_.driver_name);
    g.text("driver_info", gpu_.driver_info);
    g.number("driver_version_raw", gpu_.driver_version);
    g.text("driver_version", gpu_.driver_version != 0 ? version.text() : "");
    g.text("driver_version_scheme", gpu_.driver_version != 0 ? version.scheme : "");
    g.text("api_version", gpu_.api_version != 0 ? debug::api_version_text(gpu_.api_version) : "");
    g.number("vram_mb", static_cast<double>(gpu_.vram_bytes >> 20));
    g.text("sdl_driver_name", gpu_.sdl_driver_name);
    g.text("sdl_driver_version", gpu_.sdl_driver_version);
    g.text("sdl_driver_info", gpu_.sdl_driver_info);
    std::string fallbacks;
    for (const std::string& n : app_.start_notes) fallbacks += (fallbacks.empty() ? "" : "; ") + n;
    g.text("start_fallbacks", fallbacks);
    g.text("hardware_3d_problem", hardware_problem_);
    sections.push_back(std::move(g));
  }
  {
    Section k;
    k.name = "known_gpu_issues";
    const bool apply = app_.settings.toggle(key::kGpuWorkarounds);
    k.text("summary", gpu_issues_.empty() ? "no known GPU issue matches"
                                          : std::to_string(gpu_issues_.size()) + " known GPU issue(s) match; workarounds " +
                                                (apply ? debug::workaround_names(workarounds_) : "switched off"));
    k.number("matched", static_cast<double>(gpu_issues_.size()));
    k.flag("workarounds_on", apply);
    k.text("workarounds_applied", debug::workaround_names(workarounds_));
    for (std::size_t i = 0; i < gpu_issues_.size(); ++i)
      k.text("issue_" + std::to_string(i + 1), std::string(gpu_issues_[i]->problem) + " -> " +
                                                   debug::workaround_names(gpu_issues_[i]->workarounds));
    sections.push_back(std::move(k));
  }
  {
    const platform::Settings& st = app_.settings;
    Section t;
    t.name = "settings";
    // As the last frame had them: the console may be gone by now.
    const bool hardware = hardware_.is_open() && !hardware_failed_ && ui::hardware_3d(st);
    const debug::PerfFrame last = perf_->frames() != 0 ? perf_->all().back() : debug::PerfFrame{};
    const auto path_2d = [&](int i) { return (i == 0 ? last.top_2d_gpu : last.bottom_2d_gpu) ? "gpu" : "processor"; };
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(app_.window, &w, &h);
    const char* filter = filter_name(filter_);
    // Automatic: "auto 356" (DS pixels across), else the aspect's name.
    const std::string aspect_name =
        wide_fills_ ? "auto " + std::to_string(static_cast<int>(aspect_.ds_width())) : std::string(aspect_.name());
    char summary[512];
    std::snprintf(summary, sizeof summary,
                  "scale %lld, 3D %dx (%s), widescreen %s (HUD %s), 3D by %s, 2D top %s / bottom %s, filter %s, "
                  "textures %s, window %d x %d%s, vsync %s",
                  st.number(key::kScale), hardware ? scale_3d() : 1, st.choice(key::k3DResolution).c_str(),
                  aspect_name.c_str(), st.choice(key::kWidescreenHud).c_str(), hardware ? "gpu" : "processor", path_2d(0),
                  path_2d(1), filter, st.choice(key::kTextures).c_str(), w, h,
                  fullscreen_applied_ ? " full screen" : "", vsync_mode_.c_str());
    t.text("summary", summary);
    t.number("scale", static_cast<double>(st.number(key::kScale)));
    t.text("resolution_3d_setting", st.choice(key::k3DResolution));
    t.number("resolution_3d", hardware ? scale_3d() : 1);
    t.flag("widescreen", wide_);
    t.text("widescreen_aspect", aspect_name);
    t.text("widescreen_hud", st.choice(key::kWidescreenHud));
    t.text("renderer_3d", hardware ? "gpu" : "processor");
    t.text("renderer_2d_top", path_2d(0));
    t.text("renderer_2d_bottom", path_2d(1));
    t.text("filter", filter);
    t.text("textures", st.choice(key::kTextures));
    t.text("anti_aliasing", st.choice(key::kAntiAliasing));
    t.number("msaa_samples", hardware ? hardware_.msaa_samples() : 1);
    t.text("arrangement", st.choice(key::kArrangement));
    t.number("window_width", w);
    t.number("window_height", h);
    t.flag("fullscreen", fullscreen_applied_);
    t.flag("vsync", vsync_);
    t.text("present_mode", vsync_mode_);
    t.flag("unthrottled", app_.options.unthrottled);
    t.flag("frame_log_sync", frame_log::state().sync);
    t.text("code", !app_.native_code ? "interpreted" : app_.translated_build ? "translated" : "built game");
    sections.push_back(std::move(t));
  }
  const std::string text = perf_->json(sections, frame_log::state().sync, vsync_);
  std::ofstream out(perf_path_, std::ios::binary);
  out << text;
  if (out) {
    log::info("frames", "the performance report was written to " + utf8(perf_path_));
    std::printf("The performance report was written to %s\n", utf8(perf_path_).c_str());
  } else {
    log::warning("frames", "cannot write the performance report to " + utf8(perf_path_));
  }
  perf_.reset();
}

}  // namespace bd::app
