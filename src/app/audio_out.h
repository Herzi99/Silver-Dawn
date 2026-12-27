// The program's sound, played on the computer's audio device through SDL.
//
// The mix comes a frame at a time (audio/mixer.h): stereo, 32-bit floating
// point, 48,000 samples a second. It goes into an SDL audio stream, which
// converts it to the device's format and rate where they differ. The stream
// is played a little faster or slower as its queue grows or shrinks, so
// sound stays in step with the frame clock, and stretched when the game
// runs much slower than the console (audio/rate_control.h): made longer at
// the same pitch (audio/time_stretch.h), not played lower. The device
// starts once the queue holds its target (Mixer::kTargetQueued), and again
// so after it ran empty, so that it never starts on a nearly empty queue.
#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <vector>

#include "audio/mixer.h"
#include "audio/rate_control.h"
#include "audio/time_stretch.h"

namespace bd::app {

class AudioOut {
 public:
  AudioOut() = default;
  ~AudioOut();
  AudioOut(const AudioOut&) = delete;
  AudioOut& operator=(const AudioOut&) = delete;

  // On or off (Settings, Sound); the device is opened when first turned on.
  // `volume` in percent.
  void set(bool on, int volume);
  // After a pause (the menu, a setting changed): what is queued dropped,
  // the speed measured forgotten, the device waiting for the queue to fill.
  void restart();
  // A frame's worth of sound, interleaved left, right.
  void play(const std::vector<float>& samples);

 private:
  // Every this long at most, an underrun is told in the log again.
  static constexpr std::uint64_t kUnderrunLogEvery = 10'000'000'000ull;
  // The sound's speed is measured over this many seconds of play, and told
  // as Info below kSlowTempo of it.
  static constexpr double kMeterSeconds = 60;
  static constexpr double kSlowTempo = 0.98;

  bool open();
  void note_underrun(double seconds, std::uint64_t now);
  void meter(std::size_t added, double seconds);

  SDL_AudioStream* stream_ = nullptr;
  bool tried_ = false;
  bool on_ = false;
  bool playing_ = false;  // The device is running (it waits for the queue to fill first).
  audio::RateControl rate_{audio::Mixer::kTargetQueued};
  audio::TimeStretch stretch_;
  std::vector<float> stretched_;  // The frame's sound as played, made again each frame.
  std::uint64_t last_ns_ = 0;  // When the frame before came (SDL_GetTicksNS), 0 before any.
  bool told_stretching_ = false;
  int stretch_notes_ = 0;
  std::uint64_t underrun_logged_at_ = 0;  // SDL_GetTicksNS of the last underrun told; 0 before.
  double meter_added_ = 0, meter_seconds_ = 0, meter_stretched_ = 0;
};

}  // namespace bd::app
