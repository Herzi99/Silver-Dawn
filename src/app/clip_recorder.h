// Video clips: the window as the player sees it, with the game's sound,
// recorded into a WebM file (media/clip_encoder.h) in the user data
// folder's "videos", named after the date and time. The Record a video
// hotkey (F9, Settings, Controls; a controller button can be bound too)
// starts a clip and ends it; a clip also ends by itself at its longest
// (Settings, Videos), and when the game ends.
//
// What is recorded is the window's picture as drawn for the player, before
// Silver Dawn's own notes over it: the red dot with the clip's time in the
// corner, this toast, the speed's mark and the debug overlay are left out.
// A clip runs at real time: fast forward is recorded as it is shown, and a
// pause (the menu) as the picture that stays, with silence. With
// --unthrottled the game's own frames are the clock instead, so that a
// test run records the game at its speed whatever the computer's.
//
// The game never waits for the clip: where the encoder cannot keep up, a
// picture is left out and the clip steps down (media/clip_plan.h's
// EncodeLadder: a faster encoder setting, then fewer pictures a second),
// which the log says.
//
// When a clip is saved a toast says so for a few seconds, with a button
// that opens the videos folder.
//
// Threads: everything on the main thread but sound(), which the thread
// that runs the game calls.
#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "core/result.h"
#include "media/clip_encoder.h"
#include "media/clip_plan.h"

namespace bd::app {

class ClipRecorder {
 public:
  // Why a clip ended.
  enum class End { Asked, Longest, GameEnded, Failed };

  struct Start {
    std::filesystem::path file;   // Empty: a new name in `folder`.
    std::filesystem::path folder;
    bool high = false;
    std::uint64_t longest_ns = 0;  // 0: no limit.
    bool game_clock = false;       // The game's frames as the clock (--unthrottled).
  };

  ClipRecorder() = default;
  ~ClipRecorder();
  ClipRecorder(const ClipRecorder&) = delete;
  ClipRecorder& operator=(const ClipRecorder&) = delete;

  // The videos folder in the user data folder.
  static std::filesystem::path folder_of(const std::filesystem::path& user_data);

  // Starts a clip of the window as `renderer` draws it; false (with a toast
  // and the log saying why) if it cannot. `game_ns`: the game's time now.
  bool start(SDL_Renderer* renderer, const Start& start, std::uint64_t game_ns);
  // Ends the clip and saves it.
  Status stop(End why);
  bool recording() const { return encoder_ != nullptr; }

  // After the window's picture is drawn, before the notes over it: the
  // picture taken when one is due. `game_ns`: the game's time (frames run
  // times a frame's time). Ends the clip at its longest, or when encoding
  // failed.
  void picture(SDL_Renderer* renderer, std::uint64_t game_ns);
  // The sound of a frame as played (stereo, interleaved), `game_ns` the
  // game's time at its end. On the thread that runs the game.
  void sound(const std::vector<float>& mix, std::uint64_t game_ns);

  // The red dot and the time while recording, and the toast after: over the
  // window (ImGui frames of their own). `toast`: whether the toast may show
  // now (not over the menu); `game_ns` as for picture().
  void draw(SDL_Window* window, bool toast, std::uint64_t game_ns);
  // Whether the point (window coordinates) is on the toast's button, or on
  // the toast at all.
  bool on_button(float x, float y) const;
  bool on_toast(float x, float y) const;
  // The toast's button was clicked: the folder opened.
  void open_folder_of_toast();
  // A toast of its own (a clip that cannot start).
  void tell(const std::string& text, bool error);

  // The clip's time now, and the file last saved.
  std::uint64_t elapsed_ns(std::uint64_t game_ns) const;
  const std::filesystem::path& saved() const { return saved_; }
  // Whether a clip asked by --record ended by its length (the run ends).
  bool ended_by_length() const { return ended_by_length_; }

 private:
  std::uint64_t clock_ns(std::uint64_t game_ns) const;
  void step_down(std::uint64_t ns, const char* why);

  // Guards the encoder, the sound's timeline and recording_ between the
  // main thread and the game's.
  mutable std::mutex mutex_;
  std::unique_ptr<media::ClipEncoder> encoder_;
  media::PictureClock clock_;
  media::SoundTimeline timeline_;
  media::EncodeLadder ladder_;
  Start start_;
  std::filesystem::path file_, saved_;
  std::uint64_t start_ticks_ = 0, start_game_ns_ = 0;
  std::uint64_t last_ns_ = 0;  // The clip's time at the last picture.
  std::uint64_t pictures_ = 0, left_out_ = 0;
  double read_ns_ = 0;         // What reading the window back costs (an average).
  bool ended_by_length_ = false;

  // The toast: its text, until when it shows (SDL's ticks, ns), whether it
  // has the button, and where it and the button were drawn last.
  std::string toast_;
  std::uint64_t toast_until_ = 0;
  bool toast_button_ = false, toast_error_ = false;
  std::filesystem::path toast_folder_;
  SDL_FRect toast_rect_{}, button_rect_{};
};

}  // namespace bd::app
