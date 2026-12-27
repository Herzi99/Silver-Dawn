// The recommended settings (Silver Dawn): the picture and graphics settings
// that suit this computer best, chosen from its display and its graphics
// device, so that nobody has to try them out first.
//
// At the first start of a version that recommends anew (kVersion above
// the settings' key::kRecommended), they are taken for every setting that
// is still as the program had it (its default now, or the default of an
// earlier version: a setting the player changed is never touched), once.
// The settings book's button (Recommended settings) takes them for all the
// picture and graphics settings, after asking.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "platform/settings.h"
#include "ui/game_settings.h"

namespace bd::ui {

// What the recommendations go by. Zero and false where it is not known.
struct Machine {
  // The display the window is on, in pixels, as it is set now.
  int display_width = 0, display_height = 0;
  // Whether the graphics hardware can draw the 3D scenes (a Vulkan device
  // the window is drawn with).
  bool graphics_hardware = false;
  // The most MSAA points a pixel the device draws its scenes with: 1, 2, 4
  // or 8.
  int most_msaa = 1;
  // "integrated", "discrete", "virtual", "cpu", "other"; empty when unknown
  // (debug::GpuDescription::device_type).
  std::string device_type;
  std::uint64_t vram_bytes = 0;
};

struct Recommendation {
  std::string key, value;
  std::string why;  // For the log.
};

namespace recommended {

// Raised when the recommendations change, so that they are taken once more
// at the next start (for the settings still as the program had them).
// With Screen as the default frame rate (kScreenFrameRateByDefault), once
// more: for the frame rate's new default.
inline constexpr int kVersion = 4;
// The last version whose recommendations changed: from it on, a start of a
// later version takes only what that version adds (below).
inline constexpr int kRecommendationsVersion = 3;
// From this version on (Silver Dawn): a 3D resolution the program lowered
// (StepDown) goes back to To fit the window, once; never one the player
// chose. StepDown now takes a lowered resolution back where it did not make
// the game faster, so it is lowered again only where that helps.
inline constexpr int kResolution3dBackVersion = 4;
// From this version on (Silver Dawn): every player once in full screen, with
// the side column (the top screen and the menu at the left, the touch screen
// large at the right; not on a display too narrow for it), whatever was
// chosen before; afterwards the player's choice stays.
inline constexpr int kFullScreenColumnVersion = 3;

// The recommended value of each setting that has one, for this machine and
// the settings as they are (the 3D drawing chosen, vsync).
std::vector<Recommendation> for_machine(const Machine& machine, const platform::Settings& settings);

// At a start: whether the recommendations are due (key::kRecommended
// below kVersion).
bool due(const platform::Settings& settings);
// Takes the recommendations for the settings still as the program had them
// (not overridden for this run), and records that they were taken. Returns
// those it changed.
std::vector<Recommendation> apply_at_start(platform::Settings& settings, const Machine& machine);
// The settings book's button: every picture and graphics setting back to
// its default (but full screen, which F11 switches), then the
// recommendations. Returns those that differ from the defaults.
std::vector<Recommendation> apply_all(platform::Settings& settings, const Machine& machine);

// Whether the program may set a setting: it is not set for this run (the
// command line), and it is at its default, at an earlier version's, or as
// the program set it (key::kSetByProgram).
bool programs(const platform::Settings& settings, std::string_view key);
// The player set these: no longer the program's (App::settings_changed).
void chosen_by_player(platform::Settings& settings, const std::vector<std::string>& keys);

// A computer too slow for the graphics as they are: when the game runs
// below kSlowBelow frames a second for kSlowSeconds seconds of play in a
// row, the costly extras the program set are turned off (the frame rate
// above the game's, MSAA), then, the next times, the 3D resolution it set
// lowered a step (To fit the window: to the step below the one in use, at
// most 3x; then down to 2x). Never a setting the player chose. After a
// step, kSettleSeconds before it counts again.
class StepDown {
 public:
  static constexpr double kSlowBelow = 57.0;  // As GameScreen's slow-game warning.
  static constexpr int kSlowSeconds = 5;
  static constexpr int kSettleSeconds = 10;

  // A second of play: the game's frames in it, and the 3D resolution in
  // use (times the DS's). Returns what it changed (empty: nothing).
  std::vector<Recommendation> second(platform::Settings& settings, double frames, int scale);
  // A second that does not count (loading, the menu open, fast forward,
  // the game held): the seconds in a row start again.
  void skip() {
    slow_ = 0;
    slow_frames_ = 0;
  }
  // The frames a second more that a lower 3D resolution must bring, over
  // kSlowSeconds seconds after it settled, to be kept; else it is taken
  // back, and the resolution is not lowered again in this run (the game is
  // slow for another reason: the processor, not the graphics).
  static constexpr double kHelped = 2.0;

 private:
  int slow_ = 0;
  double slow_frames_ = 0;  // The frames of the slow seconds in a row, summed.
  int settle_ = 0;
  // A lowered resolution being judged: the value before and after, the
  // frames a second before it (the mean of the slow seconds), the seconds
  // since it settled and their frames.
  bool judging_ = false;
  std::string before_, lowered_to_;
  double frames_before_ = 0, judged_frames_ = 0;
  int judged_seconds_ = 0;
  bool resolution_done_ = false;  // Lowering it did not help: left alone.
};

}  // namespace recommended

}  // namespace bd::ui
