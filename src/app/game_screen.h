// The game: both DS screens in the window, a frame at a time, at the
// console's rate. The keyboard and any number of game controllers press the
// DS's buttons; the left mouse button on the touch screen is the stylus.
//
// The game's step and the pictures are kept apart (platform/frame_clock.h).
// In a new game, Start skips the long story at the start, up to the title
// (game/opening_skip.h), unless switched off in Settings, Quality of life.
// On the field, a controller's left stick walks at any angle and pace
// (game/stick_walk.h), unless switched off in Settings, Controls; elsewhere
// it is the d-pad. The mouse wheel opens the game's own menu on the field
// and turns its pages (game/menu_wheel.h).
// Escape, or a controller's guide button, pauses the game and opens the
// menu: continue, the settings book, back to the launcher, quit. Settings
// changed there take effect at once. Keys of the window itself: F11 or
// Alt+Enter, full screen; Tab, the screens one above the other or side by
// side; F12, whole-number scaling or filling the window. These change the
// settings too, so they are kept.
#pragma once

#include <algorithm>
#include <atomic>
#include <filesystem>
#include <random>
#include <SDL3/SDL.h>

#include <array>
#include <cstdint>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "app/psynergy_wheel_view.h"
#include "app/hd_text.h"
#include "app/app.h"
#include "app/audio_out.h"
#include "audio/mixer.h"
#include "audio/music_replacer.h"
#include "app/build_tools.h"
#include "app/frame_packet.h"
#include "app/character_layer.h"
#include "app/clip_recorder.h"
#include "app/side_menu.h"
#include "app/texture_pack.h"
#include "app/frame_pipe.h"
#include "debug/asset_dump.h"
#include "debug/frame_log_file.h"
#include "debug/frame_stepper.h"
#include "debug/gpu_info.h"
#include "debug/perf_report.h"
#include "game/battle_enemies.h"
#include "game/djinn_count.h"
#include "game/djinn_places.h"
#include "game/treasure.h"
#include "game/heap_extension.h"
#include "game/texture_slot_extension.h"
#include "game/encounter_rate.h"
#include "game/fought_enemies.h"
#include "game/practice_battle.h"
#include "game/menu_click.h"
#include "game/menu_wheel.h"
#include "game/quick_heal.h"
#include "game/quick_heal_slot.h"
#include "game/psynergy_wheel.h"
#include "game/opening_skip.h"
#include "game/party_follow.h"
#include "game/release.h"
#include "game/stick_walk.h"
#include "app/hardware_3d.h"
#include "app/settings_book.h"
#include "ui/recommended_settings.h"
#include "ui/game_settings.h"
#include "gfx/screen_layout.h"
#include "nds/console.h"
#include "nds/title_logo.h"
#include "platform/frame_clock.h"

namespace bd::app {

enum class GameEnd {
  Running,     // Not ended.
  Quit,        // The window was closed, or Quit chosen.
  ToLauncher,  // Back to the launcher was chosen.
};

class GameScreen {
 public:
  // `can_go_back`: the launcher is there to go back to.
  GameScreen(App& app, nds::Console& console, bool can_go_back);
  // The pieces of the side column's menu, from the player's ROM.
  void set_menu_assets(const rom::Rom& rom);
  GameScreen(const GameScreen&) = delete;
  GameScreen& operator=(const GameScreen&) = delete;
  ~GameScreen();

  bool open(std::string& error);
  // After the console is reset: the one started anew, in place of the one
  // before (which may then go). detach() lets go of it.
  void attach(nds::Console& console);
  void detach();
  // The game's last picture again, without presenting it: behind a dialog
  // (app/message_dialog.h) shown over the game.
  void draw_behind_dialog();
  // At each frame (Console::on_frame): the screens shown, the input read,
  // time kept. False when the run is to end; end() says why.
  bool frame();
  GameEnd end() const { return end_; }
  // The frame log's row for the frame just run (Console::on_frame), when
  // the log is on (debug/frame_log.h).
  void log_frame();
  // After the frame's row (Console::on_frame): while the frame stepper
  // holds the game (debug/frame_stepper.h), the window is redrawn and the
  // hotkeys read, and nothing of the game runs. False if the run is to end.
  bool hold_if_paused();
  bool captured() const { return captured_; }
  // --record: whether its video was saved (an error if not, or not yet).
  const Status& record_status() const { return record_status_; }

  // Worker threads (docs/DEVELOPMENT.md, "The thread model"). Pipelined:
  // the game runs on a thread of its own (main.cpp), which calls
  // emulation_frame() at each frame's end instead of frame(), log_frame()
  // and hold_if_paused(); the main thread meanwhile draws and shows the
  // frames it hands over in run_pipelined(), which returns when the game
  // ends (the window closed, the menu's Quit or Back, or the emulation
  // ended: emulation_ended()). Else frame() does both, on one thread.
  bool pipelined() const { return pipelined_; }
  bool emulation_frame();
  void emulation_ended() { pipe_->end(); }
  // Before the emulation thread starts (each start of the game).
  void begin_pipelined();
  void run_pipelined();
  // Replacement music (Settings, Sound): the sequences of the ROM's sound
  // archive, and the music pack. Kept across resets.
  void set_music(std::unique_ptr<audio::MusicReplacer> music);

 private:
  struct Key {
    SDL_Scancode code;
    std::uint32_t bit;
  };
  struct PadButton {
    SDL_GamepadButton button;
    std::uint32_t bit;
  };
  // SlowHint: the hint that the game runs slowly, held for the keys and a
  // controller (choose_slow_hint()).
  enum class MenuPage { Main, Settings, Djinn, Treasure, Practice, SlowHint };

