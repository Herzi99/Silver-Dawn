// Watching a scene of the story for a recording (--record with
// --record-until-scene-end and --auto-advance-text; app/scene_recorder.h):
// from a saved game that starts in the scene's place (Silver Dusk's scene
// test, whose scene plays as soon as the field is up), it goes through the
// title to the saved game, says when the scene begins and when it has
// ended, and presses A at each text box at a reading pace.
//
// The title: before the field is up, from kTitleFrom on, a button is
// pressed every kTitleEvery frames for kPressFrames: Start first (the
// title), then A (Continue, the file, its question). The saved game is the
// only file (the scene test leaves only it), so each A goes on with it.
//
// The scene: the recording begins once the field, with the party's
// character, has been the game's scene for kFieldFrames in a row; going
// through the title, only in the scene's place where it is given (the
// game's state names it: Options::area), else only after the title was
// shown (`title`, as the program tells it by the title's logo; or from
// kTitleFallback on, where it is not told): the company's logo and the opening before it, and the
// title's 3D backdrop, run as a field too, with the party's character and
// the state's defaults. Whether
// the player has control is told by the field's control function, which
// only runs then (ControlProbe below; the same sign as game/stick_walk.h
// uses), or by the field's shortcuts shown (the program tells it: after a
// scene that began with the party standing, the game shows „Onward!“ and
// keeps a control of another kind, whose function does not run, until the
// party moves). Once it has not run for kSceneFrames (the scene runs), it running
// for kControlFrames in a row is the scene's end: kTailFrames later the
// recording ends. Where no scene starts within kNoSceneFrames, it ends
// too, as one without a scene.
//
// Text boxes: the game types a message into the tiles of a background of
// the screen with the 3D field, a letter after the other; the box then
// waits for A. The program hashes the text layers of that screen each frame
// (`text_changed`): changes are the typing; kQuietFrames without one, the
// message is all there. It is then left to be read for a time by how long
// its typing took (a longer message took longer: kReadBase + kReadPerFrame
// times that, between kLeastRead and kMostRead frames), and A pressed. If
// nothing changes for kNudgeFrames while the scene runs (a box the hash
// did not see), A is pressed too. Never while the player has control.
#pragma once

#include <cstdint>

#include "game/opening_skip.h"

namespace bd::game {

// Whether the field's control function ran in the last frame: it lowers
// the pace (StickWalk::kPaceOffset) of its object by kPaceDecay each frame
// no direction is held, so a pace written each frame and found changed
// the next says it ran.
class ControlProbe {
 public:
  struct Seen {
    bool on_field = false;  // The field is the game's scene, with the party's character.
    bool control_ran = false;
    int area = -1;  // The game's place (the state's, kAreaOffset), -1 unknown.
  };
  // In the game's state: its place (16-bit; 0 at the title, 1 in the
  // company's logo and the opening, which run as a field too).
  static constexpr std::uint32_t kAreaOffset = 0x2C00;
  // Once a frame, before the game's next.
  Seen frame(GuestMemory& memory);

 private:
  std::uint32_t control_ = 0;  // Where the pace was written, 0 for nowhere.
};

class SceneWatch {
 public:
  static constexpr std::uint32_t kA = OpeningSkip::kA, kStart = OpeningSkip::kStart;

  static constexpr std::uint64_t kTitleFrom = 520, kTitleEvery = 100;
  static constexpr int kPressFrames = 4;
  static constexpr int kFieldFrames = 4;
  static constexpr std::uint64_t kTitleFallback = 2100;
  static constexpr int kSceneFrames = 30, kControlFrames = 20, kTailFrames = 40;
  static constexpr int kNoSceneFrames = 600;
  static constexpr int kQuietFrames = 12;
  static constexpr int kReadBase = 40, kReadPerFrame = 3, kLeastRead = 90, kMostRead = 480;
  static constexpr int kNudgeFrames = 420;

  struct Options {
    bool through_title = true;    // Press through the title to the saved game.
    bool until_scene_end = true;  // End with the scene.
    bool advance_text = true;     // Press A at text boxes.
    std::uint64_t most_frames = 0;  // Recorded frames at most (0: no limit).
    // The place the scene plays in (the saved game's), or -1: the field
    // counts only there. Surer than the title (which the program tells only
    // with Settings, Title logo on the touch screen on).
    int area = -1;
  };

  struct Frame {
    std::uint64_t number = 0;  // The frame that ends, from 1.
    bool on_field = false;
    bool control_ran = false;
    bool text_changed = false;
    bool title = false;  // The title is shown.
    int area = -1;       // ControlProbe::Seen::area.
  };

  enum class End {
    None,
    SceneEnded,  // The player has control again.
    NoScene,     // No scene began.
    Limit,       // most_frames were recorded.
  };

  explicit SceneWatch(const Options& options) : options_(options) {}

  // Once a frame: the buttons to press in the next.
  std::uint32_t frame(const Frame& f);

  // Whether the frame given last is recorded (from the field's first).
  bool recording() const { return started_ != 0 && end_ == End::None; }
  std::uint64_t started() const { return started_; }
  bool scene_seen() const { return scene_seen_; }
  End end() const { return end_; }
  // The A presses at text boxes so far.
  int presses() const { return presses_; }

 private:
  std::uint32_t press(std::uint64_t now, std::uint32_t button);

  Options options_;
  std::uint64_t started_ = 0;  // The field's first frame.
  std::uint64_t ending_at_ = 0;  // The scene ended: the last frame recorded.
  End end_ = End::None;
  End ending_ = End::None;
  bool scene_seen_ = false;
  int without_control_ = 0, with_control_ = 0;
  int title_presses_ = 0;
  bool title_seen_ = false;
  int field_frames_ = 0;  // Frames of the field in a row, before the start.
  // Text: the press held (until this frame), the last change, the first
  // change of the typing, whether something changed since the last press.
  std::uint64_t pressed_until_ = 0, pressed_at_ = 0;
  std::uint32_t pressed_button_ = 0;
  std::uint64_t last_change_ = 0, typing_from_ = 0;
  bool changed_ = false;
  int presses_ = 0;
};

}  // namespace bd::game
