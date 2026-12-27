// The recommended settings (ui/recommended_settings.h): what they choose for
// a display and a graphics device, and that they never change what the
// player chose, and are taken once.
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "gfx/screen_layout.h"
#include "platform/settings.h"
#include "test.h"
#include "ui/game_settings.h"
#include "ui/recommended_settings.h"

namespace {

using bd::platform::Settings;
using bd::ui::Machine;
namespace key = bd::ui::key;
namespace recommended = bd::ui::recommended;

Machine machine(int w, int h, std::string type = "discrete", int msaa = 8, unsigned long long vram_mb = 8192) {
  Machine m;
  m.display_width = w;
  m.display_height = h;
  m.graphics_hardware = true;
  m.most_msaa = msaa;
  m.device_type = std::move(type);
  m.vram_bytes = vram_mb << 20;
  return m;
}

std::string taken(const Machine& m, std::string_view k) {
  Settings s(bd::ui::game_setting_definitions());
  recommended::apply_at_start(s, m);
  return s.value(k);
}

}  // namespace

TEST(recommended_widescreen_and_arrangement_follow_the_display) {
  // A wide display: the top screen in a column beside the touch screen,
  // widescreen Automatic (as wide as the window lets it be).
  CHECK(taken(machine(1920, 1080), key::kArrangement) == "side_column");
  CHECK(taken(machine(1920, 1080), key::kWidescreen) == "auto");
  CHECK(taken(machine(5120, 1440), key::kWidescreen) == "auto");
  CHECK(taken(machine(2560, 1080), key::kWidescreenHud) == "wide");
  // 4:3 and 5:4: the touch screen large, the top screen small.
  CHECK(taken(machine(1600, 1200), key::kArrangement) == "main_screen");
  CHECK(taken(machine(1280, 1024), key::kArrangement) == "main_screen");
  // The window: whole times the DS's size that fit the display with room
  // to spare (side column, 4:3: 358 by 192 at 1x).
  CHECK(taken(machine(1920, 1080), key::kScale) == "4");
  CHECK(taken(machine(3840, 2160), key::kScale) == "8");
  CHECK(taken(machine(1920, 1080), key::kScaling) == "fill");
  // No display known: the defaults.
  CHECK(taken(machine(0, 0), key::kArrangement) == "side_column" && taken(machine(0, 0), key::kScale) == "2");
}

TEST(recommended_anti_aliasing_follows_the_graphics_device) {
  CHECK(taken(machine(1920, 1080), key::kAntiAliasing) == "msaa4");
  // At most what the device takes.
  CHECK(taken(machine(1920, 1080, "discrete", 2), key::kAntiAliasing) == "msaa2");
  CHECK(taken(machine(1920, 1080, "discrete", 1), key::kAntiAliasing) == "off");
  // Less where it costs more: integrated, little memory of its own, or a
  // program on the processor.
  CHECK(taken(machine(1920, 1080, "integrated"), key::kAntiAliasing) == "msaa2");
  CHECK(taken(machine(1920, 1080, "discrete", 8, 1024), key::kAntiAliasing) == "msaa2");
  CHECK(taken(machine(1920, 1080, "cpu"), key::kAntiAliasing) == "off");
  // The frame rate as smooth as the display with vsync, not on a program.
  // The frame rate: Screen with vsync on a real graphics device, where it
  // is switched on (kScreenFrameRateByDefault); else Original.
  CHECK(taken(machine(1920, 1080), key::kFrameRate) == (bd::ui::kScreenFrameRateByDefault ? "screen" : "original"));
  CHECK(taken(machine(1920, 1080, "cpu"), key::kFrameRate) == "original");
  Settings no_vsync(bd::ui::game_setting_definitions());
  CHECK(no_vsync.set(key::kVsync, "off").ok());
  recommended::apply_at_start(no_vsync, machine(1920, 1080));
  CHECK(no_vsync.value(key::kFrameRate) == "original");
  // The 3D drawn by the processor: nothing for the graphics hardware (the
  // defaults stay).
  Settings processor(bd::ui::game_setting_definitions());
  CHECK(processor.set(key::k3DDrawing, "processor").ok());
  recommended::apply_at_start(processor, machine(2560, 1080));
  CHECK(processor.is_default(key::kAntiAliasing) && processor.is_default(key::kWidescreen));
  // The screen filter stays as it is (to be chosen yet).
  CHECK(processor.is_default(key::kScreenFilter));
}

