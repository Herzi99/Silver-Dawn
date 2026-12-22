// The small movements of the launcher, the settings and the game's menus:
// a toggle's knob that squashes as it slides, the fill of a button held to
// confirm, the chosen page's pill gliding to the next, placeholders that
// hand over to what they stood for, a button turning into its bar, menus
// growing from what opened them. All of them are made of what is here, so
// that they move alike: values that go from one place to another in a given
// time (Tween), eased in one of two ways, with the durations named below.
//
// Nothing here draws or knows ImGui: the widgets (app/menu_widgets.h) keep
// a state for each of theirs by its ImGui id (States) and step it by the
// time since they last drew it.
//
// "Reduce animations" (Settings, Program), or the computer's own wish for
// less motion: nothing slides, grows or shakes then; what changes, changes
// at once, or fades (fade() keeps its time, travel() has none).
#pragma once

#include <cstddef>
#include <cstdint>
#include <iterator>
#include <unordered_map>

namespace bd::ui::motion {

// How long each movement takes, in seconds.
inline constexpr float kToggle = 0.18f;      // A toggle's knob from one side to the other.
inline constexpr float kHold = 0.8f;         // A button held to confirm, until it fires.
inline constexpr float kHoldDrain = 0.2f;    // Its fill going back when let go too early.
inline constexpr float kHoldHint = 1.6f;     // "Hold to confirm" shown after a click on it.
inline constexpr float kGlide = 0.24f;       // The chosen page's or choice's pill to the next.
inline constexpr float kFade = 0.16f;        // A placeholder to what it stood for; a button to its bar.
inline constexpr float kMenuOpen = 0.15f;    // A popup or menu growing from what opened it,
inline constexpr float kMenuClose = 0.11f;   // and shrinking back.
inline constexpr float kSearch = 0.18f;      // A search field widening when it is used.
inline constexpr float kSuccess = 1.1f;      // The tick after something long went well,
inline constexpr float kShake = 0.42f;       // the shake when it failed.
inline constexpr float kShimmer = 1.3f;      // One sweep of the light over a placeholder.
inline constexpr float kHover = 0.12f;       // A button lighting up under the pointer, and back.
inline constexpr float kPress = 0.09f;       // A button pressed in, and out again.
// The longest step a state takes at once: after a pause (a page whose first
// picture took long to make, the window dragged, a file dialog), a movement
// goes on from about where it was, so that it is still seen.
inline constexpr float kLongestStep = 0.05f;
// A state not drawn for this long, and for so many frames, is forgotten:
// shown again, it starts at rest where it is. Both, so that a single slow
// frame (a page opened that first looks for what it needs) does not.
inline constexpr float kForgetAfter = 1.0f;
inline constexpr int kForgetFrames = 30;

// How a movement goes over its time, `t` from 0 to 1 (clamped).
// Standard: quick at first, settling gently (a cubic ease-out).
float ease(float t);
// Spring: as standard, a little past the end (some 6 %) and back.
float spring(float t);
// Across a movement: 0 at both ends, 1 half-way (how much a knob is
// stretched).
float squash(float t);
// A shake: side to side, dying away; 0 at both ends.
float shake(float t);
// What `amount` of the way from `a` to `b` is.
inline float mix(float a, float b, float amount) { return a + (b - a) * amount; }

// Less motion: from the setting, or the computer's own preference.
void set_reduced(bool reduced);
bool reduced();
// The time of a movement that travels (slides, grows, shakes): none with
// less motion.
float travel(float seconds);
// The time of a fade: kept with less motion, no longer than kFade.
float fade(float seconds);

enum class Curve { Standard, Spring, Linear };

// A value on its way from one place to another, `duration` seconds long.
// It is stepped by the time passed; a new target is gone to from where it
// is now, so that a movement turned round never jumps.
class Tween {
 public:
  Tween() = default;
  explicit Tween(float value) { snap(value); }
  // There at once.
  void snap(float value);
  // On its way to `target` from where it is; a duration of 0 is snap().
  // The same target again changes nothing.
  void go(float target, float duration, Curve curve = Curve::Standard);
  // `dt` seconds later; true while it is still moving.
  bool step(float dt);
  float value() const;
  float target() const { return to_; }
  bool moving() const { return elapsed_ < duration_; }
  // How far along the movement is, 0 to 1 (1 at rest).
  float progress() const;

 private:
  float from_ = 0.0f, to_ = 0.0f;
  float elapsed_ = 0.0f, duration_ = 0.0f;
  Curve curve_ = Curve::Standard;
};

// A button held to confirm: its fill grows while held, and when full it
// fires, once until it is let go. Let go earlier, the fill goes back.
class Hold {
 public:
  // `held` this frame, `dt` seconds since the last: true the frame it fires.
  bool step(bool held, float dt);
  // How full it is, 0 to 1.
  float fill() const { return fill_; }
  // Let go before it fired (a click, not a hold): the frame it happened.
  bool let_go_early() const { return early_; }
  bool fired() const { return fired_; }

 private:
  float fill_ = 0.0f;
  bool fired_ = false;
  bool was_held_ = false;
  bool early_ = false;
};

// Something that ran a while (a build, an update): moving while it runs,
// then for a moment a tick, or a shake, before it is a button again.
class Outcome {
 public:
  enum class Shown { Idle, Running, Success, Failure };
  // What it is now: `running`, or, when it stops, whether it `failed`.
  // The tick and the shake are shown only for a run seen to end.
  void step(bool running, bool failed, float dt);
  // At rest as it is now, without a movement: for one first seen.
  void settle(bool running);
  Shown shown() const { return shown_; }
  // How far the tick or the shake is, 0 to 1.
  float progress() const;
  // From button to bar (0 to 1), and back after the tick or the shake.
  float bar() const { return bar_.value(); }
  bool moving() const;

 private:
  Shown shown_ = Shown::Idle;
  float since_ = 0.0f;
  Tween bar_;
};

// Whether something moved in the frames since the last ask: while it does,
// the window is drawn again at once.
void note_moving();
bool take_moving();

// The states of the widgets of one kind, by their ids: each with when it
// was drawn last, forgotten when not drawn for a while (kForgetAfter).
template <class State>
class States {
 public:
  struct Entry {
    State state{};
    double seen = 0.0;
    int frame = 0;
  };
  // The state of `id` at the time `now` (seconds) in the frame `frame`,
  // and the time passed since it was last drawn (0 for a new one,
  // kLongestStep at most). `fresh`: it is new, to be put at rest where it is.
  State& at(std::uint32_t id, double now, int frame, float& dt, bool& fresh) {
    const auto stale = [&](const Entry& e) { return now - e.seen > kForgetAfter && frame - e.frame > kForgetFrames; };
    if (now - last_sweep_ > kForgetAfter) {
      for (auto i = entries_.begin(); i != entries_.end();) i = stale(i->second) ? entries_.erase(i) : std::next(i);
      last_sweep_ = now;
    }
    auto found = entries_.find(id);
    fresh = found == entries_.end() || stale(found->second);
    if (found == entries_.end()) found = entries_.emplace(id, Entry{}).first;
    Entry& e = found->second;
    if (fresh) e.state = State{};
    dt = fresh ? 0.0f : static_cast<float>(now - e.seen);
    if (dt > kLongestStep) dt = kLongestStep;
    if (dt < 0.0f) dt = 0.0f;
    e.seen = now;
    e.frame = frame;
    return e.state;
  }
  std::size_t size() const { return entries_.size(); }

 private:
  std::unordered_map<std::uint32_t, Entry> entries_;
  double last_sweep_ = 0.0;
};

}  // namespace bd::ui::motion
