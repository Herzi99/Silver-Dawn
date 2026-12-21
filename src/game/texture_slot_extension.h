// More room for Golden Sun: Dark Dawn's textures.
//
// The game keeps its textures in three slots of 128 KiB, banks A to C of
// the DS's video memory; bank D, which could be a fourth, it uses for the
// display capture. Its textures go where NITRO-System's frame texture
// memory manager puts them: from five regions, slot 0, the two halves of
// slot 1 (for the index data of compressed textures), slot 2 and slot 3,
// as many as the number of slots it was set up with (slot_count, 3) allow.
// When they are full (big towns, many figures), what does not fit is not
// shown.
//
// Here the manager is given slot 3 as well. The game sets the manager up
// anew for each scene, from overlay 0 (set_up_call: "movs r0, #3; movs r1,
// #1" before the call), so the 3 there becomes a 4; and for the scene now
// shown the number becomes 4 and region 4 is opened, if it is closed. The game writes the textures into it as into
// the others; nds::VideoMemory's extra texture slot keeps them, since no
// bank is there. The manager fills region 4 last, so as long as the three
// slots are enough nothing changes.
//
// A region: 24 bytes, +0 and +4 the free room's ends, +8 open, +0xC
// whether it is half a slot, +0x10 its number (0xFFFF0000 + n), +0x14 where
// it starts in texture memory. The addresses of the European release
// (BO5P, ROM version 0) and of the American (BO5E) are in kEurope and kUsa;
// for another, nothing is done.
#pragma once

#include <cstdint>

#include "game/opening_skip.h"
#include "game/release.h"

namespace bd::game {

class TextureSlotExtension {
 public:
  struct Addresses {
    std::uint32_t slot_count;  // u16.
    std::uint32_t set_up_call;
    std::uint32_t regions;
    constexpr std::uint32_t last_region() const { return regions + 4 * kRegionSize; }
  };
  static constexpr std::uint32_t kRegionSize = 0x18;
  static constexpr Addresses kEurope{0x020FD37C, 0x02149FD0, 0x02078B94};
  static constexpr Addresses kUsa{0x020FD2BC, 0x02149F04, 0x02078AD4};
  static constexpr std::uint32_t kSetUpThree = 0x21012003, kSetUpFour = 0x21012004;  // Two Thumb instructions.
  static constexpr std::uint32_t kOpen = 0x8, kNumber = 0x10, kStart = 0x14;

  enum class Result { NoGame, NotAsExpected, AlreadyThere, Added };

  static Result extend(GuestMemory& memory);
};

}  // namespace bd::game