TEST(recommended_settings_never_change_what_the_player_chose) {
  Settings s(bd::ui::game_setting_definitions());
  CHECK(s.set(key::kArrangement, "stacked").ok());
  CHECK(s.set(key::kAntiAliasing, "msaa8").ok());
  CHECK(s.set(key::kScreenFilter, "sharp").ok());
  // A setting at an earlier version's default was not chosen: it takes the
  // recommendation.
  CHECK(s.set(key::kScale, "2").ok());
  CHECK(s.set_for_run(key::kWidescreen, "16:10").ok());  // The command line, for this run.
  CHECK(recommended::due(s));
  recommended::apply_at_start(s, machine(2560, 1080));
  // The side column once for everybody (kFullScreenColumnVersion), else
  // the player's own settings as they were.
  CHECK(s.value(key::kArrangement) == "side_column" && s.value(key::kAntiAliasing) == "msaa8" &&
        s.value(key::kScreenFilter) == "sharp");
  CHECK(s.value(key::kWidescreen) == "16:10" && s.overridden(key::kWidescreen));
  CHECK(s.value(key::kScale) != "2");
  Settings old(bd::ui::game_setting_definitions());
  CHECK(old.set(key::kScreenFilter, "sharp_smooth_edges").ok());  // The default up to now.
  recommended::apply_at_start(old, machine(1920, 1080));
  CHECK(old.value(key::kScreenFilter) == "sharp_smooth_edges");
}

TEST(recommended_settings_are_taken_once) {
  Settings s(bd::ui::game_setting_definitions());
  CHECK(recommended::due(s));
  CHECK(!recommended::apply_at_start(s, machine(1920, 1080)).empty());
  CHECK(!recommended::due(s) && s.number(key::kRecommended) == recommended::kVersion);
  // Kept in the file: due no more after the next start.
  Settings again(bd::ui::game_setting_definitions());
  CHECK(again.from_text(s.to_text()).empty());
  CHECK(!recommended::due(again));
  // The player sets a fixed widescreen afterwards: it stays so.
  CHECK(again.set(key::kWidescreen, "16:9").ok());
  CHECK(!recommended::due(again) && again.value(key::kWidescreen) == "16:9");
}

TEST(recommended_button_sets_the_picture_and_graphics_anew) {
  Settings s(bd::ui::game_setting_definitions());
  CHECK(s.set(key::kArrangement, "stacked").ok() && s.set(key::kEdgeMarking, "pixel").ok());
  CHECK(s.set(key::kFullscreen, "on").ok() && s.set(key::kVolume, "40").ok());
  recommended::apply_all(s, machine(2560, 1080));
  // Picture and Graphics: the recommendations, else the defaults.
  CHECK(s.value(key::kArrangement) == "side_column" && s.value(key::kWidescreen) == "auto");
  CHECK(s.is_default(key::kEdgeMarking));
  // Full screen and the other chapters as they were.
  CHECK(s.toggle(key::kFullscreen) && s.number(key::kVolume) == 40);
}

