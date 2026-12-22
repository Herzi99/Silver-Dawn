// The Psynergy wheel on the field (Silver Dawn): the right mouse button,
// held, shows the party's field Psynergy around the mouse, by element; let
// go over one, it is cast.
//
// Golden Sun: Dark Dawn (Europe, BO5P, and USA, BO5E, version 0: the
// addresses in game/release.h), as seen in memory:
//   - an ability's row (game::GameAddresses::abilities): +0x02 the element (0
//     Venus, 1 Mercury, 2 Mars, 3 Jupiter, 4 none), +0x04 the number of its
//     icon (16 bits: its file is that number plus kIconFileBase, the
//     picture data/icon/energy_icon/<name>.bin: 24 by 24 bytes, LZ40
//     compressed, colours from data/stdpalet.bin, 0 clear), +0x06 what it
//     does on the field (0 nothing), +0x09 the PP it costs. The game lists
//     as usable on the field (func_02004124) those whose +0x06 is not 0,
//     and those usable from the menu (flag 0x40: the healing ones); the
//     wheel shows the first kind only, so no healing (that is the quick
//     heal's);
//   - the field's Psynergy shortcuts, L at GameAddresses::shortcut_l() and
//     R four bytes on (shortcut_r()): 32 bits each, the ability's number and
//     0x1000 in the low half, in the high half the number of the character
//     who casts it (kCasterShift). L pressed on the field casts what L holds,
//     as the game does (asking first where its Psynergy asks): the cast
//     (func_02154204) checks that character's PP (func_021545c0) and takes
//     them from that character (func_021548a4), whoever leads; the field's
//     L icon (func_02171b7c) is shown only if that character knows it.
// A cast puts the Psynergy and its caster on L and presses L for
// kPressFrames: L then keeps both, as if the player had put it there in the
// game's menu.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "game/opening_skip.h"

namespace bd::game {

struct WheelPsynergy {
  std::uint16_t id = 0;     // The ability's number.
  int element = 4;          // 0 Venus, 1 Mercury, 2 Mars, 3 Jupiter, 4 none.
  int pp = 0;               // What it costs.
  int icon = -1;            // Its icon's file (kIconFileBase added), -1 for none.
  int caster = -1;          // Who would cast it: the character's number, of those who know it the one with
                            // the most PP (alive and able to pay, if any is).
  int caster_pp = 0, caster_max_pp = 0;
  bool usable = false;      // Someone alive knows it and has its PP.
};

class PsynergyWheel {
 public:
  static constexpr std::uint16_t kShortcutSet = 0x1000;
  static constexpr int kCasterShift = 16;
  static constexpr int kIconFileBase = 366;  // BO5P and BO5E: eng_cure1.bin is file 1442, Cure's icon number 0x434.
  static constexpr std::uint32_t kMaxPp = 0x50;
  static constexpr int kPressFrames = 4;
  static constexpr std::uint32_t kButtonL = 1u << 9;  // L, as a bit of the DS's button register.

  // The field Psynergy the party knows (no healing), each once, in the order
  // of the elements (Venus, Mars, Jupiter, Mercury, as the game's menus have
  // them) and then of the party; empty for another game.
  static std::vector<WheelPsynergy> read(const GuestMemory& memory);

  // Once a frame on the emulation thread: with `cast` (an ability's number,
  // 0 for none) puts it on L, with the caster read() picks for it, and
  // presses L; returns the buttons to hold.
  std::uint32_t frame(GuestMemory& memory, std::uint32_t held, std::uint16_t cast);

  // What the wheel needs to open, each frame: the setting on, the game
  // known, no battle, the game's menu (or a shop, or a question) not open
  // (there a right click is B: game/menu_wheel.h), the field the game's
  // scene, and the field's shortcuts shown on the touch screen (the player
  // free to act).
  struct Readiness {
    bool on = false, known = false, battle = false, menu = false, field = false, shortcuts = false;
  };
  // Why the wheel waits (for the log), or nullptr where it may open.
  static const char* waits(const Readiness& r);
  bool casting() const { return press_ > 0; }

 private:
  int press_ = 0;
};

}  // namespace bd::game
