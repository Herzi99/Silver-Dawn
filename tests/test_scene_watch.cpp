// Watching a scene of the story for a recording (game/scene_watch.h): the
// title gone through, the scene's start and end, and the text boxes read at
// a reading pace; and the probe of the field's control, on a main memory
// laid out as each release has it.
#include <cstdint>
#include <unordered_map>
#include <vector>

#include "game/scene_watch.h"
#include "game/stick_walk.h"
#include "test.h"

namespace {

using bd::game::ControlProbe;
using bd::game::SceneWatch;
using bd::game::StickWalk;

class Memory : public bd::game::GuestMemory {
 public:
  std::uint32_t read32(std::uint32_t address) const override {
    const auto i = words.find(address);
    return i == words.end() ? 0 : i->second;
  }
  void write32(std::uint32_t address, std::uint32_t value) override { words[address] = value; }
  std::unordered_map<std::uint32_t, std::uint32_t> words;
};

constexpr std::uint32_t kControl = 0x02260788, kCharacter = 0x022f4ac4;

// The field of a release: its scene's control object and character 0.
Memory field(std::uint32_t code, const bd::game::GameAddresses& game) {
  Memory m;
  m.words[bd::game::kGameCodeAddress] = code;
  m.words[game.scene_pointer] = kControl;
  m.words[kControl] = game.field_tables[0];
  m.words[game.characters] = kCharacter;
  return m;
}

// The field's control function as the game runs it: the pace down by its
// decay.
void control_runs(Memory& m) {
  m.words[kControl + StickWalk::kPaceOffset] -= StickWalk::kPaceDecay;
}

// Runs the watch through frames with these inputs; returns the frames in
// which A was pressed first (a press is held for kPressFrames).
struct Run {
  SceneWatch watch;
  std::uint64_t now = 0;
  std::vector<std::uint64_t> a_pressed, start_pressed;
  std::uint32_t last = 0;
  bool logo = false;  // The company's logo and the opening: a field, no title yet.
  int area = 23;      // The game's place.
  explicit Run(const SceneWatch::Options& o) : watch(o) {}
  void frames(int n, bool on_field, bool control, bool text) {
    for (int i = 0; i < n; ++i) {
      // Before the field: the title, unless told otherwise.
      const std::uint32_t b = watch.frame({++now, on_field, control, text, !on_field && !logo, area});
      if ((b & SceneWatch::kA) != 0 && (last & SceneWatch::kA) == 0) a_pressed.push_back(now);
      if ((b & SceneWatch::kStart) != 0 && (last & SceneWatch::kStart) == 0) start_pressed.push_back(now);
      last = b;
    }
  }
};

}  // namespace

TEST(control_probe_sees_the_field_and_its_control_in_both_releases) {
  for (const auto& [code, game] : {std::pair{bd::game::kEuropeCode, bd::game::kEuropeGame},
                                   std::pair{bd::game::kUsaCode, bd::game::kUsaGame}}) {
    Memory m = field(code, game);
    ControlProbe probe;
    m.words[game.state + ControlProbe::kAreaOffset] = 0x00010016;  // Place 22 (and the entrance after it).
    ControlProbe::Seen seen = probe.frame(m);
    CHECK(seen.on_field);
    CHECK(seen.area == 22);
    CHECK(!seen.control_ran);  // Nothing written before: not known yet.
    CHECK(m.words[kControl + StickWalk::kPaceOffset] == static_cast<std::uint32_t>(StickWalk::kPadPace));
    control_runs(m);
    CHECK(probe.frame(m).control_ran);
    // A scene: the function does not run.
    CHECK(!probe.frame(m).control_ran);
    // The control of another kind (a scene's): still the field, no control.
    m.words[game.state + StickWalk::kModeOffset] = StickWalk::kOtherMode;
    seen = probe.frame(m);
    CHECK(seen.on_field);
    CHECK(!seen.control_ran);
    // No party's character (no saved game loaded): not the field.
    m.words[game.characters] = 0;
    CHECK(!probe.frame(m).on_field);
    m.words[game.characters] = kCharacter;
    // The scene object on the heap's added memory (game/heap_extension.h).
    m.words[game.scene_pointer] = 0x02812340;
    m.words[0x02812340] = game.field_tables[1];
    CHECK(probe.frame(m).on_field);
    m.words[game.scene_pointer] = kControl;
    // Another scene (the title, a battle): no field.
    m.words[kControl] = 0x02100000;
    CHECK(!probe.frame(m).on_field);
  }
  // Another game: nothing.
  Memory other = field(0x12345678, bd::game::kEuropeGame);
  ControlProbe probe;
  CHECK(!probe.frame(other).on_field);
}

TEST(scene_watch_goes_through_the_title_with_start_then_a) {
  Run r{SceneWatch::Options{}};
  r.frames(1000, false, false, false);
  REQUIRE(r.start_pressed.size() == 1);
  CHECK(r.start_pressed[0] == SceneWatch::kTitleFrom);
  REQUIRE(r.a_pressed.size() == 4);
  CHECK(r.a_pressed[0] == SceneWatch::kTitleFrom + SceneWatch::kTitleEvery);
  CHECK(!r.watch.recording());
  // The field: recording once it has been there a few frames, no more
  // presses of the title.
  r.frames(SceneWatch::kFieldFrames - 1, true, false, false);
  CHECK(!r.watch.recording());
  r.frames(1, true, false, false);
  CHECK(r.watch.recording());
  CHECK(r.watch.started() == 1000 + SceneWatch::kFieldFrames);
  CHECK(r.last == 0);
}