TEST(layout_keeps_the_top_screen_off_a_touch_screen_that_is_2d_only) {
  bd::gfx::LayoutOptions o;
  o.arrangement = bd::gfx::Arrangement::MainScreen;
  o.scaling = bd::gfx::Scaling::Fit;
  const auto overlaps = [](const bd::gfx::ScreenLayout& l) {
    const bd::gfx::Rect &a = l.top, &b = l.bottom;
    return a.w > 0 && a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
  };
  // Over the touch screen's top edge, as before, while it shows the 3D.
  CHECK(overlaps(bd::gfx::lay_out(1024, 768, o)) && bd::gfx::lay_out(1024, 768, o).top_over_bottom);
  // 2D only, a 4:3 window: no room beside it, so one above the other.
  o.bottom_2d = true;
  const bd::gfx::ScreenLayout square = bd::gfx::lay_out(1024, 768, o);
  CHECK(!overlaps(square) && !square.top_over_bottom && square.top.w > 0);
  CHECK(square.top.y + square.top.h <= square.bottom.y + 0.001);
  // A wide window: beside it, at the side asked for.
  const bd::gfx::ScreenLayout wide = bd::gfx::lay_out(1920, 1080, o);
  CHECK(!overlaps(wide) && !wide.top_over_bottom && wide.top.w > 0 && wide.top.x + wide.top.w <= wide.bottom.x);
  o.top_overlay_at = 1;
  const bd::gfx::ScreenLayout right = bd::gfx::lay_out(1920, 1080, o);
  CHECK(!overlaps(right) && right.top.x >= right.bottom.x + right.bottom.w);
  // The touch screen keeps its size there.
  CHECK(wide.bottom.h == bd::gfx::lay_out(1920, 1080, bd::gfx::LayoutOptions{o.arrangement, o.scaling}).bottom.h);
}

TEST(step_down_lowers_the_graphics_the_program_set_on_a_slow_computer) {
  Settings s(bd::ui::game_setting_definitions());
  recommended::apply_at_start(s, machine(1920, 1080));
  CHECK(s.value(key::kAntiAliasing) == "msaa4");
  // The frame rate above the game's, as the program set it (kept in the
  // list of its own).
  CHECK(s.set(key::kFrameRate, "screen").ok());
  CHECK(s.set(key::kSetByProgram, s.value(key::kSetByProgram) + ",graphics.frame_rate").ok());
  recommended::StepDown down;
  // Fast enough: nothing; slow for fewer seconds than it takes: nothing.
  for (int i = 0; i < 20; ++i) CHECK(down.second(s, 59.8, 5).empty());
  for (int i = 0; i < recommended::StepDown::kSlowSeconds - 1; ++i) CHECK(down.second(s, 40, 5).empty());
  // A second that does not count (loading) starts the count again.
  down.skip();
  for (int i = 0; i < recommended::StepDown::kSlowSeconds - 1; ++i) CHECK(down.second(s, 40, 5).empty());
  // Slow on: first the extras.
  CHECK(down.second(s, 40, 5).size() == 2);
  CHECK(s.value(key::kAntiAliasing) == "off" && s.value(key::kFrameRate) == "original");
  CHECK(s.value(key::k3DResolution) == "auto");
  // Then, after the settling seconds, the resolution: to 3x from 5x, then 2x,
  // and no further, as long as each step makes the game faster.
  double fps = 40;
  const auto slow_until_changed = [&](int scale) {
    for (int i = 0; i < 100; ++i)
      if (!down.second(s, fps, scale).empty()) return true;
    return false;
  };
  CHECK(slow_until_changed(5) && s.value(key::k3DResolution) == "3");
  fps = 45;
  CHECK(slow_until_changed(3) && s.value(key::k3DResolution) == "2");
  fps = 50;
  CHECK(!slow_until_changed(2) && s.value(key::k3DResolution) == "2");
  // The program set them: kept in the file as its own.
  CHECK(recommended::programs(s, key::k3DResolution) && recommended::programs(s, key::kAntiAliasing));
}

TEST(step_down_takes_back_a_lower_resolution_that_did_not_help) {
  // A computer slow for another reason (the processor): the game as slow
  // with less 3D resolution.
  Settings s(bd::ui::game_setting_definitions());
  recommended::apply_at_start(s, machine(1920, 1080));
  CHECK(s.set(key::kAntiAliasing, "off").ok() && s.set(key::kFrameRate, "original").ok());
  recommended::StepDown down;
  std::vector<bd::ui::Recommendation> steps;
  for (int i = 0; i < 200; ++i)
    for (const bd::ui::Recommendation& r : down.second(s, 55, 5)) steps.push_back(r);
  // Lowered to 3x, judged, taken back to To fit the window; then left alone.
  CHECK(steps.size() == 2 && steps[0].value == "3" && steps[1].value == "auto");
  CHECK(s.value(key::k3DResolution) == "auto");
}

