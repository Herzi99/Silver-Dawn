// What a video clip (app/clip_recorder.h) is made of, without the encoders:
// when a picture is taken, how the game's sound is laid beside the
// pictures, what is given up when the computer cannot encode fast enough,
// the video's size and bit rate, the file's name, and the window's picture
// as the encoder takes it (YUV 4:2:0).
//
// A clip runs at real time: a picture for each slot of the game's frame
// rate (59.83 a second) by the clock, whatever the game does meanwhile
// (fast forward shows more of the game in the same time, a pause shows the
// same picture), and its sound at the time it was played.
#pragma once

#include <cstddef>
#include <cstdint>
#include <ctime>
#include <filesystem>
#include <string>

namespace bd::media {

// The console's frames a second.
inline constexpr double kGameRate = 33513982.0 / 560190.0;
// The game's sound, and so the clip's: stereo, 48,000 samples a second.
inline constexpr int kSoundRate = 48000;

// The slots of time a picture is taken in: one each `every` of the game's
// frames.
class PictureClock {
 public:
  void set_every(int every) { every_ = every < 1 ? 1 : every; }
  int every() const { return every_; }
  // Whether a picture is due `ns` after the clip began: once a slot.
  bool due(std::uint64_t ns);
  // A slot's length.
  double slot_ns() const { return 1e9 * every_ / kGameRate; }

 private:
  int every_ = 1;
  std::uint64_t last_slot_ = ~std::uint64_t{0};
};

// The sound beside the pictures: each piece of the game's sound is placed
// where it was played, by the clock. Pieces come about as fast as they are
// played; where they fall behind (a pause, a slow computer) silence fills
// the gap, and where they come too fast, what is ahead is left out.
class SoundTimeline {
 public:
  // The most the sound may be behind the clock, or ahead of it, before it
  // is set right: more than the gap between two of the game's frames, so
  // that steady sound is never touched.
  static constexpr std::uint64_t kMostBehind = kSoundRate * 6 / 100;  // 60 ms.
  static constexpr std::uint64_t kMostAhead = kSoundRate / 10;        // 100 ms.

  struct Fit {
    std::size_t silence = 0;  // Samples of silence before the piece.
    std::size_t skip = 0;     // Samples of the piece's start left out.
  };
  // A piece of `frames` samples (each both channels), played up to `ns`
  // after the clip began.
  Fit fit(std::uint64_t ns, std::size_t frames);
  // The silence to add so that the sound reaches `ns` (at the clip's end).
  std::size_t silence_until(std::uint64_t ns);
  std::uint64_t written() const { return written_; }

 private:
  std::uint64_t written_ = 0;
};

// What is given up, a step at a time, when the encoder falls behind (a
// picture had to be left out): first a faster setting of the encoder, then
// fewer pictures a second (30, 20, 15). The game is never slowed for it.
class EncodeLadder {
 public:
  static constexpr int kTop = 4;
  // At least this long between two steps, so that one slow moment (the
  // disk, another program) does not take them all.
  static constexpr std::uint64_t kStepGapNs = 2'000'000'000ull;

  int level() const { return level_; }
  // Added to the encoder's speed (VP9's cpu-used).
  int speed_boost() const { return level_ >= 1 ? 1 : 0; }
  // A picture each this many of the game's frames.
  int every() const { return level_ <= 1 ? 1 : level_; }
  // The encoder fell behind `ns` after the clip began; true if a step was
  // taken (then describe() says to what).
  bool behind(std::uint64_t ns);
  std::string describe() const;

 private:
  int level_ = 0;
  bool stepped_ = false;
  std::uint64_t stepped_at_ = 0;
};

// The video's size for a window's picture: the same, made even; or half
// of it each way (four pixels averaged into one) while it is taller than
// 1080 pixels (Normal) or 2160 (High).
struct ClipSize {
  int width = 0, height = 0;
  bool halved = false;
};
ClipSize clip_size(int window_width, int window_height, bool high);
// The pictures' bit rate in kbit/s for that size and rate.
int picture_kbps(int width, int height, int every, bool high);
// The sound's bit rate in bit/s.
inline int sound_bps(bool high) { return high ? 192000 : 128000; }

// "Silver Dawn 2026-12-27 20-15-03.webm" (no colons: Windows has none in
// names).
std::string clip_file_name(const std::tm& time);
// That name in `folder`, with " (2)", " (3)" … where a file has it.
std::filesystem::path free_clip_path(const std::filesystem::path& folder, const std::tm& time);
// "0:42", "12:05", "1:02:03".
std::string clip_time(std::uint64_t ns);

// The picture's colours as bytes in memory: where red, green and blue are
// in each pixel's four.
struct PixelOrder {
  int r = 0, g = 1, b = 2;
};
// A picture of RGBx pixels (`stride` bytes a row) as YUV 4:2:0, BT.709 in
// the studio range: `width` by `height` (even), from the picture's top
// left; with `halve`, each output pixel the average of two by two.
void to_i420(const std::uint8_t* pixels, std::ptrdiff_t stride, PixelOrder order, bool halve, int width, int height,
             std::uint8_t* y, int y_stride, std::uint8_t* u, int u_stride, std::uint8_t* v, int v_stride);

}  // namespace bd::media
