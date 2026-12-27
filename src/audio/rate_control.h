// How fast the audio device plays the mix: dynamic rate control.
//
// The mix comes a frame at a time (mixer.h), as much as the console's sound
// of that frame covers; the device plays 48,000 samples a second. The two
// clocks are never quite the same (the DS's 59.83 frames a second against
// the window's refresh, the sound card's own crystal), and the game can run
// slower than the console for a while (a slow computer, heavy settings).
// What the device has still queued tells how they differ.
//
// Each frame the device is told how fast to play, 1 being 48,000 a second:
// - The queue is kept near its target by at most kFine (1 %) faster or
//   slower, in proportion to how far it is from it, and up to kCatch
//   (0.5 %) slower more where it is below half of it: never more than
//   1.5 % from the right pitch, which is not heard.
// - Only where the game runs slower than the console for a while (sound
//   coming at less than kSlowFrom of the rate for kSustain seconds) is the
//   sound stretched: played as fast as it comes (measured over kWindow
//   seconds), lowered slowly (kLowering a second) and never below kFloor.
//   Below that a queue run empty is a short silence, rather than sound
//   stretched so far that it is heard as warped. Once sound comes at the
//   rate again (kBackFrom, over kRecent seconds), the speed is back near 1
//   within a few tenths of a second.
// - A stall (a gap between frames longer than kStall: a window made full
//   screen, a device reset) is not a slow game: what was measured is
//   forgotten and the speed is 1 at once; the queue may run dry, and the
//   device waits for it to fill again (app/audio_out). So is a pause
//   (reset()).
// - A queue run empty though no frame was late by a stall (an underrun:
//   frames came in bunches, the device's own buffer larger than thought)
//   makes the target a half larger, up to kLargestTarget times the first,
//   so that it does not happen again and again; heard as a short gap each
//   time, which a player can take for the music slowing down.
//
// No device here: the caller asks and passes the answer on (app/audio_out).
#pragma once

#include <algorithm>
#include <cstddef>
#include <deque>

namespace bd::audio {

class RateControl {
 public:
  static constexpr double kRate = 48000;
  static constexpr double kFine = 0.01;      // The most the queue's fill moves the speed, either way.
  static constexpr double kCatch = 0.005;    // The most a low queue slows it beyond that.
  static constexpr double kSlowFrom = 0.95;  // Sound coming at less than this of the rate: the game is slow.
  static constexpr double kBackFrom = 0.97;  // At this or more: at speed again.
  static constexpr double kSustain = 3.0;    // Seconds slow before the sound is stretched.
  static constexpr double kFloor = 0.85;     // The slowest the sound is ever played.
  static constexpr double kLowering = 0.05;  // How fast the stretch deepens, a second.
  static constexpr double kWindow = 0.25;    // Seconds the rate sound comes at is measured over.
  static constexpr double kRecent = 0.1;     // Seconds at the rate that tell the game is at speed again.
  static constexpr double kSmoothing = 0.1;  // Seconds the speed takes to move most of the way.
  static constexpr double kStall = 0.1;      // A gap between frames longer than this is a stall.
  static constexpr std::size_t kLargestTarget = 2;  // The target grows to at most this many times the first.

  // `target`: the frames the device should have queued.
  explicit RateControl(std::size_t target) : target_(target), first_target_(target) {}

  // The device ran empty (an underrun), with `seconds` since the frame
  // before: unless after a stall, the target a half larger (up to
  // kLargestTarget times the first). Returns whether it grew.
  bool ran_empty(double seconds) {
    ++underruns_;
    if (seconds > kStall || target_ >= first_target_ * kLargestTarget) return false;
    target_ = std::min(target_ + first_target_ / 2, first_target_ * kLargestTarget);
    return true;
  }
  // The frames the device is kept ahead by now.
  std::size_t target() const { return target_; }
  // The times the device ran empty.
  std::size_t underruns() const { return underruns_; }

  // A frame of sound: the frames the device had queued before it, how many
  // it brings, and the seconds since the frame before. The speed to play
  // at from now on.
  double frame(std::size_t queued, std::size_t added, double seconds);

  double speed() const { return speed_; }
  // Of speed(), the part that is the stretch (1 while not stretched),
  // moving as smoothly: played by making the sound longer, not lower
  // (time_stretch.h), while speed() / stretched() is the pitch, never more
  // than kFine and kCatch from 1.
  double stretched() const { return stretched_; }
  // The rate sound comes at, of 48,000 (1 while unknown).
  double supply() const { return supply_; }
  // Whether the sound is stretched now, as the game runs slow.
  bool stretching() const { return stretch_ < 1.0; }
  // The frames that came after a stall.
  std::size_t stalls() const { return stalls_; }
  // Back to the start, as after a pause.
  void reset() {
    supply_ = speed_ = stretch_ = stretched_ = 1;
    slow_for_ = 0;
    frames_.clear();
    window_added_ = window_seconds_ = 0;
  }

 private:
  std::size_t target_, first_target_;
  std::size_t underruns_ = 0;
  double supply_ = 1, speed_ = 1;
  double stretch_ = 1;   // The speed sound is stretched to (1: not).
  double stretched_ = 1;  // stretch_, smoothed as speed_ is.
  double slow_for_ = 0;  // Seconds the game has run slow, in a row.
  std::size_t stalls_ = 0;
  // The frames of the last kWindow seconds (what each brought, its
  // seconds), and their sums.
  struct Frame {
    double added = 0, seconds = 0;
  };
  std::deque<Frame> frames_;
  double window_added_ = 0, window_seconds_ = 0;
};

}  // namespace bd::audio