TEST(a_resolution_the_program_lowered_fits_the_window_again_once) {
  // A file of version 3: the 3D resolution lowered by the program (2x), the
  // anti-aliasing too; another file with 2x the player chose.
  Settings s(bd::ui::game_setting_definitions());
  recommended::apply_at_start(s, machine(1920, 1080));
  CHECK(s.set(key::kRecommended, "3").ok() && s.set(key::k3DResolution, "2").ok() &&
        s.set(key::kAntiAliasing, "off").ok());
  CHECK(s.set(key::kSetByProgram, s.value(key::kSetByProgram) + ",graphics.resolution_3d").ok());
  CHECK(recommended::due(s));
  const std::vector<bd::ui::Recommendation> changed = recommended::apply_at_start(s, machine(1920, 1080));
  CHECK(s.value(key::k3DResolution) == "auto");
  CHECK(changed.size() == 1);
  // What StepDown lowered besides stays lowered; and only once.
  CHECK(s.value(key::kAntiAliasing) == "off");
  CHECK(!recommended::due(s));
  Settings chosen(bd::ui::game_setting_definitions());
  recommended::apply_at_start(chosen, machine(1920, 1080));
  CHECK(chosen.set(key::kRecommended, "3").ok() && chosen.set(key::k3DResolution, "2").ok());
  recommended::chosen_by_player(chosen, {std::string(key::k3DResolution)});
  recommended::apply_at_start(chosen, machine(1920, 1080));
  CHECK(chosen.value(key::k3DResolution) == "2");
}

TEST(full_screen_that_does_not_cover_the_display_is_wrong) {
  using bd::gfx::fullscreen_wrong;
  CHECK(!fullscreen_wrong(1920, 1080, 1920, 1080, 2400, 1350, 2400, 1350));
  CHECK(!fullscreen_wrong(1919, 1080, 1920, 1080, 0, 0, 0, 0));
  // The launcher's size, left as it was; drawn at an old size.
  CHECK(fullscreen_wrong(1024, 768, 1920, 1080, 1024, 768, 1024, 768));
  CHECK(fullscreen_wrong(1920, 1080, 1920, 1080, 1920, 1080, 1024, 768));
  // Nothing known: right.
  CHECK(!fullscreen_wrong(0, 0, 1920, 1080, 0, 0, 0, 0));
}

TEST(step_down_never_changes_what_the_player_chose) {
  Settings s(bd::ui::game_setting_definitions());
  recommended::apply_at_start(s, machine(1920, 1080));
  // The player sets MSAA and the resolution himself (the settings book).
  CHECK(s.set(key::kAntiAliasing, "msaa8").ok() && s.set(key::k3DResolution, "6").ok());
  recommended::chosen_by_player(s, {std::string(key::kAntiAliasing), std::string(key::k3DResolution)});
  CHECK(!recommended::programs(s, key::kAntiAliasing) && !recommended::programs(s, key::k3DResolution));
  CHECK(s.set(key::kFrameRate, "120").ok());
  recommended::StepDown down;
  for (int i = 0; i < 200; ++i) down.second(s, 30, 6);
  CHECK(s.value(key::kAntiAliasing) == "msaa8" && s.value(key::k3DResolution) == "6");
  // A frame rate not at its default and not in the program's list is the
  // player's: it stays.
  CHECK(s.value(key::kFrameRate) == "120");
  // Set for this run on the command line: never.
  Settings run(bd::ui::game_setting_definitions());
  CHECK(run.set_for_run(key::k3DResolution, "auto").ok());
  recommended::StepDown again;
  for (int i = 0; i < 200; ++i) again.second(run, 30, 6);
  CHECK(run.value(key::k3DResolution) == "auto");
}

