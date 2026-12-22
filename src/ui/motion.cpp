#include "ui/motion.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <numbers>

namespace bd::ui::motion {
namespace {

std::atomic<bool> g_reduced{false};
std::atomic<bool> g_moving{false};

float clamp01(float t) { return std::clamp(t, 0.0f, 1.0f); }

// The spring's curve before it is made to end at exactly 1: a damped
// swing, some 6 % past the end at its furthest.
float spring_raw(float t) { return 1.0f - std::exp(-6.0f * t) * std::cos(7.0f * t); }

}  // namespace

float ease(float t) {
  const float u = 1.0f - clamp01(t);
  return 1.0f - u * u * u;
}

float spring(float t) {
  t = clamp01(t);
  if (t >= 1.0f) return 1.0f;
  // What is left of the swing at the end is taken off evenly.
  return spring_raw(t) + (1.0f - spring_raw(1.0f)) * t;
}

float squash(float t) { return std::sin(std::numbers::pi_v<float> * clamp01(t)); }

float shake(float t) {
  t = clamp01(t);
  // Three times to each side, smaller each time.
  return std::sin(t * 6.0f * std::numbers::pi_v<float>) * (1.0f - t);
}

void set_reduced(bool reduced) { g_reduced.store(reduced, std::memory_order_relaxed); }
bool reduced() { return g_reduced.load(std::memory_order_relaxed); }

float travel(float seconds) { return reduced() ? 0.0f : seconds; }
float fade(float seconds) { return reduced() ? std::min(seconds, kFade) : seconds; }

void Tween::snap(float value) {
  from_ = to_ = value;
  elapsed_ = duration_ = 0.0f;
}

void Tween::go(float target, float duration, Curve curve) {
  if (target == to_) return;
  if (duration <= 0.0f) {
    snap(target);
    return;
  }
  from_ = value();
  to_ = target;
  elapsed_ = 0.0f;
  duration_ = duration;
  curve_ = curve;
}

bool Tween::step(float dt) {
  if (!moving()) return false;
  elapsed_ = std::min(duration_, elapsed_ + std::max(0.0f, dt));
  if (moving()) note_moving();
  return moving();
}

float Tween::progress() const { return duration_ <= 0.0f ? 1.0f : clamp01(elapsed_ / duration_); }

float Tween::value() const {
  const float t = progress();
  if (t >= 1.0f) return to_;
  const float k = curve_ == Curve::Spring ? spring(t) : curve_ == Curve::Linear ? t : ease(t);
  return mix(from_, to_, k);
}

bool Hold::step(bool held, float dt) {
  dt = std::max(0.0f, dt);
  early_ = false;
  bool fires = false;
  if (held && !fired_) {
    fill_ = std::min(1.0f, fill_ + dt / kHold);
    if (fill_ >= 1.0f) {
      fired_ = true;
      fires = true;
    }
  } else if (!held) {
    if (was_held_ && !fired_) early_ = true;
    if (fired_) {
      // Fired: empty again for the next time.
      fired_ = false;
      fill_ = 0.0f;
    } else {
      fill_ = kHoldDrain <= 0.0f || reduced() ? 0.0f : std::max(0.0f, fill_ - dt / kHoldDrain);
    }
  }
  was_held_ = held;
  if (fill_ > 0.0f && fill_ < 1.0f) note_moving();
  return fires;
}

void Outcome::step(bool running, bool failed, float dt) {
  dt = std::max(0.0f, dt);
  since_ += dt;
  if (running) {
    shown_ = Shown::Running;
    since_ = 0.0f;
    bar_.go(1.0f, fade(kFade));
  } else if (shown_ == Shown::Running) {
    shown_ = failed ? Shown::Failure : Shown::Success;
    since_ = 0.0f;
  } else if ((shown_ == Shown::Success && since_ >= kSuccess) || (shown_ == Shown::Failure && since_ >= kShake)) {
    shown_ = Shown::Idle;
  }
  if (shown_ == Shown::Idle) bar_.go(0.0f, fade(kFade));
  bar_.step(dt);
  if (moving()) note_moving();
}

void Outcome::settle(bool running) {
  shown_ = running ? Shown::Running : Shown::Idle;
  since_ = 0.0f;
  bar_.snap(running ? 1.0f : 0.0f);
}

float Outcome::progress() const {
  if (shown_ == Shown::Success) return clamp01(since_ / kSuccess);
  if (shown_ == Shown::Failure) return clamp01(since_ / kShake);
  return 0.0f;
}

bool Outcome::moving() const { return bar_.moving() || shown_ == Shown::Success || shown_ == Shown::Failure; }

void note_moving() { g_moving.store(true, std::memory_order_relaxed); }
bool take_moving() { return g_moving.exchange(false, std::memory_order_relaxed); }

}  // namespace bd::ui::motion
