// The game's sound made longer without being made lower: a time stretch.
//
// When the game runs slower than the console for a while, its sound comes
// slower than the device plays it (rate_control.h). Played slower to fill
// the time, it was also lower, by as much: at 85 % a tone fell by nearly
// three semitones, and the music was heard to slow down and drop. Here the
// sound is cut into overlapping pieces (kWindow frames, each the half of
// the one before moved on by kHop) taken from the sound a little more
// slowly than they are laid down; each piece is taken where it best goes
// on from the last (within kSearch frames of its place, by the closeness of
// their waves), so that the waves meet and no beat is heard. The pitch
// stays; only the time is longer. (The method is known as WSOLA.)
//
// At 1 nothing is changed: the sound is handed on as it came, sample for
// sample. Into a stretch and out of it there is no seam: the first piece
// goes on from the sound handed on before it, and after the last, the
// sound is handed on again from where that piece would go on.
//
// Stereo, interleaved left, right, 48,000 frames a second (mixer.h). No
// device here: the caller passes the result on (app/audio_out).
#pragma once

#include <cstddef>
#include <vector>

namespace bd::audio {

class TimeStretch {
 public:
  static constexpr std::size_t kWindow = 1024;  // Frames of a piece (21 ms).
  static constexpr std::size_t kHop = kWindow / 2;
  static constexpr std::size_t kSearch = 256;   // Frames either way a piece may be taken from.
  static constexpr double kLeast = 0.5;         // The most it stretches: twice as long.

  TimeStretch();

  // A frame's sound (interleaved), and how fast it is to be played: 1 as
  // it is, below 1 longer by 1 / `ratio` (held to kLeast; above 1 as 1).
  // The sound to play now goes to the end of `out`. While stretching, a
  // little of it is held back (up to kWindow + kSearch frames), and given
  // out once the stretch ends.
  void process(const float* samples, std::size_t frames, double ratio, std::vector<float>& out);
  // Back to the start: what is held back is dropped (as after a pause).
  void reset();
  bool stretching() const { return stretching_; }
  // Frames held back now: taken in, not yet given out.
  std::size_t held() const { return in_.size() / 2 > last_ ? in_.size() / 2 - last_ : 0; }

 private:
  // The piece's best place near `at` (frames in in_): where its first half
  // is most like the sound that would go on from the last piece.
  std::size_t best_place(std::size_t at, std::size_t natural) const;
  void drop_used();

  std::vector<float> window_;  // Hann, kWindow long: two halves overlapped sum to 1.
  std::vector<float> in_;      // Sound not yet used up, interleaved.
  std::vector<float> tail_;    // The last piece's second half, windowed (kHop frames).
  std::size_t start_ = 0;      // Frames of in_ before this are used up.
  double place_ = 0;           // Where the next piece is meant to be taken from (in in_).
  std::size_t last_ = 0;       // Where the last piece was taken from (in in_).
  bool stretching_ = false;
};

}  // namespace bd::audio