TEST(new_defaults_replace_the_old_ones_once) {
  // A file of an earlier version: every value written, the old defaults
  // among them.
  Settings s(bd::ui::game_setting_definitions());
  for (const auto& [k, v] : std::vector<std::pair<std::string_view, const char*>>{
           {key::kScreenFilter, "sharp_smooth_edges"}, {key::kArrangement, "main_screen"}, {key::kScaling, "whole"},
           {key::kFrameRate, "original"}, {key::kAntiAliasing, "off"}, {key::kWidescreen, "off"}})
    CHECK(s.set(k, v).ok());
  const std::vector<bd::ui::Recommendation> changed = recommended::apply_at_start(s, machine(1920, 1080));
  CHECK(s.value(key::kScreenFilter) == "sharp_smooth_edges" && s.value(key::kArrangement) == "side_column");
  CHECK(s.value(key::kScaling) == "fill" &&
        s.value(key::kFrameRate) == (bd::ui::kScreenFrameRateByDefault ? "screen" : "original"));
  CHECK(s.value(key::kAntiAliasing) == "msaa4" && s.value(key::kWidescreen) == "auto");
  CHECK(changed.size() >= 5);
  // Each kept as set by the program, so that a slow computer may lower it.
  for (const bd::ui::Recommendation& r : changed)
    CHECK(s.value(key::kSetByProgram).find(r.key) != std::string::npos);
  CHECK(s.value(key::kSetByProgram).find(std::string(key::kArrangement)) != std::string::npos);
  // What the player chose stays: but a fixed widescreen where the touch
  // screen is the large one becomes Automatic, once.
  Settings chosen(bd::ui::game_setting_definitions());
  CHECK(chosen.set(key::kArrangement, "side_column").ok() && chosen.set(key::kWidescreen, "21:9").ok());
  CHECK(chosen.set(key::kAntiAliasing, "msaa8").ok() && chosen.set(key::kScreenFilter, "sharp").ok());
  recommended::apply_at_start(chosen, machine(1920, 1080));
  CHECK(chosen.value(key::kWidescreen) == "auto");
  CHECK(chosen.value(key::kAntiAliasing) == "msaa8" && chosen.value(key::kScreenFilter) == "sharp");
  Settings stacked(bd::ui::game_setting_definitions());
  CHECK(stacked.set(key::kArrangement, "stacked").ok() && stacked.set(key::kWidescreen, "16:10").ok());
  recommended::apply_at_start(stacked, machine(1920, 1080));
  // The side column once for everybody on a wide display
  // (kFullScreenColumnVersion); the widescreen chosen stays.
  CHECK(stacked.value(key::kArrangement) == "side_column" && stacked.value(key::kWidescreen) == "16:10");
  // A 4:3 display: the old arrangement is what suits it.
  Settings square(bd::ui::game_setting_definitions());
  CHECK(square.set(key::kArrangement, "main_screen").ok());
  recommended::apply_at_start(square, machine(1600, 1200));
  CHECK(square.value(key::kArrangement) == "main_screen");
}

TEST(full_screen_and_the_side_column_once_for_everybody) {
  Settings s(bd::ui::game_setting_definitions());
  CHECK(s.set(key::kFullscreen, "off").ok() && s.set(key::kArrangement, "stacked").ok());
  CHECK(s.set(key::kRecommended, "2").ok());
  CHECK(recommended::due(s));
  recommended::apply_at_start(s, machine(1920, 1080));
  CHECK(s.toggle(key::kFullscreen) && s.value(key::kArrangement) == "side_column");
  // Chosen again by the player afterwards: kept at the next start.
  CHECK(s.set(key::kFullscreen, "off").ok() && s.set(key::kArrangement, "stacked").ok());
  CHECK(!recommended::due(s));
  // The command line for this run is not overridden.
  Settings t(bd::ui::game_setting_definitions());
  CHECK(t.set(key::kRecommended, "2").ok() && t.set_for_run(key::kFullscreen, "off").ok());
  recommended::apply_at_start(t, machine(1920, 1080));
  CHECK(!t.toggle(key::kFullscreen) && t.value(key::kArrangement) == "side_column");
  // A 4:3 display: full screen, but the arrangement that suits it.
  Settings square(bd::ui::game_setting_definitions());
  CHECK(square.set(key::kRecommended, "2").ok() && square.set(key::kFullscreen, "off").ok());
  recommended::apply_at_start(square, machine(1600, 1200));
  CHECK(square.toggle(key::kFullscreen) && square.value(key::kArrangement) == "main_screen");
}

