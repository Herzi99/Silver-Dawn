#include "game/menu_wheel.h"

#include <algorithm>
#include <cmath>

namespace bd::game {

MenuWheel::Shown MenuWheel::shown(const GuestMemory& memory) {
  const Addresses* at = for_release(release_of(memory), kEurope, kUsa);
  if (at == nullptr) return Shown::Other;
  const std::uint32_t scene = memory.read32(at->scene_pointer);
  // The scene is on the game's heap: in main memory, or in the memory added
  // to it (game/heap_extension.h).
  if (!((scene >= 0x02000000u && scene < 0x02400000u) || (scene >= 0x02800000u && scene < 0x02E00000u)))
    return Shown::Other;
  const std::uint32_t table = memory.read32(scene);
  if (std::find(at->field_tables.begin(), at->field_tables.end(), table) != at->field_tables.end()) return Shown::Field;
  if (std::find(at->page_tables.begin(), at->page_tables.end(), table) != at->page_tables.end()) return Shown::Page;
  if (table == at->turning_table) return Shown::Turning;
  return Shown::Other;
}

std::uint32_t MenuWheel::next_button(const GuestMemory& memory) {
  const Addresses* at = for_release(release_of(memory), kEurope, kUsa);
  if (at == nullptr) return kDown;
  const std::uint32_t scene = memory.read32(at->scene_pointer);
  if (!((scene >= 0x02000000u && scene < 0x02400000u) || (scene >= 0x02800000u && scene < 0x02E00000u))) return kDown;
  const std::uint32_t table = memory.read32(scene);
  return std::find(at->row_tables.begin(), at->row_tables.end(), table) != at->row_tables.end() ? kRight : kDown;
}

std::uint32_t MenuWheel::frame(const GuestMemory& memory, std::uint32_t held, int turns, bool allowed, bool close) {
  began_ = 0;
  if (close && allowed) closing_ = true;
  if (!allowed) {
    closing_ = false;
    opening_left_ = 0;
    in_menu_ = false;
  } else if (in_battle_) {
    waiting_ = 0;  // Turns left from the battle do not open the menu after it.
  }
  in_battle_ = !allowed;
  waiting_ = std::clamp(waiting_ + turns, -kMostWaiting, kMostWaiting);
  // A press under way goes on to its end, and is let go before the next.
  if (press_left_ > 0) {
    --press_left_;
    return held | pressing_;
  }
  if (gap_left_ > 0) {
    --gap_left_;
    return held & ~pressing_;
  }
  pressing_ = 0;
  const auto press = [&](std::uint32_t button) {
    pressing_ = began_ = button;
    press_left_ = kPressFrames - 1;
    gap_left_ = kGapFrames;
    return held | button;
  };
  if (!allowed) {
    // A battle: the turns go through its commands, one press at a time.
    if (waiting_ > 0) {
      --waiting_;
      return press(kRight);
    }
    if (waiting_ < 0) {
      ++waiting_;
      return press(kLeft);
    }
    return held;
  }
  switch (shown(memory)) {
    case Shown::Page:
      opening_left_ = 0;
      in_menu_ = true;
      if (closing_) {
        // B on the bar closes the menu; turns still waiting are dropped.
        closing_ = false;
        waiting_ = 0;
        return press(kB);
      }
      if (waiting_ > 0) {
        --waiting_;
        return press(kRight);
      }
      if (waiting_ < 0) {
        ++waiting_;
        return press(kLeft);
      }
      return held;
    case Shown::Turning:
      // The bar is going to the next page: the turns (and a press) wait for it.
      in_menu_ = true;
      return held;
    case Shown::Field:
      closing_ = false;  // Pressed on the field: nothing to close.
      in_menu_ = false;
      if (opening_left_ > 0) break;
      if (waiting_ != 0) {
        waiting_ = 0;
        opening_left_ = kMostOpeningFrames;
        return press(kX);
      }
      return held;
    case Shown::Other:
      // A page opened from the menu's bar (its lists, a member's status,
      // ...): the turns move its choice, a press each, along a row (Right,
      // Left) or down and up (Down, Up). Anywhere
      // else (the title, the save files' screen, ...) they do nothing.
      // A press of the wheel goes back, as B does.
      if (!in_menu_ || opening_left_ > 0) break;
      if (closing_) {
        closing_ = false;
        waiting_ = 0;
        return press(kB);
      }
      if (waiting_ != 0) {
        const bool row = next_button(memory) == kRight;
        const bool down = waiting_ > 0;
        waiting_ += down ? -1 : 1;
        return press(row ? (down ? kRight : kLeft) : (down ? kDown : kUp));
      }
      return held;
  }
  // Opening the menu (the field is still shown at first), or somewhere the
  // wheel does nothing: no turn is kept.
  if (opening_left_ > 0) --opening_left_;
  waiting_ = 0;
  closing_ = false;
  return held;
}

int MenuWheel::notches(float& rest, float y, bool flipped) {
  rest += flipped ? y : -y;
  // Toward zero: a part of a notch stays for the next.
  const float whole = std::trunc(rest);
  rest -= whole;
  return static_cast<int>(whole);
}

}  // namespace bd::game
