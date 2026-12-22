// The launcher's and the menus' movements (ui/motion.h): their curves, the
// tween turned round on its way, the hold that fires once, the outcome's
// tick and shake, less motion, and the states forgotten when not drawn.
#include <cmath>

#include "test.h"
#include "ui/motion.h"

namespace motion = bd::ui::motion;

namespace {

bool near(float a, float b, float within = 1e-4f) { return std::fabs(a - b) <= within; }

// Less motion off again at the end of a test that turned it on.
struct Reduced {
  explicit Reduced(bool on) { motion::set_reduced(on); }
  ~Reduced() { motion::set_reduced(false); }
};

}  // namespace

TEST(motion_curves_start_at_0_and_end_at_1) {
  for (float (*curve)(float) : {&motion::ease, &motion::spring}) {
    CHECK(near(curve(0.0f), 0.0f));
    CHECK(near(curve(1.0f), 1.0f));
    CHECK(near(curve(-1.0f), 0.0f));
    CHECK(near(curve(2.0f), 1.0f));
  }
  // The standard ease is quick at first and never goes past the end.
  CHECK(motion::ease(0.25f) > 0.25f);
  float last = 0.0f;
  for (int i = 1; i <= 100; ++i) {
    const float v = motion::ease(static_cast<float>(i) / 100.0f);
    CHECK(v >= last && v <= 1.0f);
    last = v;
  }
}

TEST(motion_spring_goes_a_little_past_the_end) {
  float most = 0.0f;
  for (int i = 0; i <= 1000; ++i) most = std::fmax(most, motion::spring(static_cast<float>(i) / 1000.0f));
  CHECK(most > 1.03f);
  CHECK(most < 1.10f);
}

TEST(motion_squash_and_shake_rest_at_both_ends) {
  CHECK(near(motion::squash(0.0f), 0.0f));
  CHECK(near(motion::squash(0.5f), 1.0f));
  CHECK(near(motion::squash(1.0f), 0.0f));
  CHECK(near(motion::shake(0.0f), 0.0f));
  CHECK(near(motion::shake(1.0f), 0.0f));
  // To both sides, and less at the end than at the start.
  float left = 0.0f, right = 0.0f;
  for (int i = 0; i <= 100; ++i) {
    const float v = motion::shake(static_cast<float>(i) / 100.0f);
    left = std::fmin(left, v);
    right = std::fmax(right, v);
  }
  CHECK(left < -0.3f && right > 0.3f);
  CHECK(std::fabs(motion::shake(1.0f / 12.0f)) > std::fabs(motion::shake(1.0f - 1.0f / 12.0f)));
}

TEST(motion_tween_reaches_its_target_in_its_time) {
  motion::Tween t(0.0f);
  CHECK(!t.moving());
  t.go(10.0f, 0.2f);
  CHECK(t.moving());
  CHECK(near(t.value(), 0.0f));
  t.step(0.1f);
  CHECK(t.value() > 5.0f && t.value() < 10.0f);  // Past half-way at half the time: eased.
  CHECK(t.step(0.05f));
  CHECK(!t.step(0.05f));
  CHECK(near(t.value(), 10.0f));
  CHECK(near(t.progress(), 1.0f));
  // A step back in time, or none, changes nothing.
  t.step(-1.0f);
  CHECK(near(t.value(), 10.0f));
}

TEST(motion_tween_turned_round_goes_on_from_where_it_is) {
  motion::Tween t(0.0f);
  t.go(10.0f, 0.2f);
  t.step(0.05f);
  const float there = t.value();
  t.go(0.0f, 0.2f);
  CHECK(near(t.value(), there));  // No jump.
  t.step(0.2f);
  CHECK(near(t.value(), 0.0f));
  // The same target again does not start it again.
  t.go(5.0f, 0.2f);
  t.step(0.1f);
  const float half = t.value();
  t.go(5.0f, 0.2f);
  CHECK(near(t.value(), half));
  // No time: there at once.
  t.go(-3.0f, 0.0f);
  CHECK(!t.moving());
  CHECK(near(t.value(), -3.0f));
}

TEST(motion_hold_fires_once_when_full) {
  motion::Hold h;
  int fired = 0;
  float time = 0.0f;
  while (time < motion::kHold * 2) {
    if (h.step(true, 1.0f / 60.0f)) ++fired;
    time += 1.0f / 60.0f;
  }
  CHECK(fired == 1);
  CHECK(h.fired());
  // Let go: empty again, and a second hold fires again.
  CHECK(!h.step(false, 1.0f / 60.0f));
  CHECK(!h.let_go_early());
  CHECK(near(h.fill(), 0.0f));
  for (int i = 0; i < 60; ++i)
    if (h.step(true, 1.0f / 60.0f)) ++fired;
  CHECK(fired == 2);
}

