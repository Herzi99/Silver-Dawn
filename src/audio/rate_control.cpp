#include "audio/rate_control.h"

#include <algorithm>

namespace bd::audio {

double RateControl::frame(std::size_t queued, std::size_t added, double seconds) {
  if (seconds > 0 && seconds <= kLongest) {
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
  }
  // Played as fast as sound comes, where that is slower than the rate.
  const double base = std::clamp(supply_, kSlowest, 1.0);
  // And kept near the target queue.
  const double target = static_cast<double>(target_);
  const double off = target > 0 ? (static_cast<double>(queued) - target) / target : 0.0;
  double wanted = base * (1.0 + std::clamp(off * kFine, -kFine, kFine));
  // Below half the target: slower still, the more the lower.
  if (off < -0.5) wanted *= 1.0 - kCatch * std::min((-off - 0.5) * 2, 1.0);
  const double step = seconds > 0 ? std::min(seconds / kSmoothing, 1.0) : 0.0;
  speed_ += (wanted - speed_) * step;
  return speed_;
}

}  // namespace bd::audio