TEST(scene_watch_waits_for_the_scenes_place) {
  SceneWatch::Options o;
  o.area = 22;
  Run r{o};
  r.logo = true;  // The title is never told (Title logo on the touch screen off).
  r.area = 1;     // The company's logo and the opening: a field in place 1.
  r.frames(600, true, false, false);
  r.area = 0;     // The title's backdrop.
  r.frames(300, true, false, false);
  CHECK(!r.watch.recording());
  CHECK(r.a_pressed.size() >= 2);  // The title's presses go on.
  r.area = 22;    // The saved game, in the scene's place.
  r.frames(SceneWatch::kFieldFrames, true, false, false);
  CHECK(r.watch.recording());
  CHECK(r.watch.started() == 900 + SceneWatch::kFieldFrames);
}

TEST(scene_watch_takes_the_field_without_a_title_at_last) {
  Run r{SceneWatch::Options{}};
  r.logo = true;  // The title is never told.
  r.frames(static_cast<int>(SceneWatch::kTitleFallback) - 1, true, false, false);
  CHECK(!r.watch.recording());
  r.frames(SceneWatch::kFieldFrames, true, false, false);
  CHECK(r.watch.recording());
}

TEST(scene_watch_waits_for_the_title_before_the_field) {
  Run r{SceneWatch::Options{}};
  r.logo = true;  // Starting: no title yet.
  r.frames(500, false, false, false);
  // The logo and the opening run as a field, before the title.
  r.frames(100, true, false, false);
  CHECK(!r.watch.recording());
  CHECK(!r.start_pressed.empty());  // The title's presses go on.
  r.logo = false;
  r.frames(200, false, false, false);  // The title, its menus.
  r.frames(SceneWatch::kFieldFrames, true, false, false);
  CHECK(r.watch.recording());
  CHECK(r.watch.started() == 800 + SceneWatch::kFieldFrames);
}

TEST(scene_watch_ends_when_the_player_has_control_again) {
  SceneWatch::Options o;
  o.advance_text = false;
  o.through_title = false;
  Run r{o};
  r.frames(5, false, false, false);
  r.frames(SceneWatch::kFieldFrames + 2, true, true, false);  // The field's first frames: control before the scene.
  CHECK(r.watch.recording());
  r.frames(200, true, false, false);  // The scene.
  CHECK(r.watch.scene_seen());
  r.frames(SceneWatch::kControlFrames - 1, true, true, false);
  CHECK(r.watch.end() == SceneWatch::End::None);
  r.frames(1, true, true, false);
  r.frames(SceneWatch::kTailFrames - 1, true, true, false);
  CHECK(r.watch.recording());
  r.frames(1, true, true, false);
  CHECK(r.watch.end() == SceneWatch::End::SceneEnded);
  CHECK(!r.watch.recording());
  CHECK(r.watch.frame({r.now + 1, true, true, false}) == 0);
}

TEST(scene_watch_ends_without_a_scene_and_at_its_limit) {
  SceneWatch::Options o;
  o.through_title = false;
  Run r{o};
  r.frames(SceneWatch::kNoSceneFrames + SceneWatch::kFieldFrames + 2, true, true, false);
  CHECK(r.watch.end() == SceneWatch::End::NoScene);
  CHECK(r.a_pressed.empty());  // Never while the player has control.

  o.most_frames = 100;
  Run limited{o};
  limited.frames(150, true, false, false);
  CHECK(limited.watch.end() == SceneWatch::End::Limit);
}

TEST(scene_watch_reads_a_text_box_for_a_time_by_its_typing) {
  SceneWatch::Options o;
  o.through_title = false;
  o.until_scene_end = false;
  Run r{o};
  r.frames(1, true, false, false);
  r.frames(40, true, false, false);
  // A short message typed in 10 frames, a long one in 70.
  r.frames(10, true, false, true);
  const std::uint64_t short_done = r.now;
  r.frames(600, true, false, false);
  REQUIRE(r.a_pressed.size() >= 1);
  const std::uint64_t short_wait = r.a_pressed[0] - short_done;
  CHECK(short_wait >= SceneWatch::kLeastRead);
  r.a_pressed.clear();
  r.frames(70, true, false, true);
  const std::uint64_t long_done = r.now;
  r.frames(600, true, false, false);
  REQUIRE(r.a_pressed.size() >= 1);
  const std::uint64_t long_wait = r.a_pressed[0] - long_done;
  CHECK(long_wait > short_wait);
  CHECK(long_wait <= static_cast<std::uint64_t>(SceneWatch::kMostRead) + 1);
  // Nothing new after the press: a nudge only after kNudgeFrames.
  r.a_pressed.clear();
  r.frames(SceneWatch::kNudgeFrames + 10, true, false, false);
  CHECK(r.a_pressed.size() == 1);
}

TEST(scene_watch_presses_no_a_while_the_text_is_typed) {
  SceneWatch::Options o;
  o.through_title = false;
  o.until_scene_end = false;
  Run r{o};
  r.frames(1, true, false, false);
  r.frames(300, true, false, true);  // Typing (or anything changing) all along.
  CHECK(r.a_pressed.empty());
}