  void apply_settings(bool first);
  bool handle_events();
  bool handle_window_key(const SDL_KeyboardEvent& key);
  // The touch screen alone, or back to the arrangement before (a hotkey).
  void switch_bottom_screen_only();
  void add_gamepad(SDL_JoystickID id);
  void remove_gamepad(SDL_JoystickID id);
  // The player's input: what the window and the controllers hold now
  // (sampled on the main thread), then the frame's input made of it and
  // the script's, given to the console (on the thread the game runs on).
  struct LiveInput {
    std::uint32_t held = 0;
    int stick_x = 0, stick_y = 0;
    bool touching = false;
    gfx::Point at;
  };
  // What the emulation thread uses of the settings and the window, made on
  // the main thread (publish_config()), so that it reads neither.
  struct EmulationConfig {
    bool fine_positions = false, modern_effects = false, between = false;
    int hud_shift = 0;
    bool hud_elements = true;  // The HUD's elements move too (else only a frame around the picture).
    bool analog_walking = false, skip_opening = false;
    int party_follow = 0;  // Companions behind the leader (game/party_follow.h).
    unsigned battle_speed = 1;  // Battles this many times as fast (Settings, Quality of life).
    double walk_speed = 1;      // Walking on the field this many times as fast (the same).
    game::EncounterRate::Rate encounter_rate = game::EncounterRate::Rate::Normal;  // Random battles (the same).
    bool enemy_hp = false;  // The enemies' HP bars in battle (the same).
    bool quick_heal = true;  // R and the slot heal the party (game/quick_heal.h).
    bool psynergy_wheel = true;  // The right mouse button's wheel (game/psynergy_wheel.h).
    bool hd_text = true;  // The bubbles' text drawn again (app/hd_text.h).
    bool more_memory = true;
    bool more_texture_memory = true;  // A fourth texture slot (game/texture_slot_extension.h).
    int polygon_room = 4;  // Times the DS's polygons in a 3D picture (nds::GeometryEngine::set_room).  // The game's heap given the extra memory (game/heap_extension.h).
    bool hud_touch = false;  // The widescreen HUD's moves apply to the touch screen.
  };
  LiveInput sample_input(const nds::HudPlan& plan);
  void apply_input(const LiveInput& live, const EmulationConfig& config);
  EmulationConfig emulation_config() const;
  void read_input();
  void publish_config();
  bool present_frame(bool capture_now, bool capture_last, bool rate_on);
  void wait_for_swapchain();
  void show_packet(FramePacket& packet, bool unthrottled);
  void finish_row(FramePacket& packet);
  struct Row {
    std::uint64_t frame = 0;
    const std::uint64_t* spent = nullptr;
    std::uint64_t switches = 0;
    const frame_log::Counts* counts = nullptr;
    std::uint64_t instructions = 0, interpreted = 0;
    std::uint32_t main_control = 0;
    double main_thread_us = 0, emulation_thread_us = 0;
    bool late = false;
  };
  void write_row(const Row& row);
  // Both screens, as the frame last run left them; but for the bottom one
  // with `bottom_later` (draw_between() draws it).
  void upload_screens(bool bottom_later = false);
  // Frame rate (Settings, Graphics): what the bottom screen shows between
  // two of the game's pictures (nds::Display::scene_between()).
  struct Between {
    const nds::HardwareScene* scene = nullptr;  // Null: the game's.
    std::uint64_t capture = 0;                   // A capture made between the game's (Hardware3D::capture_between), or 0.
    unsigned direction = 0;                      // The master brightness, by time.
    float amount = 0;
  };
  // Screen i, by the graphics hardware where it can (with `between`, if
  // given), else uploaded.
  void draw_screen(int i, const Between* between);
  // The bottom screen `at` DS frames after the frame last run began. False
  // where nothing changed since the last picture (`first`: drawn always).
  bool draw_between(double at, bool first);
  // The graphics hardware's capture of the frame just run, if it made one.
  void keep_capture();
  // --check-2d: the 2D picture the graphics hardware drew of screen `i`
  // against the processor's.
  void check_2d(int i, bool with_marks);
  // The scale of the graphics hardware's 3D for the screens as laid out.
  int scale_3d() const;
  // The settings that make a frame cost most, as they are now, for the log.
  std::string heavy_settings() const;
  // The processor draws the 3D pictures from the next frame on.
  void give_up_hardware(const char* why);
  // Silver Dawn, Automatic widescreen: the aspect that fills the window as
  // it is now (gfx::fill_side).
  nds::WideAspect fill_aspect() const;
  // The settings changed since they were applied, or the window did where
  // the widescreen follows it.
  bool settings_stale() const;
  // Screen i's picture `source` (the console's or the graphics hardware's),
  // enlarged without smoothing to `factor` times the DS screen's size, made
  // again when the factor changes or the screens do; nothing if it cannot be.
  // `source` (made at `made_at` times the DS's resolution) enlarged `factor`
  // / `made_at` times, for screen `i`.
  SDL_Texture* enlarged(int i, SDL_Texture* source, int made_at, int factor);
  // Beside a picture of the DS's size on the wide touch screen (`screen`,
  // the picture at `at`, from `from` of `picture`): the rim light
  // (gfx::rim_light), from the picture made small (blurred).
  void draw_rim(SDL_Texture* picture, const SDL_FRect& from, const gfx::Rect& screen, const SDL_FRect& at);
  // The screen the main engine shows (0 the top, 1 the touch screen): the
  // one that is wide with widescreen on.
  int main_screen() const;
  // Once for each frame of the game, whether it is shown or not (a frame
  // run but left unshown, or a packet passed over for a newer one, still
  // counts): whether the title is shown (nds::TitleCheck) and its logo.
  // Again for the same frame, nothing.
  void update_title();
  // The title's logo over the touch screen (Settings, Display: Title logo
  // on the touch screen), where nds::place_title_logo() puts it.
  void draw_title_logo();
  void draw();
  void capture(bool last);
  // Writes the window's picture as a BMP file; false (logged) if it cannot.
  bool write_window(const std::filesystem::path& file);
  // The debug hotkeys (launcher, Debug page), when bound and on: true if
  // `code` or `button` was one.
  bool debug_hotkey(SDL_Scancode code, SDL_GamepadButton button);
  // The frame overlay (launcher, Debug page), over the window's corner:
  // never into the game's screens.
  void draw_overlay();
  // SideColumn: the party, below the top screen (Silver Dawn).
  void draw_panel();
  // Screen effect (Settings, Display): over each screen, the dark lines of
  // a tube's picture, or the grid between an LCD's pixels; only where a DS
  // pixel is two window pixels or more.
  enum class ScreenEffect { None, Scanlines, Grid };
  ScreenEffect screen_effect_ = ScreenEffect::None;
  std::vector<SDL_FRect> effect_rects_;
  void draw_screen_effect(const gfx::Rect& r);
  // Enemy HP bars (Settings, Quality of life): the enemies' records, read on
  // the thread that runs the game, drawn in a battle on the battle screen.
  std::mutex enemies_mutex_;
  std::vector<game::BattleEnemy> enemies_;
  void draw_enemy_hp();
  // The Djinn found (game/djinn_count.h), read on the thread that runs the
  // game, shown in the in-game menu: bits 0-63 and 64-82; none to show while
  // djinn_known_ is false.
  std::atomic<std::uint64_t> djinn_low_{0};
  std::atomic<std::uint32_t> djinn_high_{0};
  std::atomic<bool> djinn_known_{false};
  // The field has been reached since the title was left: before (the
  // title, the list of saves), the side column shows no party, as the game
  // holds none yet. Set on the emulation thread, cleared while the title
  // is shown.
  std::atomic<bool> field_seen_{false};
  std::atomic<bool> field_or_battle_{true};  // The game shows the field or a battle now (draw()).
  // From the ROM, in the game's language: the kernel text (the Djinn's names
  // and the Djinn guide's words about them).
  std::vector<std::string> kernel_text_;
  game::DjinnCount::Found djinn_found() const;
  void draw_djinn_page();
  void leave_tracker();
  // The treasure tracker: the ROM's chests, and which of their flags are
  // set (written by the game thread, read by the menu).
  std::vector<game::Chest> chests_;
  std::vector<std::string> place_names_;  // The game's place names (msg_scenename), in its language.
  std::array<std::atomic<std::uint32_t>, game::Treasure::kCount / 32> treasure_words_{};
  std::atomic<bool> treasure_known_{false};
  bool heap_complained_ = false;
  game::Treasure::Opened treasure_opened() const;
  int treasure_found() const;
  void draw_treasure_page();
  static constexpr int kFirstItemName = 181;  // In the kernel text: item n is kFirstItemName + n.
  SDL_FRect treasure_plate_{};  // And its treasure line.
  SDL_FRect djinn_plate_{};  // Where the side column's Djinn line is in the window.
  MenuPage menu_first_page_ = MenuPage::Main;  // The page the menu opens on, once.
  bool menu_page_alone_ = false;  // The menu was opened on its page: Back closes it.
  bool menu_shot_ = false;        // --menu-page: the menu was opened for its pictures,
  std::vector<std::string> menu_shots_;  // these pages',
  std::size_t menu_shot_index_ = 0;      // this one shown now,
  int menu_shot_frames_ = 0;             // and drawn so many times.
  void start_menu_shot();
  void write_menu_shot();
  // A picture of a Djinn of each element (Venus, Mercury, Mars, Jupiter),
  // from the game's Djinn guide in the ROM, and its shape in white (for a
  // Djinn still to find, drawn in one colour).
  std::array<SDL_Texture*, 4> djinn_pictures_{};
  std::array<SDL_Texture*, 4> djinn_shapes_{};
  // What the trackers' pages show: the Djinn page's element and chosen
  // Djinn (its bit; -1 for none yet), whether the hint to where a Djinn
  // still to find is was asked for; the treasure page's chosen place, and
  // whether it is still to be chosen (when the page opens).
  int djinn_element_ = 0;
  int djinn_chosen_ = -1;
  bool djinn_hint_ = false;
  int treasure_place_ = -1;
  bool treasure_place_chosen_ = false;

