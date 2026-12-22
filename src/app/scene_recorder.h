// --record: the window recorded as a video (gfx/video_file.h: Motion JPEG
// pictures and the game's sound in an AVI), for Silver Dusk's video preview
// of a story scene. With --record-until-scene-end and --auto-advance-text
// (game/scene_watch.h) it goes through the title to the saved game by
// itself, records from the field's first frame, presses A at the text
// boxes at a reading pace and ends a little after the player has control
// again; else it records from the first frame until --frames or the end.
//
// A picture is taken every so many of the game's frames (59.83 a second):
// --record-fps 30 is each second one (29.9 a second), 20 each third, 15
// each fourth. The picture is the window as drawn, before the frame
// overlay and the speed's note; the arrangement of the screens (for a
// video: --bottom-only, the 3D field of Dark Dawn alone, or --stacked) and
// the window's size (--scale) are the settings'. The size is the first
// picture's; a window that changes size later is cut or filled to it.
//
// While it records, a line "record: SECONDS s" is written to the standard
// output every second of the video, for the program that started it, and
// at the end "record: done ..." with the reason.
//
// Everything runs on the main thread: --record makes Worker threads Off
// (as the debug options that need both on one).
#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "core/result.h"
#include "game/scene_watch.h"
#include "gfx/video_file.h"

namespace bd::nds {
class Console;
}

namespace bd::app {

struct RecordOptions {
  std::filesystem::path file;
  int fps = 30;          // 60, 30, 20 or 15 (others are rounded to a divisor of 60).
  int quality = 80;      // JPEG, 1 to 100.
  bool until_scene_end = false;
  bool advance_text = false;  // Also goes through the title.
  double most_seconds = 0;    // 0: no limit.
  int area = -1;              // --record-area: the scene's place (-1: any).
};

class SceneRecorder {
 public:
  static constexpr double kGameRate = 33513982.0 / 560190.0;  // The console's frames a second.

  explicit SceneRecorder(const RecordOptions& options);

  // The game's frames between two pictures.
  static int frames_per_picture(int fps);

  // Once a frame on the emulation side, before the game's next: `number`
  // the frame that ended (from 1); `title` whether the game's title is
  // shown (GameScreen's title check), `free` whether the field's shortcuts
  // are shown (game/quick_heal_slot.h: the player is free to act). Returns
  // the buttons to press.
  std::uint32_t frame(nds::Console& console, game::GuestMemory& memory, std::uint64_t number, bool title, bool free);
  // After frame(): whether this frame's picture is to be taken.
  bool wants_picture() const { return wants_; }
  // The window as drawn now (main thread).
  void add_picture(SDL_Renderer* renderer);
  // The sound mixed for the frame (stereo, interleaved), while recording.
  void add_sound(const std::vector<float>& mix);

  // Whether the recording is over (the scene ended, the limit, an error).
  bool done() const { return done_; }
  // Ends the file (once); the reason and the counts are logged and printed.
  Status finish();

  // A hash of what the 2D layers of the main engine (the one with the 3D
  // field, where the game types its messages) show: tiled 16-colour
  // backgrounds 1 to 3 (0 too where it is not 3D), their tiles and maps
  // where seen.
  static std::uint64_t text_layers_hash(nds::Console& console);

 private:
  RecordOptions options_;
  game::SceneWatch watch_;
  game::ControlProbe probe_;
  gfx::VideoFile video_;
  int every_ = 2;
  int first_width_ = 0, first_height_ = 0;  // The video's size.
  bool wants_ = false;
  bool recording_ = false;  // The last frame given was recorded.
  bool on_field_ = false;   // As the probe saw it last (for the log).
  bool done_ = false, finished_ = false;
  std::string failure_;
  std::uint64_t layers_ = 0;
  std::uint32_t printed_seconds_ = 0;
  std::vector<std::uint8_t> picture_;
};

}  // namespace bd::app
