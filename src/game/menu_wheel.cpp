#include "game/menu_wheel.h"

#include <algorithm>
#include <cmath>
#include <utility>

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

std::uint32_t MenuWheel::scene_table(const GuestMemory& memory) {
  const Addresses* at = for_release(release_of(memory), kEurope, kUsa);
  if (at == nullptr) return 0;
  const std::uint32_t scene = memory.read32(at->scene_pointer);
  if (!((scene >= 0x02000000u && scene < 0x02400000u) || (scene >= 0x02800000u && scene < 0x02E00000u))) return 0;
  return memory.read32(scene);
}

std::uint32_t MenuWheel::next_button(const GuestMemory& memory) {
  const Addresses* at = for_release(release_of(memory), kEurope, kUsa);
  if (at == nullptr) return kDown;
  const std::uint32_t scene = memory.read32(at->scene_pointer);
  if (!((scene >= 0x02000000u && scene < 0x02400000u) || (scene >= 0x02800000u && scene < 0x02E00000u))) return kDown;
  const std::uint32_t table = memory.read32(scene);
  const auto in = [&](const auto& tables) { return std::find(tables.begin(), tables.end(), table) != tables.end(); };
  return in(at->row_tables) || in(at->shop_tables) ? kRight : kDown;
}

std::uint32_t MenuWheel::clicks(bool on, bool menu, bool on_own, Mouse button) {
  if (!on || !menu || on_own) return 0;
  return button == Mouse::Left ? kA : kB;
}

std::uint32_t MenuWheel::frame(const GuestMemory& memory, std::uint32_t held, int turns, bool allowed, bool close,
                               std::uint32_t click, bool free) {
  began_ = 0;
  began_click_ = false;
  if (close && allowed) closing_ = true;
  if (click != 0) clicking_ = click;
  const Shown now = !allowed ? Shown::Other : free ? Shown::Field : shown(memory);
  // A shop's screens, or a question, from the field: the game's menu too.
  if (allowed && now == Shown::Other) {
    const std::uint32_t table = scene_table(memory);
    if (const Addresses* at = for_release(release_of(memory), kEurope, kUsa); at != nullptr && table != 0)
      if (std::find(at->shop_tables.begin(), at->shop_tables.end(), table) != at->shop_tables.end() ||
          table == at->row_tables.back())
        in_menu_ = true;
  }
  // A click is a button in a battle, and in the menu once it has opened
  // (while X opens it the field is still shown: a click is a touch there).
  menu_shown_ = !allowed || now == Shown::Page || now == Shown::Turning ||
                (now == Shown::Other && in_menu_ && opening_left_ == 0);
  confirms_beside_ = menu_shown_ && (now != Shown::Other || !allowed || next_button(memory) == kRight);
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
  const auto click_press = [&] {
    began_click_ = true;
    return press(std::exchange(clicking_, 0));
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
    if (clicking_ != 0) return click_press();
    return held;
  }
  switch (now) {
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
      // A click: A opens the page, B closes the menu.
      if (clicking_ != 0) return click_press();
      return held;
    case Shown::Turning:
      // The bar is going to the next page: the turns (and a press, and a
      // click) wait for it.
      in_menu_ = true;
      return held;
    case Shown::Field:
      closing_ = false;  // Pressed on the field: nothing to close.
      clicking_ = 0;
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
      if (clicking_ != 0) return click_press();
      return held;
  }
  // Opening the menu (the field is still shown at first), or somewhere the
  // wheel does nothing: no turn is kept.
  if (opening_left_ > 0) --opening_left_;
  waiting_ = 0;
  closing_ = false;
  clicking_ = 0;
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