TEST(handhelds_are_known_by_their_product_names) {
  using bd::ui::handheld_name;
  CHECK(handheld_name("Jupiter\n", "Valve") == "Steam Deck");
  CHECK(handheld_name("Galileo", "Valve") == "Steam Deck");
  CHECK(handheld_name("ROG Ally RC71L_RC71L", "ASUSTeK COMPUTER INC.") == "ROG Ally");
  CHECK(handheld_name("ROG Ally X RC72LA_RC72LA", "ASUSTeK COMPUTER INC.") == "ROG Ally X");
  CHECK(handheld_name("RC71L", "ASUSTeK COMPUTER INC.") == "ROG Ally");
  CHECK(handheld_name("RC71L_RC71L") == "ROG Ally");
  CHECK(handheld_name("RC72LA_RC72LA", "ASUSTeK COMPUTER INC.") == "ROG Ally X");
  CHECK(handheld_name("83E1", "LENOVO") == "Legion Go");
  CHECK(handheld_name("83N0", "LENOVO") == "Legion Go 2");
  CHECK(handheld_name("83L3", "LENOVO") == "Legion Go S");
  CHECK(handheld_name("Claw A1M", "Micro-Star International Co., Ltd.") == "MSI Claw");
  CHECK(handheld_name("Claw 8 AI+ A2VM", "Micro-Star International Co., Ltd.") == "MSI Claw");
  CHECK(handheld_name("Claw", "Some Other Maker") == "");
  CHECK(handheld_name("", "") == "");
  CHECK(handheld_name("OptiPlex 7090", "Dell Inc.") == "");
  CHECK(handheld_name("83DX", "LENOVO") == "");
}

TEST(recommended_settings_are_lighter_on_a_handheld) {
  Machine deck = machine(1280, 800, "integrated", 8, 1024);
  deck.handheld = "Steam Deck";
  Settings s(bd::ui::game_setting_definitions());
  recommended::apply_at_start(s, deck);
  CHECK(s.value(key::k3DResolution) == "2" && s.value(key::kAntiAliasing) == "off" &&
        s.value(key::kFrameRate) == "original" && s.value(key::kWorkerThreads) == "auto" &&
        s.value(key::kFullscreen) == "on");
  // A weak graphics device: 1x.
  Machine weak = machine(1280, 800, "integrated", 8, 512);
  weak.handheld = "MSI Claw";
  CHECK(taken(weak, key::k3DResolution) == "1");
  // A desktop: as before.
  CHECK(taken(machine(1920, 1080), key::k3DResolution) == "auto");
  CHECK(taken(machine(1920, 1080), key::kAntiAliasing) == "msaa4");

  // Settings of an earlier version: a handheld takes them once, a setting
  // the player chose stays; a desktop changes nothing.
  Settings older(bd::ui::game_setting_definitions());
  CHECK(older.set(key::kRecommended, "4").ok() && older.set(key::kAntiAliasing, "msaa8").ok());
  recommended::chosen_by_player(older, {std::string(key::kAntiAliasing)});
  const std::vector<bd::ui::Recommendation> changed = recommended::apply_at_start(older, deck);
  CHECK(!changed.empty());
  CHECK(older.value(key::k3DResolution) == "2" && older.value(key::kFrameRate) == "original");
  CHECK(older.value(key::kAntiAliasing) == "msaa8");
  CHECK(older.number(key::kRecommended) == recommended::kVersion);
  Settings desktop(bd::ui::game_setting_definitions());
  CHECK(desktop.set(key::kRecommended, "4").ok());
  CHECK(recommended::apply_at_start(desktop, machine(1920, 1080)).empty());
  // The settings book's button leaves full screen as it is.
  Settings book(bd::ui::game_setting_definitions());
  CHECK(book.set(key::kFullscreen, "off").ok());
  recommended::apply_all(book, deck);
  CHECK(book.value(key::kFullscreen) == "off" && book.value(key::k3DResolution) == "2");
}

