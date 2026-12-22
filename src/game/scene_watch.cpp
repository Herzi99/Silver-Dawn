#include "game/scene_watch.h"

#include <algorithm>

#include "game/release.h"
#include "game/stick_walk.h"

namespace bd::game {

ControlProbe::Seen ControlProbe::frame(GuestMemory& memory) {
  Seen seen;
  // The field: its control object is the game's scene, and the party's
  // character is there (in a scene of the story too, where the control is
  // of another kind and the probe below finds no object).
  if (const GameAddresses* game = game_addresses(memory)) {
    const auto in_main = [](std::uint32_t a) {
      return a >= OpeningSkip::kMainMemory && a < OpeningSkip::kMainMemory + OpeningSkip::kMainMemorySize && (a & 3) == 0;
    };
    const std::uint32_t scene = memory.read32(game->scene_pointer);
    if (in_main(scene) && game->is_field_table(memory.read32(scene))) {
      const std::uint32_t at = game->state + StickWalk::kCharacterOffset;
      const std::uint32_t number = (memory.read32(at & ~3u) >> ((at & 2) * 8)) & 0xFFFF;
      seen.on_field = number < StickWalk::kCharacterCount && in_main(memory.read32(game->characters + 4 * number));
    }
  }
  // No game: the state's place is 0 at the title (1 in the company's logo
  // and the opening, which run as a field).
  if (const GameAddresses* game = game_addresses(memory)) {
    const std::uint32_t at = game->state + SceneWatch::kAreaOffset;
    seen.no_game = ((memory.read32(at & ~3u) >> ((at & 2) * 8)) & 0xFFFF) == 0;
  }
  const std::uint32_t control = seen.on_field ? StickWalk::field_control(memory) : 0;
  if (control == 0) {
    control_ = 0;
    return seen;
  }
  const std::uint32_t pace = control + StickWalk::kPaceOffset;
  seen.control_ran = control_ == control && static_cast<std::int32_t>(memory.read32(pace)) != StickWalk::kPadPace;
  memory.write32(pace, static_cast<std::uint32_t>(StickWalk::kPadPace));
  control_ = control;
  return seen;
}

std::uint32_t SceneWatch::press(std::uint64_t now, std::uint32_t button) {
  pressed_at_ = now;
  pressed_until_ = now + kPressFrames;
  pressed_button_ = button;
  return button;
}

std::uint32_t SceneWatch::frame(const Frame& f) {
  const std::uint64_t now = f.number;
  if (end_ != End::None) return 0;
  std::uint32_t buttons = now < pressed_until_ ? pressed_button_ : 0;

  if (started_ == 0) {
    if (f.no_game && now >= kTitleFrom) title_seen_ = true;
    field_frames_ = f.on_field ? field_frames_ + 1 : 0;
    if (field_frames_ < kFieldFrames || (options_.through_title && !title_seen_)) {
      if (options_.through_title && buttons == 0 && now >= kTitleFrom && (now - kTitleFrom) % kTitleEvery == 0)
        buttons = press(now, title_presses_++ == 0 ? kStart : kA);
      return buttons;
    }
    // The field is up: the recording begins; no press of the title's goes on.
    started_ = now;
    last_change_ = pressed_at_ = now;
    pressed_until_ = 0;
    return 0;
  }

  if (f.control_ran) {
    ++with_control_;
    without_control_ = 0;
  } else {
    ++without_control_;
    with_control_ = 0;
  }
  if (without_control_ >= kSceneFrames) scene_seen_ = true;
  if (ending_ == End::None && options_.until_scene_end) {
    if (scene_seen_ && with_control_ >= kControlFrames) {
      ending_ = End::SceneEnded;
      ending_at_ = now + kTailFrames;
    } else if (!scene_seen_ && now - started_ >= static_cast<std::uint64_t>(kNoSceneFrames)) {
      ending_ = End::NoScene;
      ending_at_ = now;
    }
  }
  if (ending_ == End::None && options_.most_frames != 0 && now - started_ + 1 >= options_.most_frames) {
    ending_ = End::Limit;
    ending_at_ = now;
  }
  if (ending_ != End::None && now >= ending_at_) {
    end_ = ending_;
    return 0;
  }

  if (f.text_changed) {
    if (!changed_ || now - last_change_ > static_cast<std::uint64_t>(kQuietFrames)) typing_from_ = now;
    last_change_ = now;
    changed_ = true;
  }
  // No press while the player has control, or has had it a moment ago (A
  // would talk to someone), nor while one is held.
  if (!options_.advance_text || ending_ != End::None || without_control_ < 2 || buttons != 0) return buttons;
  const std::uint64_t quiet = now - last_change_;
  if (changed_) {
    if (quiet < static_cast<std::uint64_t>(kQuietFrames)) return buttons;
    const auto typing = static_cast<int>(std::min<std::uint64_t>(last_change_ - typing_from_, 10000));
    const int wait = std::clamp(kReadBase + kReadPerFrame * typing, kLeastRead, kMostRead);
    if (quiet < static_cast<std::uint64_t>(wait)) return buttons;
    changed_ = false;
    ++presses_;
    return press(now, kA);
  }
  if (now - std::max(last_change_, pressed_at_) >= static_cast<std::uint64_t>(kNudgeFrames)) {
    ++presses_;
    return press(now, kA);
  }
  return buttons;
}

}  // namespace bd::game