 public:
  void set_kernel_text(std::vector<std::string> text) { kernel_text_ = std::move(text); }
  void set_chests(std::vector<game::Chest> chests) { chests_ = std::move(chests); }
  // Where the enemies this save has fought are kept (next to the save).
  void set_fought_file(std::filesystem::path file) { fought_.open(std::move(file)); }
  void set_practice_file(std::filesystem::path file) { practice_.set_file(std::move(file)); }
  void set_place_names(std::vector<std::string> names) { place_names_ = std::move(names); }
  // The map folder of each area (game/treasure.h's area_maps), for the
  // places the party does not walk behind the leader in.
  void set_area_folders(const std::vector<std::string>& folders) { party_follow_.set_area_folders(folders); }
  // The texture pack beside a ROM (<ROM>.textures), added to the player's.
  void add_rom_textures(const std::filesystem::path& rom);

 private:
  // Capture this frame: the picture shown now, and its frame-log row (now,
  // or once log_frame() has it).
  void capture_this_frame();
  // The Screenshot hotkey: the picture shown now, as a PNG in the user data folder.
  void save_screenshot();
  void write_capture_row(const std::filesystem::path& file);
  // The performance report's file, at the end (debug/perf_report.h).
  void write_perf_report();
  // The graphics card and the known issues it matches: logged, kept for the
  // report, and their workarounds applied unless switched off.
  void describe_gpu();
  // Writes the last 3D scene, as made, to --dump-3d's file.
  void dump_3d();
  void count_rates(bool new_frame, bool shown);
  // The pause menu, until it is closed. False if the run is to end.
  bool run_menu();
  void draw_menu();

