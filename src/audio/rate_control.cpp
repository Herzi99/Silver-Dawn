#include "audio/rate_control.h"

#include <algorithm>
#include <cmath>

namespace bd::audio {

double RateControl::frame(std::size_t queued, std::size_t added, double seconds) {
  if (seconds > kStall) {
    // A stall: nothing learnt from it, the speed as it should be.
    ++stalls_;
    reset();
  } else if (seconds > 0) {
    // The rate sound comes at: all it brought over the last kWindow
    // seconds, over their time (a frame early or late takes nothing away).
    frames_.push_back({static_cast<double>(added), seconds});
    window_added_ += static_cast<double>(added);
    window_seconds_ += seconds;
    while (frames_.size() > 1 && window_seconds_ - frames_.front().seconds >= kWindow) {
      window_added_ -= frames_.front().added;
      window_seconds_ -= frames_.front().seconds;
      frames_.pop_front();
    }
    supply_ = window_added_ / window_seconds_ / kRate;
    // At speed again: sound came at the rate over the last kRecent seconds.
    double recent_added = 0, recent_seconds = 0;
    for (auto f = frames_.rbegin(); f != frames_.rend() && recent_seconds < kRecent; ++f) {
      recent_added += f->added;
      recent_seconds += f->seconds;
    }
    const bool back = recent_seconds >= kRecent * 0.9 && recent_added / recent_seconds / kRate >= kBackFrom;
    // Stretched only after the game has been slow for kSustain seconds (a
    // whole window measured), deepening slowly; at speed again, at once.
    if (back) slow_for_ = 0;
    else if (window_seconds_ >= kWindow * 0.9 && supply_ < kSlowFrom) slow_for_ += seconds;
    if (slow_for_ == 0) {
      stretch_ = 1;
    } else if (slow_for_ >= kSustain) {
      const double wanted = std::clamp(supply_, kFloor, 1.0);
      stretch_ = wanted < stretch_ ? std::max(wanted, stretch_ - kLowering * seconds) : wanted;
    }
  }
  // Kept near the target queue.
  const double target = static_cast<double>(target_);
  const double off = target > 0 ? (static_cast<double>(queued) - target) / target : 0.0;
  double wanted = stretch_ * (1.0 + std::clamp(off * kFine, -kFine, kFine));
  // Below half the target: a little slower still, the more the lower.
  if (off < -0.5) wanted *= 1.0 - kCatch * std::min((-off - 0.5) * 2, 1.0);
  // Down slowly (the stretch is lowered by itself), up quickly.
  const double smoothing = wanted > speed_ ? kSmoothing / 2 : kSmoothing;
  const double step = seconds <= 0 ? 0.0 : seconds > kStall ? 1.0 : std::min(seconds / smoothing, 1.0);
  speed_ += (wanted - speed_) * step;
  // The stretch's part, smoothed alike; at its value once within a tenth
  // of a percent, so that a stretch that ended ends.
  const double stretch_step = seconds <= 0 ? 0.0 : seconds > kStall ? 1.0
                              : std::min(seconds / (stretch_ > stretched_ ? kSmoothing / 2 : kSmoothing), 1.0);
  stretched_ += (stretch_ - stretched_) * stretch_step;
  if (std::abs(stretched_ - stretch_) < 1e-3) stretched_ = stretch_;
  return speed_;
}

}  // namespace bd::audio