TEST(motion_hold_let_go_early_does_not_fire) {
  motion::Hold h;
  for (int i = 0; i < 24; ++i) CHECK(!h.step(true, 1.0f / 60.0f));  // 0.4 s: half full.
  CHECK(h.fill() > 0.45f && h.fill() < 0.55f);
  CHECK(!h.step(false, 1.0f / 60.0f));
  CHECK(h.let_go_early());
  CHECK(h.fill() < 0.5f);
  for (int i = 0; i < 30; ++i) CHECK(!h.step(false, 1.0f / 60.0f));
  CHECK(!h.let_go_early());
  CHECK(near(h.fill(), 0.0f));
  // A long pause between two frames does not fill it at once.
  motion::Hold paused;
  CHECK(!paused.step(true, 0.0f));
}

TEST(motion_outcome_shows_a_tick_or_a_shake_after_a_run) {
  motion::Outcome o;
  o.step(false, false, 0.016f);
  CHECK(o.shown() == motion::Outcome::Shown::Idle);  // Nothing ran: nothing to show.
  o.step(true, false, 0.016f);
  CHECK(o.shown() == motion::Outcome::Shown::Running);
  for (int i = 0; i < 30; ++i) o.step(true, false, 0.016f);
  CHECK(near(o.bar(), 1.0f));
  o.step(false, false, 0.016f);
  CHECK(o.shown() == motion::Outcome::Shown::Success);
  CHECK(o.moving());
  for (int i = 0; i < 200 && o.shown() == motion::Outcome::Shown::Success; ++i) o.step(false, false, 0.016f);
  CHECK(o.shown() == motion::Outcome::Shown::Idle);
  for (int i = 0; i < 30; ++i) o.step(false, false, 0.016f);
  CHECK(near(o.bar(), 0.0f));
  CHECK(!o.moving());
  // A failure shakes, for less time than the tick is shown.
  o.step(true, false, 0.016f);
  o.step(false, true, 0.016f);
  CHECK(o.shown() == motion::Outcome::Shown::Failure);
  CHECK(motion::kShake < motion::kSuccess);
}

TEST(motion_reduced_travels_at_once_and_still_fades) {
  CHECK(near(motion::travel(motion::kGlide), motion::kGlide));
  {
    Reduced on(true);
    CHECK(motion::reduced());
    CHECK(near(motion::travel(motion::kGlide), 0.0f));
    CHECK(near(motion::fade(motion::kFade), motion::kFade));
    CHECK(motion::fade(1.0f) <= motion::kFade);
    motion::Tween t(0.0f);
    t.go(1.0f, motion::travel(motion::kToggle));
    CHECK(!t.moving());
    CHECK(near(t.value(), 1.0f));
    // Held to confirm still needs the hold: it is no movement but a safety.
    motion::Hold h;
    CHECK(!h.step(true, 0.1f));
  }
  CHECK(!motion::reduced());
}

TEST(motion_moving_is_noted_until_asked) {
  motion::take_moving();
  CHECK(!motion::take_moving());
  motion::Tween t(0.0f);
  t.go(1.0f, 0.2f);
  t.step(0.01f);
  CHECK(motion::take_moving());
  CHECK(!motion::take_moving());
  t.step(1.0f);  // The last step: at rest.
  CHECK(!motion::take_moving());
}

TEST(motion_states_are_kept_by_id_and_forgotten_when_not_drawn) {
  motion::States<motion::Tween> states;
  float dt = 0.0f;
  bool fresh = false;
  motion::Tween& a = states.at(1, 10.0, 600, dt, fresh);
  CHECK(fresh);
  CHECK(near(dt, 0.0f));
  a.snap(5.0f);
  motion::Tween& again = states.at(1, 10.016, 601, dt, fresh);
  CHECK(!fresh);
  CHECK(near(dt, 0.016f, 1e-3f));
  CHECK(near(again.value(), 5.0f));
  // A long gap between two frames steps at most kLongestStep.
  states.at(1, 10.5, 602, dt, fresh);
  CHECK(!fresh);
  CHECK(near(dt, motion::kLongestStep));
  states.at(2, 10.5, 602, dt, fresh);
  CHECK(states.size() == 2);
  // Not drawn for longer than kForgetAfter and kForgetFrames: new again,
  // the other one gone.
  motion::Tween& later = states.at(1, 12.0, 700, dt, fresh);
  CHECK(fresh);
  CHECK(near(later.value(), 0.0f));
  CHECK(states.size() == 1);
}

TEST(motion_one_slow_frame_does_not_forget_a_state) {
  // A page whose first picture takes two seconds to make: the pill on its
  // way to it is still on its way after it, a little further.
  motion::States<motion::Tween> states;
  float dt = 0.0f;
  bool fresh = false;
  states.at(7, 3.0, 100, dt, fresh).snap(0.0f);
  states.at(7, 3.016, 101, dt, fresh).go(1.0f, motion::kGlide);
  motion::Tween& t = states.at(7, 5.1, 102, dt, fresh);
  CHECK(!fresh);
  t.step(dt);
  CHECK(t.moving());
  CHECK(t.value() > 0.0f && t.value() < 1.0f);
}
