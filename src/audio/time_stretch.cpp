#include "audio/time_stretch.h"

#include <algorithm>
#include <cmath>

namespace bd::audio {

TimeStretch::TimeStretch() : window_(kWindow), tail_(kHop * 2, 0.0f) {
  // Periodic Hann: w(i) + w(i + kHop) = 1, so two halves laid over each
  // other give the sound back as it was.
  const double pi = std::acos(-1.0);
  for (std::size_t i = 0; i < kWindow; ++i)
    window_[i] = static_cast<float>(0.5 - 0.5 * std::cos(2 * pi * static_cast<double>(i) / kWindow));
}

void TimeStretch::reset() {
  in_.clear();
  start_ = 0;
  place_ = 0;
  last_ = 0;
  stretching_ = false;
  std::fill(tail_.begin(), tail_.end(), 0.0f);
}

std::size_t TimeStretch::best_place(std::size_t at, std::size_t natural) const {
  // The two channels together; the sound that would go on from the last
  // piece is the one to match.
  const auto mono = [&](std::size_t frame) { return in_[frame * 2] + in_[frame * 2 + 1]; };
  const std::size_t from = at > start_ + kSearch ? at - kSearch : start_;
  const std::size_t to = at + kSearch;
  double reference = 0;
  for (std::size_t i = 0; i < kHop; ++i) reference += static_cast<double>(mono(natural + i)) * mono(natural + i);
  if (reference < 1e-9) return at;  // Silence: any place goes on as well.
  const auto score = [&](std::size_t c) {
    double dot = 0, energy = 0;
    for (std::size_t i = 0; i < kHop; i += 2) {
      const double v = mono(c + i);
      dot += v * mono(natural + i);
      energy += v * v;
    }
    return energy < 1e-12 ? -1e30 : dot / std::sqrt(energy);
  };
  // Every 4th place first, then the places next to the best.
  std::size_t best = at;
  double best_score = score(at);
  for (std::size_t c = from; c <= to; c += 4) {
    const double s = score(c);
    if (s > best_score) best_score = s, best = c;
  }
  const std::size_t near_from = best > from + 3 ? best - 3 : from;
  for (std::size_t c = near_from; c <= std::min(best + 3, to); ++c) {
    const double s = score(c);
    if (s > best_score) best_score = s, best = c;
  }
  return best;
}

void TimeStretch::drop_used() {
  // Nothing before the next search's first place is needed again.
  const std::size_t needed = std::min(last_, static_cast<std::size_t>(place_));
  start_ = std::max(start_, needed > kSearch ? needed - kSearch : 0);
  if (start_ >= 4 * kWindow) {
    in_.erase(in_.begin(), in_.begin() + static_cast<std::ptrdiff_t>(start_ * 2));
    last_ -= start_;
    place_ -= static_cast<double>(start_);
    start_ = 0;
  }
}

void TimeStretch::process(const float* samples, std::size_t frames, double ratio, std::vector<float>& out) {
  const bool wanted = ratio < 1.0 - 1e-6;
  if (!wanted && !stretching_) {
    out.insert(out.end(), samples, samples + frames * 2);
    return;
  }
  in_.insert(in_.end(), samples, samples + frames * 2);
  if (!wanted) {
    // Out of the stretch: the last piece's second half was laid over the
    // sound that goes on from it, which is that sound, windowed; with the
    // window's other half it is that sound whole. So from there on, as it
    // came, and nothing more held back.
    out.insert(out.end(), in_.begin() + static_cast<std::ptrdiff_t>(last_ * 2), in_.end());
    in_.clear();
    start_ = last_ = 0;
    place_ = 0;
    stretching_ = false;
    return;
  }
  ratio = std::max(ratio, kLeast);
  if (!stretching_) {
    // Into the stretch, from the sound handed on so far: as if a piece had
    // ended where the new sound starts, so that the first goes on from it.
    stretching_ = true;
    start_ = last_ = 0;
    place_ = 0;
    tail_.assign(kHop * 2, 0.0f);
    for (std::size_t i = 0; i < kHop && i < frames; ++i)
      for (std::size_t c = 0; c < 2; ++c) tail_[i * 2 + c] = window_[kHop + i] * in_[i * 2 + c];
    if (frames < kHop) {
      // Too little to start from: handed on as it is, the stretch begins
      // with the next frame.
      out.insert(out.end(), in_.begin(), in_.end());
      in_.clear();
      stretching_ = false;
      return;
    }
  }
  for (;;) {
    const std::size_t have = in_.size() / 2;
    const auto at = static_cast<std::size_t>(std::lround(place_));
    // The farthest a piece may reach: its whole window from the last place
    // searched, and the sound it is matched against.
    if (at + kSearch + kWindow > have || last_ + kHop > have) break;
    const std::size_t piece = best_place(std::max(at, start_), last_);
    for (std::size_t i = 0; i < kHop; ++i)
      for (std::size_t c = 0; c < 2; ++c) {
        out.push_back(tail_[i * 2 + c] + window_[i] * in_[(piece + i) * 2 + c]);
        tail_[i * 2 + c] = window_[kHop + i] * in_[(piece + kHop + i) * 2 + c];
      }
    // The sound would go on from the piece's second half; the next piece
    // is meant to be taken a little less than a hop further on.
    last_ = piece + kHop;
    place_ += static_cast<double>(kHop) * ratio;
    drop_used();
  }
}

}  // namespace bd::audio
