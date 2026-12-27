// Encodes a video clip on a thread of its own: the window's pictures as
// VP9 (libvpx) and the game's sound as Opus (libopus), into a WebM file
// (media/webm_writer.h). Both codecs are free of royalties and under the
// BSD-3-Clause licence; browsers, Discord and video players play the file.
//
// The caller (app/clip_recorder.h) takes the pictures and places the sound
// (media/clip_plan.h); here they are only encoded and written, in real
// time: VP9 in its real-time mode, a key picture every two seconds. A
// picture handed over while kQueue are still waiting is left out, and the
// caller is told so (add_picture() returns false), so that the game never
// waits for the encoder.
//
// Built without libvpx and libopus (BD_VIDEO_CLIPS OFF, or not found),
// available() is false and start() fails.
#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "core/result.h"
#include "media/clip_plan.h"

namespace bd::media {

struct ClipPicture {
  std::vector<std::uint8_t> pixels;  // RGBx, four bytes a pixel.
  int width = 0, height = 0;
  std::ptrdiff_t stride = 0;
  PixelOrder order;
  std::int64_t ms = 0;  // From the clip's start.
};

class ClipEncoder {
 public:
  // Pictures waiting to be encoded, at most.
  static constexpr std::size_t kQueue = 6;

  struct Settings {
    std::filesystem::path file;
    int window_width = 0, window_height = 0;  // The pictures' size as taken.
    bool high = false;                        // Quality: High (else Normal).
    int threads = 0;                          // 0: as the computer has.
  };

  // Whether this build can encode clips.
  static bool available();

  ClipEncoder();
  ~ClipEncoder();
  ClipEncoder(const ClipEncoder&) = delete;
  ClipEncoder& operator=(const ClipEncoder&) = delete;

  Status start(const Settings& settings);
  bool running() const;
  // The video's size (the window's, or half of it: clip_size()).
  ClipSize size() const;

  // Hands a picture over; false if it was left out (the encoder behind).
  // With `wait`, waits for room instead (up to a few seconds): for a clip
  // that runs by the game's own clock, which may wait.
  bool add_picture(ClipPicture&& picture, bool wait = false);
  // A buffer of an earlier picture, to take the next into.
  std::vector<std::uint8_t> spare_pixels();
  // Sound, placed already: `frames` samples of both channels, the next of
  // the clip's.
  void add_sound(const float* samples, std::size_t frames);
  // Silence of `frames` samples.
  void add_silence(std::size_t frames);
  // Added to the encoder's speed setting (EncodeLadder::speed_boost()).
  void set_speed_boost(int boost);
  // The pictures' bit rate for a picture each `every` frames.
  void set_every(int every);

  // Encodes what waits, ends the file at `duration_ms` and closes it.
  Status finish(std::int64_t duration_ms);

  // The file's size so far, in bytes.
  std::uint64_t bytes() const;
  // Why encoding stopped, if it did (the disk full, for one); empty if not.
  std::string failure() const;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace bd::media
