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
// - Near the console's speed, the queue is kept near kTargetQueued by at
//   most kFine (1 %) faster or slower, which cannot be heard; the change is
//   in proportion to how far the queue is from its target.
// - When the game runs slower than the console, so that sound comes in more
//   slowly than it is played, the device plays as fast as sound comes
//   (measured over about kWindow seconds), down to kSlowest: the sound is
//   stretched, lower in pitch where the game is much slower, but without
//   the gaps of a queue run empty, which crackle.
// - Where the queue runs low all the same (as the game slows down, before
//   its new rate is measured), up to kCatch slower still.
// The speed moves to its new value smoothly, over about kSmoothing seconds.
//
// No device here: the caller asks and passes the answer on (app/audio_out).
#pragma once

#include <cstddef>
#include <deque>

namespace bd::audio {

class RateControl {
 public:
  static constexpr double kRate = 48000;
  static constexpr double kFine = 0.01;      // The most the queue's fill moves the speed, either way.
  static constexpr double kSlowest = 0.5;    // The slowest the sound is played when the game runs slow.
  static constexpr double kSlowFrom = 0.985; // Sound coming at less than this of the rate: stretched audibly.
  static constexpr double kCatch = 0.05;     // The most a low queue slows the speed beyond that.
  static constexpr double kWindow = 0.5;     // Seconds the rate sound comes at is measured over.
  static constexpr double kSmoothing = 0.1;  // Seconds the speed takes to move most of the way.
  static constexpr double kLongest = 0.25;   // A gap between frames longer than this (a pause) is not measured.

  // `target`: the frames the device should have queued.
  explicit RateControl(std::size_t target) : target_(target) {}

  // A frame of sound: the frames the device had queued before it, how many
  // it brings, and the seconds since the frame before. The speed to play
  // at from now on.
  double frame(std::size_t queued, std::size_t added, double seconds);

  double speed() const { return speed_; }
  // The rate sound comes at, of 48,000 (1 while unknown).
  double supply() const { return supply_; }
  // Whether the sound is stretched audibly now, as the game runs slow.
  bool stretching() const { return supply_ < kSlowFrom; }
  // Back to the start, as after a pause.
  void reset() {
    supply_ = speed_ = 1;
    frames_.clear();
    window_added_ = window_seconds_ = 0;
  }

 private:
  std::size_t target_;
  double supply_ = 1, speed_ = 1;
  // The frames of the last kWindow seconds (what each brought, its
  // seconds), and their sums.
  struct Frame {
    double added = 0, seconds = 0;
  };
  std::deque<Frame> frames_;
  double window_added_ = 0, window_seconds_ = 0;
};

}  // namespace bd::audio