  App& app_;
  // The frame drawn: the console's own (Worker threads Off), or a packet.
  FrameView view_;
  bool pipelined_ = false;
  static constexpr std::size_t kPipeDepth = 8;
  static constexpr unsigned kGpuPicturesAhead = 2;  // Pictures handed to the GPU, at most, before the main thread waits.
  unsigned held_ = 0;  // How many hold the emulation (hold_emulation()).
  void hold_emulation();
  void release_emulation();
  std::unique_ptr<FramePipe<FramePacket>> pipe_;
  FramePacket* shown_packet_ = nullptr;  // The newest packet drawn, kept while pictures between are made of it.
  // The pictures between, made on the main thread from a packet.
  nds::PolygonRenderer between_renderer_;
  // Smoothed backgrounds' larger pictures, made on a thread of their own and
  // shared by the renderers (nds/backdrop_smoothing.h).
  std::shared_ptr<nds::backdrop::BackdropSmoother> backdrop_smoother_ = std::make_shared<nds::backdrop::BackdropSmoother>();
  // Silver Dawn, SideColumn: a second camera on the bottom screen's 3D,
  // shown in the panel (nds::Display::scene_from_view).
  bool side_camera_ = false;
  bool scenes_recorded_ = false;
  nds::PolygonRenderer side_renderer_;
  nds::HardwareScene side_scene_;
  std::vector<std::uint32_t> side_pixels_, side_sides_;
  SDL_Texture* side_shown_ = nullptr;
  void draw_side_camera();
  // The player's own figures in place of the game's (Silver Dawn).
  const nds::HardwareScene* with_figures(const nds::HardwareScene* scene, float amount,
                                         const nds::GeometryEngine::Matrix* view = nullptr);
  nds::GeometryEngine::Matrix turned_view_{};
  CharacterLayer figures_;
  std::shared_ptr<const nds::FigurePack> figure_pack_;  // Beside the ROM (add_rom_textures).
  nds::HardwareScene figure_scene_;
  // Silver Dawn: the player's texture pack (app/texture_pack.h).
  TexturePack texture_pack_;
  void use_texture_pack();
  void connect_texture_pack();
  // The panel's menu, of the game's own pieces (app/side_menu.h).
  SideMenu side_menu_;
  std::vector<std::uint8_t> side_menu_pixels_;
  SDL_Texture* side_menu_texture_ = nullptr;
  // The bottom screen's newest scene seen through `change`; null when there
  // is none (no 3D on it now, no recording). `wide`: whether it is.
  const nds::HardwareScene* turned_scene(const nds::Display::ViewChange& change, nds::PolygonRenderer& renderer,
                                         nds::HardwareScene& into, bool* wide);
  // Silver Dawn: the field's camera turned by the player (right mouse
  // button, wheel; Home puts it back).
  nds::Display::ViewChange camera_;
  bool camera_turned() const { return camera_.tilt != 0 || camera_.turn != 0 || camera_.back != 0; }
  nds::PolygonRenderer camera_renderer_;
  nds::HardwareScene camera_scene_;
  nds::HardwareScene between_scene_;
  nds::GeometryEngine::Frame between_hud_frame_;
  nds::Display::BetweenStats between_stats_;
  // Handed from the main thread to the emulation thread.
  std::mutex live_mutex_;
  LiveInput live_;
  EmulationConfig config_;
  platform::FrameClock emulation_clock_;  // The emulation thread's pace.
  std::uint64_t emulation_drops_ = 0;
  // Pipelined: the nanoseconds the emulation thread worked (from its wake
  // to the packet handed over) and waited for room in the pipe (the main
  // thread behind), summed; read each second by count_rates() for the log,
  // so that a slow game tells which thread holds it back.
  std::atomic<std::uint64_t> emulation_busy_ns_{0};
  std::atomic<std::uint64_t> emulation_full_ns_{0};
  std::uint64_t emulation_woke_ns_ = 0;  // The emulation thread's own.
  std::uint64_t busy_seen_ns_ = 0, full_seen_ns_ = 0;
  bool late_ = false;  // Off: the frame last run finished after the next was due.
  std::uint64_t late_drops_seen_ = 0;
  nds::Console* console_;  // Null once detached.
  const bool can_go_back_;
  gfx::LayoutOptions layout_;
  gfx::ScreenLayout screens_;
  SDL_Texture* top_ = nullptr;
  SDL_Texture* bottom_ = nullptr;
  gfx::ScreenFilter filter_ = gfx::ScreenFilter::SharpSmoothEdges;
  std::array<SDL_Texture*, 2> enlarged_{};  // Render targets: top, bottom.
  std::array<int, 2> enlarged_factor_{};
  std::array<int, 2> enlarged_width_{};
  std::array<bool, 2> enlarged_stale_{true, true};
  bool enlarging_failed_ = false;
  // The rim light's blur: the picture at 256 by 192, then each half the
  // size of the last, down to 8 by 6 (render targets); nothing made yet or
  // it cannot be (then the sides stay black).
  std::array<SDL_Texture*, 6> rim_chain_{};
  // Each screen's graphics hardware picture has nothing at its sides (it is
  // drawn as the DS's screen, with the rim light beside it).
  std::array<bool, 2> narrow_{};
  std::array<bool, 2> flat_{};  // No 3D on the screen (no scene, no capture): 2D only, as a menu.
  // The touch screen counted as 2D only for the layout (draw()), and for how
  // many pictures it has been otherwise.
  bool bottom_2d_ = false;
  int bottom_2d_frames_ = 0;
  bool rim_failed_ = false;
  int largest_texture_ = 4096;
  // The 3D scenes by the graphics hardware (Settings, Graphics): tried once
  // when first asked for; the main engine's screen as it made it, for the
  // frame last shown, or null when the frame was drawn here.
  Hardware3D hardware_;
  bool hardware_tried_ = false, hardware_failed_ = false;
  bool wide_ = false;  // Widescreen, with the graphics hardware (Hardware3D::set_wide).
  nds::WideAspect aspect_ = nds::kNotWide;  // Its aspect (16:9 or 16:10); kNotWide when off.
  bool wide_hud_ = false;  // And its HUD at the wide screen's edges (nds::WideHud).
  // Silver Dawn: Automatic widescreen, aspect_ as wide as the window lets
  // the touch screen be (fill_aspect), with the graphics hardware.
  bool wide_fills_ = false;
  // The title (nds/title_logo.h): the frame last looked at; the check; the
  // logo last put together from a scene (found_logo_, kept to tell when it
  // is the same) and the one shown, found in the top screen's scene, the first
  // line of the touch screen's own text, and the logo as a texture, with
  // the master brightness it was made with.
  bool title_logo_ = true;  // The setting.
  std::uint64_t title_frame_ = 0;
  nds::TitleCheck title_check_;
  bool title_shown_ = false;
  nds::TitleLogo found_logo_, logo_;
  int text_top_ = nds::TitleLogo::kHeight;
  SDL_Texture* logo_texture_ = nullptr;
  bool logo_stale_ = false;
  std::uint16_t logo_brightness_ = 0;
  std::uint64_t checked_2d_ = 0, differed_2d_ = 0;  // --check-2d: pictures checked, and those that differ.
  std::string hardware_problem_;  // Why the graphics hardware cannot draw, when it is asked for.
  // The screens as the graphics hardware drew them (top, bottom), where it
  // did, and the last capture it made.
  std::array<SDL_Texture*, 2> shown_3d_{};
  std::uint64_t capture_kept_ = 0;
  // Frame rate (Settings, Graphics): pictures a second for the bottom
  // screen's 3D, 0 for Original; the slot of time of the last picture
  // drawn, and when, by the clock or (unthrottled) a clock of the frames
  // run; what an extra picture costs (a running average), not to delay the
  // next step; whether the bottom screen shows one between the game's.
  int frame_rate_ = 0;
  int picture_in_frame_ = 0;  // The pictures drawn of the frame last run so far.
  std::uint64_t picture_slot_ = ~std::uint64_t{0}, picture_ns_ = 0;
  double between_cost_ns_ = 0;
  bool between_shown_ = false;
  // Where the game falls behind real time with the pictures between, they
  // are left out until this frame: kRatePause frames, doubled each time
  // again (at most 32 times), and the doubling forgotten after
  // kRateSettled frames on time.
  static constexpr std::uint64_t kRatePause = 120, kRateSettled = 600;
  std::uint64_t rate_paused_until_ = 0, rate_drops_seen_ = 0;
  unsigned rate_backoff_ = 0;
  // The game's last capture, to make again between its captures.
  struct Chain {
    std::uint64_t number = 0, before = 0, frame = 0, period = 1, made_ns = 0;
    nds::CaptureRecipe recipe;
    std::vector<std::uint32_t> source, sides;
  };
  Chain chain_;
  // The game's sound (Settings, Sound), mixed a frame at a time, with the
  // replacement music beside it.
  void connect_sound();
  void update_music();
  // The asset dump (launcher, Debug, Dump assets; debug/asset_dump.h), made
  // when first asked for; its hooks into the console, set as it asks.
  void connect_dump();
  std::unique_ptr<debug::AssetDump> dump_;
  audio::Mixer mixer_;
  std::unique_ptr<audio::MusicReplacer> music_;
  bool replace_music_ = false;
  AudioOut audio_;
  std::vector<SDL_Gamepad*> gamepads_;
  std::vector<Key> keys_;
  std::vector<PadButton> pad_buttons_;
  std::set<std::string> unknown_controls_;  // Reported in the log already.
  SDL_Scancode bottom_only_key_ = SDL_SCANCODE_UNKNOWN;
  SDL_GamepadButton bottom_only_button_ = SDL_GAMEPAD_BUTTON_INVALID;
  // The window's other hotkeys (Settings, Controls): full screen, the top
  // screen's picture, scaling; by default F11, F10, F12 on keys only.
  struct WindowKey {
    ui::Hotkey hotkey;
    SDL_Scancode key;
    SDL_GamepadButton button;
  };
  std::vector<WindowKey> window_keys_;
  // Does what a window hotkey does.
  void window_hotkey(ui::Hotkey hotkey);
  // Whether a controller's button opens (and closes) Silver Dawn's menu:
  // Guide, or the one bound to it (ui::opens_menu).
  bool opens_menu(const SDL_GamepadButtonEvent& button) const;
  void log_window_sizes(const char* when);
  void check_fullscreen();
  std::array<std::uint8_t, gfx::kScreenWidth * gfx::kScreenHeight * 4> pixels_{};
  bool touching_ = false;
  gfx::Point touch_at_;
  platform::FrameClock clock_;
  bool vsync_ = false;
  std::uint64_t settings_seen_ = 0;
  long long scale_applied_ = 0;
  bool fullscreen_applied_ = false;
  // Full screen checked this many frames after it was set (check_fullscreen()).
  static constexpr std::uint64_t kFullscreenCheckFrames = 30;
  std::uint64_t fullscreen_check_at_ = 0;  // The frame to check it at; 0: none due.
  bool fullscreen_redone_ = false;
  bool resize_logged_ = false;
  std::string title_;
  std::uint64_t frames_run_ = 0, frames_this_second_ = 0, pictures_this_second_ = 0, second_started_ = 0;
  std::uint64_t rates_logged_ = 0, drops_logged_ = 0, drops_logged_at_ = 0;
  // A computer too slow for the graphics as they are (count_rates()); the
  // note at the foot of the window, and until when it is shown (SDL's
  // ticks, ns; 0 for none).
  ui::recommended::StepDown step_down_;
  ui::recommended::SlowHint slow_hint_;
  static constexpr std::uint64_t kSlowHintSeconds = 20;  // How long it is shown, unless it asks.
  std::uint64_t slow_hint_until_ = 0;  // SDL's ticks, ns; 0: not shown.
  // Its buttons, and the one with the focus while the keys or a controller
  // choose (the menu's page MenuPage::SlowHint).
  ui::recommended::SlowHintButtons slow_hint_buttons_;
  bool slow_hint_forced_ = false;      // Shown for a test (SD_SLOW_HINT).
  std::vector<ui::Recommendation> slow_hint_light_;
  // Where the box and its buttons were drawn last (window coordinates).
  SDL_FRect slow_hint_box_{}, slow_hint_take_{}, slow_hint_yes_{}, slow_hint_no_{}, slow_hint_close_{};
  // The mouse is over the box: not the stylus (sample_input()).
  std::atomic<bool> mouse_on_hint_{false};
  std::string note_;
  std::uint64_t note_until_ = 0;
  // Seconds in a row the game ran below kSlowFrames a second, and whether
  // that was told (count_rates()).
  static constexpr double kSlowFrames = 57;
  static constexpr int kSlowSeconds = 5;
  int slow_seconds_ = 0;
  // For tests (SD_MENU_AT): the frames to open the menu at, the next, and
  // the menu's pictures left before it closes by itself.
  std::vector<std::uint64_t> menu_at_;
  std::size_t menu_at_next_ = 0;
  int scripted_menu_pictures_ = 0;
  // For tests (SD_MENU_CLICK=X,Y): a click of the left button at this point
  // of the window, sent as the window's own events while the menu opened by
  // SD_MENU_AT shows.
  bool menu_click_ = false;
  float menu_click_x_ = 0, menu_click_y_ = 0;
  void send_menu_click();
  bool slow_told_ = false;
  bool captured_ = false;
  bool menu_open_ = false;
  MenuPage menu_page_ = MenuPage::Main;
  SettingsBook book_;
  // The menu is drawn in the launcher's look (app/menu_widgets.h).
  menu::Look menu_look_;
  GameEnd end_ = GameEnd::Running;
  // Start skips the story at the start of a new game, up to the title
  // (Settings, Quality of life).
  game::OpeningSkip opening_skip_;
  // The mouse wheel's notches, from the window's events (main thread) to
  // the game's buttons (the emulation thread), and the part of a notch a
  // touchpad has turned so far.
  game::MenuWheel menu_wheel_;
  std::atomic<int> wheel_turns_{0};
  std::atomic<bool> wheel_pressed_{false};  // The middle button, for MenuWheel's close.
  float wheel_rest_ = 0;
  // A click in the game's menu or a battle as A or B (MenuWheel::clicks()):
  // whether the menu or a battle is shown (emulation thread, for the main
  // one), the button a click stands for (main thread, for the emulation
  // one), and what the left button is: the stylus, a click waiting to be
  // let go (A) or moved (a drag) (game/menu_click.h; main thread).
  std::atomic<bool> menu_shown_{false};
  std::atomic<bool> confirms_beside_{false};  // MenuWheel::confirms_beside().
  std::atomic<std::uint32_t> click_button_{0};
  game::MenuClick left_click_;
  bool targets_logged_ = false;  // For the log (emulation thread).
  int ring_frames_ = 0;  // A battle's target ring was seen this many frames ago, counted down (emulation thread).
  std::uint32_t scene_table_ = 0;  // The game's scene's, for the log (emulation thread).
  // The game's elements on the touch screen while the menu or a battle is
  // shown (emulation thread, for the main one), and the widescreen HUD's
  // moves the mouse was last placed through (main thread).
  std::mutex elements_mutex_;
  std::vector<game::MenuElements::Element> elements_;
  std::vector<gfx::TouchMove> mouse_moves_;
  // For tests (SD_CLICKS, as send_scripted_clicks() reads it): the mouse
  // moved, pressed and let go by a script, as the window's events; while one
  // runs, the mouse is where the script puts it.
  struct ScriptedClick {
    int button = 1;  // 1 left, 3 right (SDL's numbers).
    std::uint64_t frame = 0;
    float x = 0, y = 0, to_x = 0, to_y = 0;  // A drag goes to to_x, to_y.
    bool drag = false;
  };
  std::vector<ScriptedClick> scripted_clicks_;
  std::size_t scripted_click_next_ = 0;
  bool scripted_click_down_ = false;
  float scripted_click_x_ = 512, scripted_click_y_ = 384;
  struct ScriptedMouse {
    bool on = false, left = false;
    float x = 0, y = 0;
  } scripted_mouse_;
  void send_scripted_clicks();
  // The quick heal (game/quick_heal.h): whether R was held in the last
  // frame (emulation thread).
  bool r_was_held_ = false;
  bool slot_touched_ = false;  // A touch began on the slot (and is kept from the game).
  game::QuickHealSlot heal_slot_;
  bool slot_on_ = false, slot_usable_ = false, slot_cure_ = false;  // For the slot as each picture begins (emulation thread).
  bool hd_text_on_ = false;  // The setting, for HdText::frame as each picture begins (emulation thread).
  // The player's own R shortcut, kept while R is Cure; how long R has been Cure.
  std::uint16_t player_r_ = 0;
  bool have_player_r_ = false;
  int cure_frames_ = 0;
  bool cure_icon_read_ = false, cure_icon_kept_ = false;
  std::filesystem::path cure_icon_file() const;
  void keep_cure_icon(game::GuestMemory& video);
  // Where the slot is on the DS's touch screen (x0, y0, x1, y1, 16 bits
  // each; 0 while not shown), for the mouse's hand over it (main thread).
  std::atomic<std::uint64_t> slot_box_{0};
  bool over_slot_ = false;
  SDL_Cursor* hand_cursor_ = nullptr;
  void quick_heal(game::GuestMemory& memory, bool field);
  static constexpr std::uint32_t kQuickHealButton = 1u << 8;  // R, as a bit of the DS's button register.
  std::minstd_rand heal_random_{std::random_device{}()};  // The heals' random part.
  // The Psynergy wheel (game/psynergy_wheel.h, app/psynergy_wheel_view.h):
  // whether the player is free to act on the field (emulation thread, for
  // the right button's press), the Psynergy listed (refreshed while the
  // wheel is open), and the one to cast (main thread to emulation thread).
  game::PsynergyWheel psynergy_wheel_;
  PsynergyWheelView wheel_view_;
  std::atomic<bool> wheel_ready_{false}, wheel_open_{false};
  bool wheel_scripted_ = false;  // Opened by a script's hold (--psynergy-wheel).
  std::atomic<std::uint16_t> wheel_cast_{0};
  // Why it may not open now (game::PsynergyWheel::waits(); nullptr where it
  // may), for the log: as it changes (emulation thread), and when the right
  // button is pressed then (main thread, at most every kWheelWaitsEvery ms).
  std::atomic<const char*> wheel_waits_{nullptr};
  std::atomic<bool> wheel_battle_{false};
  const char* wheel_waits_logged_ = "";
  std::uint64_t wheel_waits_told_ = 0;
  static constexpr std::uint64_t kWheelWaitsEvery = 10000;
  std::mutex wheel_mutex_;
  std::vector<game::WheelPsynergy> wheel_list_;
  std::size_t wheel_logged_ = static_cast<std::size_t>(-1);  // The list's size last logged.
  std::array<std::string, 8> wheel_members_;
  void draw_psynergy_wheel();
  // HD text (app/hd_text.h): found on the emulation thread, drawn on the main one.
  HdText hd_text_;
  void draw_hd_text();
  // In the menu's loop (run_menu): the HD text drawn in the menu's ImGui
  // frame, not in one of its own.
  bool hd_text_in_menu_ = false;
  game::EncounterRate encounter_rate_;
  // The enemies this save has fought (for the training ground's own battles).
  game::FoughtEnemies fought_;
  // Practice battles at the training ground: the keeper asks (set by the
  // game's thread; the menu opens on the practice page), and what is chosen
  // there (the page's own copy while it is open).
  game::PracticeBattle practice_;
  std::atomic<bool> practice_wanted_{false};
  game::PracticeSetup practice_choice_;
  bool practice_choice_loaded_ = false;
  void draw_practice_page();
  // The menu's first page.
  void draw_main_menu(ImGuiWindowFlags flags);
  bool was_skipping_ = false;
  game::StickWalk stick_walk_;
  // The party behind the leader (game/party_follow.h; Settings, Quality of
  // life), run by the machine around the field's frame.
  game::PartyFollow party_follow_;
  // The field's per-frame call (game/party_follow.h's hook): the party's
  // walk, and the quick heal's sound.
  struct FieldHook : runtime::Machine::CallHook {
    explicit FieldHook(GameScreen& s) : screen(s) {}
    void before(runtime::Machine& machine) override;
    void after(runtime::Machine& machine) override;
    GameScreen& screen;
  };
  FieldHook field_hook_{*this};
  bool heal_sound_wanted_ = false;  // Emulation thread.
  void connect_party_follow();
  // The hook at the field's function of `release` (none for another).
  void connect_field_hook(game::Release release);
  game::Release hooked_release_ = game::Release::Other;  // Emulation thread.
  game::StickWalk::Mode stick_mode_ = game::StickWalk::Mode::Idle;
  // The frame log, when it is on (debug/frame_log.h).
  std::unique_ptr<frame_log::File> frame_log_;
  std::uint64_t log_executed_ = 0, log_interpreted_ = 0;
  // The frame log's row of the last frame: names and values, whether or not
  // the file is written (the overlay, the capture and the report use it).
  std::vector<std::string> row_names_;
  std::vector<double> row_values_;
  bool captured_this_frame_ = false;
  // Debug (launcher, Debug page; debug/frame_stepper.h).
  frame_log::FrameStepper stepper_;
  bool pause_step_ = false, overlay_allowed_ = false, overlay_shown_ = false, capture_hotkey_ = false;
  bool capture_asked_ = false, screenshot_asked_ = false, screenshot_tested_ = false;
  int clip_presses_tested_ = 0;  // SD_CLIP_AT's presses done.
  std::filesystem::path capture_row_pending_;  // Written by log_frame() once the row is there.
  struct DebugKey {
    ui::Hotkey hotkey;
    SDL_Scancode code;
    SDL_GamepadButton button;
  };
  std::vector<DebugKey> debug_keys_;
  // Fast forward (keys 1, 2, 3): how many times as fast as the console the
  // game runs, until another speed is chosen. Read by the emulation thread.
  std::atomic<unsigned> speed_{1};
  // In a battle (its music played, the field not back yet), with Battle
  // speed on: battles run this fast, or at speed_ if that is faster.
  std::atomic<unsigned> battle_boost_{1};
  bool in_battle_ = false;
  // For tests (SD_TEST_ENCOUNTER): the frame from which a battle is brought
  // at the next step where battles are (0: none), and whether that was logged.
  std::uint64_t test_encounter_at_ = 0;
  bool test_encounter_noted_ = false;
  bool battle_coming_ = false;  // A battle theme began; the field is not gone yet.
  std::array<std::uint32_t, audio::MusicReplacer::kPlayers> battle_begun_{};  // Sequences prepared, per player.
  bool battle_music_ = false;  // A battle theme played at the last frame's end.
  unsigned battle_speed_ = 1;  // The setting, as the emulation thread has it.
  void watch_battle();         // At each frame's end, on the emulation thread.
  unsigned speed_now() const { return std::max(speed_.load(), battle_boost_.load()); }
  void set_speed(unsigned speed);
  // The hint that the computer cannot keep the game at full speed
  // (ui::recommended::SlowHint): a box at the window's top with a button
  // that offers the light settings, then asks before it changes them.
  // Drawn by draw_speed(); slow_hint_click() takes a click of the left
  // button at a point of the window (true: it was on the box).
  // Escape or a controller's Guide button while it shows: the game is held
  // and its buttons take the keys and the controller (the arrows or the
  // d-pad, Enter or A, Escape or B), as a page of the menu
  // (MenuPage::SlowHint); slow_hint_key() takes them there. The page's box
  // is drawn by slow_hint_box(), the field's as well, with the focus shown
  // when `focused`.
  void draw_slow_hint();
  void slow_hint_box(bool focused);
  bool slow_hint_click(float x, float y);
  bool slow_hint_key(const SDL_Event& event);
  void slow_hint_outcome(ui::recommended::SlowHintButtons::Outcome outcome);
  void take_light_settings();
  // After the window's picture is drawn: the Psynergy wheel, the video
  // clip's picture, the debug overlay, the notes, ">> 2x" in the corner
  // while faster, and the clip's red dot and toast.
  void draw_speed();
  // Video clips (app/clip_recorder.h): the Record a video hotkey, the
  // picture of the window as drawn (taken before Silver Dawn's notes over
  // it), and the game's time for a clip that runs by it (--unthrottled).
  ClipRecorder clip_;
  bool record_started_ = false;  // --record: its clip was started.
  Status record_status_ = Error{ErrorCode::NotFound, "no video was recorded"};
  void toggle_clip();
  void clip_picture();
  void draw_clip(bool toast);
  std::uint64_t game_ns(std::uint64_t frame) const;
  // Unsaved play (Settings, Quality of life): the frames run since the game
  // last wrote its save (the chip's writes and erases), counted on the
  // thread that runs the game; a quit or a way back to the launcher after
  // kUnsavedFrames of them asks first.
  static constexpr std::uint64_t kUnsavedFrames = 2 * 60 * 60;
  std::uint64_t save_edits_ = 0, saved_at_frame_ = 0;
  std::atomic<std::uint64_t> unsaved_frames_{0};
  void count_unsaved();
  // For tests (SD_UNSAVED_QUIT): the frame at which the window is closed as
  // if the game had not been saved for a while (0: never), and whether it was.
  std::uint64_t test_unsaved_quit_ = 0;
  bool test_unsaved_quit_sent_ = false;
  // Quit (2) or Back to the launcher (1) clicked in the menu, asked once its
  // frame has ended; 0 for none.
  int leave_asked_ = 0;
  bool leave_anyway(bool to_launcher);  // On the main thread; false: play on.
  // A frame's sound played: at a higher speed, every speed-th sample of it,
  // so that its queue does not grow (it sounds higher).
  void play_sound();
  // The performance report, when asked for, and where it goes.
  std::unique_ptr<debug::PerfReport> perf_;
  std::filesystem::path perf_path_;
  // The graphics card, the known issues it matches, and the workarounds
  // applied (debug/gpu_info.h).
  debug::GpuDescription gpu_;
  std::vector<const debug::GpuIssue*> gpu_issues_;
  std::uint32_t workarounds_ = 0;
  double ticks_per_us_ = 1;      // The frame log's clock, when it runs without its file.
  std::string vsync_mode_ = "off";
};

}  // namespace bd::app