TEST(the_light_profile_changes_only_what_is_heavier) {
  Settings s(bd::ui::game_setting_definitions());
  const Machine pc = machine(1920, 1080);
  std::vector<bd::ui::Recommendation> light = recommended::light_profile(pc, s);
  const auto has = [&](std::string_view k, std::string_view v) {
    for (const bd::ui::Recommendation& r : light)
      if (r.key == k) return r.value == v;
    return false;
  };
  CHECK(has(key::k3DResolution, "2") && has(key::kFrameRate, "original"));
  CHECK(s.set(key::k3DResolution, "1").ok() && s.set(key::kAntiAliasing, "off").ok() && s.set(key::kFrameRate, "original").ok() &&
        s.set(key::kWorkerThreads, "4").ok());
  CHECK(recommended::light_profile(pc, s).empty());  // Nothing heavier than the light profile.
  CHECK(s.set(key::kWorkerThreads, "off").ok());
  light = recommended::light_profile(pc, s);
  CHECK(light.size() == 1 && has(key::kWorkerThreads, "auto"));
}

TEST(the_slow_hint_waits_for_half_a_minute_of_slow_play) {
  using Hint = recommended::SlowHint;
  Hint hint;
  // The first minute does not count, slow or not.
  for (int i = 0; i < Hint::kWarmUpSeconds; ++i) CHECK(!hint.second(30, true));
  // 29 slow seconds: not yet.
  for (int i = 0; i < Hint::kWindowSeconds - 1; ++i) CHECK(!hint.second(50, true));
  // Seconds that do not count (fast forward, the menu, loading) are left out.
  for (int i = 0; i < 100; ++i) CHECK(!hint.second(10, false));
  CHECK(hint.second(50, true));
  CHECK(hint.given());
  // Once a run.
  for (int i = 0; i < 200; ++i) CHECK(!hint.second(20, true));

  // Short drops in a game at full speed do not give it.
  Hint fine;
  for (int i = 0; i < Hint::kWarmUpSeconds; ++i) fine.second(60, true);
  bool given = false;
  for (int i = 0; i < 600; ++i) given = fine.second(i % 10 == 0 ? 40.0 : 59.8, true) || given;
  CHECK(!given);
  // Slow on average over the window: given.
  for (int i = 0; i < Hint::kWindowSeconds; ++i) given = fine.second(i % 2 == 0 ? 50.0 : 59.8, true) || given;
  CHECK(given);
}

TEST(the_slow_hints_buttons_work_with_keys_and_a_controller) {
  using Buttons = recommended::SlowHintButtons;
  using B = Buttons::Button;
  using K = Buttons::Key;
  using O = Buttons::Outcome;
  Buttons hint;
  hint.show(true);
  CHECK((hint.buttons() == std::vector<B>{B::Take, B::Close}));
  // The focus starts on the lighter settings and stops at the row's ends.
  CHECK(hint.focused() == B::Take);
  CHECK(hint.key(K::Left) == O::None);
  CHECK(hint.focused() == B::Take);
  CHECK(hint.key(K::Right) == O::None);
  CHECK(hint.focused() == B::Close);
  CHECK(hint.key(K::Down) == O::None);
  CHECK(hint.focused() == B::Close);
  CHECK(hint.key(K::Up) == O::None);
  CHECK(hint.focused() == B::Take);
  // Confirm on it: the question, with the focus on Yes.
  CHECK(hint.key(K::Confirm) == O::Asking);
  CHECK(hint.asking());
  CHECK((hint.buttons() == std::vector<B>{B::Yes, B::No}));
  CHECK(hint.focused() == B::Yes);
  CHECK(hint.key(K::Confirm) == O::Take);
  CHECK(!hint.asking());

  // Back is No at the question, and Close before it.
  hint.show(true, true);
  CHECK(hint.asking());
  CHECK(hint.key(K::Right) == O::None);
  CHECK(hint.focused() == B::No);
  CHECK(hint.key(K::Back) == O::Closed);
  hint.show(true);
  CHECK(hint.key(K::Back) == O::Closed);
  hint.show(true);
  CHECK(hint.key(K::Right) == O::None);
  CHECK(hint.key(K::Confirm) == O::Closed);

  // Nothing lighter to offer: Close alone, and no question even if asked.
  hint.show(false, true);
  CHECK(!hint.asking());
  CHECK((hint.buttons() == std::vector<B>{B::Close}));
  CHECK(hint.key(K::Right) == O::None);
  CHECK(hint.focused() == B::Close);
  CHECK(hint.press(B::Take) == O::None);
  CHECK(hint.press(B::Yes) == O::None);
  CHECK(hint.key(K::Confirm) == O::Closed);

  // The mouse presses the button clicked, the same way.
  hint.show(true);
  CHECK(hint.press(B::Take) == O::Asking);
  CHECK(hint.press(B::No) == O::Closed);
}

