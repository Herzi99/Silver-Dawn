// The game's treasure chests in Golden Sun: Dark Dawn, for the in-game
// menu's treasure tracker.
//
// Nothing about the chests is kept in Silver Dawn: they are read from the
// player's own ROM. Each area's code has a table of event rows of 16 bytes
// (type, id, flag, facing, action, parameter); a chest is a row of type 4
// and action 4 whose parameter holds the chest's story flag (high half) and
// what is in it (low half: an item, or a code of 0xFF0 and up for coins).
// The chests' flags lie in kFirstFlag..kLastFlag; one chest can have rows in
// several tables (the area before and after a story event), so a chest is
// one flag. The story flags themselves are bits in the game's state at
// kFlags (flag n: bit n % 32 of word n / 32), so chests opened before
// Silver Dawn was used, or in a patched game, count too.
//
// The address is that of the European release (game code BO5P, ROM
// version 0); for another, nothing is read.
#pragma once

#include <bitset>
#include <cstdint>
#include <optional>
#include <vector>

#include "core/bytes.h"
#include "game/opening_skip.h"
#include "rom/rom.h"

namespace bd::game {

struct Chest {
  std::uint16_t flag = 0;
  std::uint16_t item = 0;  // 0xFF0 and up: coins.
  bool coins() const { return item >= 0xFF0; }
};

class Treasure {
 public:
  static constexpr std::uint32_t kFlags = 0x0207BD0C;
  static constexpr int kFirstFlag = 0x200, kLastFlag = 0x3FF;
  static constexpr int kCount = kLastFlag - kFirstFlag + 1;
  using Opened = std::bitset<kCount>;  // Bit f - kFirstFlag for flag f.

  // The chest rows in one overlay's contents, in the order they are found.
  static std::vector<Chest> scan(ByteSpan overlay);
  // Every chest of the ROM's area overlays, one for each flag, by flag (which
  // is near enough the order of the story).
  static std::vector<Chest> find(const rom::Rom& rom);

  // The chest flags that are set, or nothing where there is no game yet or
  // it is another release.
  static std::optional<Opened> read(const GuestMemory& memory);
};

}  // namespace bd::game
