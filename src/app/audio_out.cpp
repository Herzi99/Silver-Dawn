#include "app/audio_out.h"

#include <algorithm>
#include <string>

#include "core/log.h"
#include "audio/mixer.h"

namespace bd::app {

using audio::Mixer;

AudioOut::~AudioOut() {
  if (stream_ != nullptr) SDL_DestroyAudioStream(stream_);
  if (tried_) SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

bool AudioOut::open() {
  if (tried_) return stream_ != nullptr;
  tried_ = true;
  if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
    log::warning("sound", std::string("no sound: the audio system cannot be started: ") + SDL_GetError());
    return false;
  }
  // A device buffer of about 21 ms, not the 10 ms some systems give
  // (WASAPI's period), where a late wake-up of the audio thread is heard;
  // unless the user asked for another (SDL_AUDIO_DEVICE_SAMPLE_FRAMES).
  SDL_SetHintWithPriority(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, "1024", SDL_HINT_DEFAULT);
  const SDL_AudioSpec spec{SDL_AUDIO_F32, 2, Mixer::kRate};
  stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
  if (stream_ == nullptr) {
    log::warning("sound", std::string("no sound: the audio device cannot be opened: ") + SDL_GetError());
    return false;
  }
  SDL_AudioSpec device{};
  int frames = 0;
  if (SDL_GetAudioDeviceFormat(SDL_GetAudioStreamDevice(stream_), &device, &frames))
    log::info("sound", "playing on " + std::string(SDL_GetCurrentAudioDriver()) + ", " +
                           std::to_string(device.freq) + " Hz, " + std::to_string(device.channels) +
                           " channels, " + std::to_string(frames) + " frames a buffer");
  return true;
}

void AudioOut::set(bool on, int volume) {
  const bool was = on_;
  on_ = on && open();
  if (stream_ == nullptr) return;
  SDL_SetAudioStreamGain(stream_, static_cast<float>(volume) / 100.0f);
  if (on_ == was) return;  // The volume only.
  // Started by play() once the queue is full enough.
  SDL_PauseAudioStreamDevice(stream_);
  playing_ = false;
  if (!on_) SDL_ClearAudioStream(stream_);
  rate_.reset();
  stretch_.reset();
  last_ns_ = 0;
}

void AudioOut::restart() {
  if (stream_ == nullptr) return;
  SDL_PauseAudioStreamDevice(stream_);
  SDL_ClearAudioStream(stream_);
  playing_ = false;
  rate_.reset();
  stretch_.reset();
  last_ns_ = 0;
}

// The device ran empty while playing (an underrun): heard as a short gap,
// which can sound like the music slowing down. The queue's target grows
// (audio::RateControl::ran_empty); told the first time and then at most
// every kUnderrunLogEvery, with the count.
void AudioOut::note_underrun(double seconds, std::uint64_t now) {
  const bool grew = rate_.ran_empty(seconds);
  const bool stall = seconds > audio::RateControl::kStall;
  if (underrun_logged_at_ != 0 && now - underrun_logged_at_ < kUnderrunLogEvery && !grew) return;
  underrun_logged_at_ = now;
  log::writef(log::Level::Info, "sound",
              "the sound ran out %zu times so far (%s); the device is kept %.0f ms ahead%s", rate_.underruns(),
              stall ? "a frame came late, after a stall" : "frames came late or in bunches",
              rate_.target() * 1000.0 / Mixer::kRate, grew ? ", more than before" : "");
}

// The game's sound against the clock: over each kMeterSeconds of play (no
// stalls), how much of its speed the sound came at, as the music's tempo is
// heard. Below kSlowTempo, in the log as Info (the game ran behind the
// console: the music played slower); else as Debug.
void AudioOut::meter(std::size_t added, double seconds) {
  if (seconds <= 0 || seconds > audio::RateControl::kStall) return;
  meter_added_ += static_cast<double>(added);
  meter_seconds_ += seconds;
  if (rate_.stretching()) meter_stretched_ += seconds;
  if (meter_seconds_ < kMeterSeconds) return;
  const double tempo = meter_added_ / (meter_seconds_ * Mixer::kRate);
  log::writef(tempo < kSlowTempo ? log::Level::Info : log::Level::Debug, "sound",
              "over the last %.0f s the game's sound came at %.1f %% of its speed%s; stretched for %.0f s; "
              "ran out %zu times so far",
              meter_seconds_, tempo * 100, tempo < kSlowTempo ? " (the game ran behind the console)" : "",
              meter_stretched_, rate_.underruns());
  meter_added_ = meter_seconds_ = meter_stretched_ = 0;
}

void AudioOut::play(const std::vector<float>& samples) {
  if (!on_ || samples.empty()) return;
  const int queued_bytes = SDL_GetAudioStreamQueued(stream_);
  std::size_t queued = queued_bytes > 0 ? static_cast<std::size_t>(queued_bytes) / (2 * sizeof(float)) : 0;
  if (Mixer::too_far_behind(queued)) {
    SDL_ClearAudioStream(stream_);
    queued = 0;
    rate_.reset();
    stretch_.reset();
  }
  const std::size_t added = samples.size() / 2;
  const std::uint64_t now = SDL_GetTicksNS();
  const double seconds = last_ns_ != 0 ? static_cast<double>(now - last_ns_) / 1e9 : 0.0;
  last_ns_ = now;
  // Run empty: wait for the queue to fill again, rather than play each
  // frame's sound as it comes with gaps between.
  if (playing_ && queued == 0) {
    SDL_PauseAudioStreamDevice(stream_);
    playing_ = false;
    note_underrun(seconds, now);
  }
  // The speed as two parts: the stretch, made by a longer sound at its own
  // pitch; the rest (at most 1.5 % from 1, not heard) by the rate it plays.
  const double speed = rate_.frame(queued, added, seconds);
  const double stretch = std::clamp(rate_.stretched(), audio::TimeStretch::kLeast, 1.0);
  SDL_SetAudioStreamFrequencyRatio(stream_, static_cast<float>(speed / stretch));
  stretched_.clear();
  stretch_.process(samples.data(), added, stretch, stretched_);
  if (!stretched_.empty())
    SDL_PutAudioStreamData(stream_, stretched_.data(), static_cast<int>(stretched_.size() * sizeof(float)));
  meter(added, seconds);
  if (!playing_ && queued + stretched_.size() / 2 >= rate_.target()) {
    SDL_ResumeAudioStreamDevice(stream_);
    playing_ = true;
  }
  // Told the first times only: a game near the threshold goes in and out.
  if (rate_.stretching() != told_stretching_ && stretch_notes_ < 6) {
    told_stretching_ = rate_.stretching();
    ++stretch_notes_;
    if (told_stretching_)
      log::writef(log::Level::Info, "sound",
                  "the game runs slower than the console: its sound is played at %.0f %% of its speed, made "
                  "longer at its own pitch",
                  rate_.supply() * 100);
    else
      log::info("sound", "the sound is played at its speed again");
  }
}

}  // namespace bd::app