TEST(the_first_start_suggests_a_window_on_a_desktop_and_a_quality_by_device) {
  using Quality = recommended::Quality;
  Machine deck = machine(1280, 800, "integrated", 8, 1024);
  deck.handheld = "Steam Deck";
  CHECK(!recommended::suggested_full_screen(machine(1920, 1080)));
  CHECK(recommended::suggested_full_screen(deck));
  CHECK(recommended::suggested_quality(machine(1920, 1080)) == Quality::Beautiful);
  CHECK(recommended::suggested_quality(machine(1920, 1080, "integrated")) == Quality::Balanced);
  CHECK(recommended::suggested_quality(machine(1920, 1080, "discrete", 8, 1536)) == Quality::Balanced);
  CHECK(recommended::suggested_quality(machine(1920, 1080, "cpu")) == Quality::Fast);
  CHECK(recommended::suggested_quality(deck) == Quality::Fast);

  // A fresh settings file on a desktop: no full screen is forced at the
  // start; on a handheld it is.
  Settings fresh(bd::ui::game_setting_definitions());
  recommended::apply_at_start(fresh, machine(1920, 1080), true);
  CHECK(fresh.value(key::kFullscreen) != "on");
  Settings fresh_deck(bd::ui::game_setting_definitions());
  recommended::apply_at_start(fresh_deck, deck, true);
  CHECK(fresh_deck.value(key::kFullscreen) == "on");
  // An update from before kFullScreenColumnVersion still gets it once.
  Settings older(bd::ui::game_setting_definitions());
  CHECK(older.set(key::kRecommended, "2").ok());
  recommended::apply_at_start(older, machine(1920, 1080), false);
  CHECK(older.value(key::kFullscreen) == "on");
}

TEST(the_first_start_choices_set_the_display_and_the_quality) {
  using Quality = recommended::Quality;
  const Machine pc = machine(1920, 1080);
  Settings s(bd::ui::game_setting_definitions());
  recommended::apply_at_start(s, pc, true);
  recommended::apply_first_start(s, pc, false, Quality::Beautiful);
  CHECK(s.value(key::kFullscreen) == "off" && s.value(key::k3DResolution) == "auto" &&
        s.value(key::kAntiAliasing) == "msaa4");
  recommended::apply_first_start(s, pc, true, Quality::Balanced);
  CHECK(s.value(key::kFullscreen) == "on" && s.value(key::k3DResolution) == "3" && s.value(key::kAntiAliasing) == "msaa2" &&
        s.value(key::kFrameRate) == "original");
  recommended::apply_first_start(s, pc, false, Quality::Fast);
  CHECK(s.value(key::k3DResolution) == "2" && s.value(key::kAntiAliasing) == "off" && s.value(key::kFrameRate) == "original");
  // The program's, not the player's: a slow computer may lower them again.
  CHECK(recommended::programs(s, key::k3DResolution) && recommended::programs(s, key::kAntiAliasing));
  // Beautiful again after Fast: the 3D to fit the window again.
  recommended::apply_first_start(s, pc, false, Quality::Beautiful);
  CHECK(s.value(key::k3DResolution) == "auto");
  // An integrated device: Balanced keeps its 2x.
  Settings i(bd::ui::game_setting_definitions());
  recommended::apply_first_start(i, machine(1920, 1080, "integrated"), false, Quality::Beautiful);
  CHECK(i.value(key::kAntiAliasing) == "msaa2");
}

TEST(the_first_choices_are_asked_only_of_a_new_settings_file) {
  // A file of before has no such line: never asked, nothing changed.
  Settings s(bd::ui::game_setting_definitions());
  CHECK(s.value(key::kFirstChoices).empty());
  CHECK(s.find(key::kFirstChoices) != nullptr && s.find(key::kFirstChoices)->chapter.empty());
}
