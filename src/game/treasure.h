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
// GameAddresses::flags() (game/release.h; flag n: bit n % 32 of word n /
// 32), so chests opened before Silver Dawn was used, or in a patched game,
// count too. In the European and the American release (BO5P and BO5E, ROM
// version 0); for another, nothing is read.
#pragma once

#include <bitset>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/bytes.h"
#include "game/opening_skip.h"
#include "game/release.h"
#include "rom/rom.h"

namespace bd::game {

struct Chest {
  std::uint16_t flag = 0;
  std::uint16_t item = 0;  // 0xFF0 and up: coins.
  std::uint32_t overlay = 0;  // The area code it was found in.
  int place = -1;  // Its place: a number of the game's place names (msg_scenename), or -1.
  bool coins() const { return item >= 0xFF0; }
};

// An area of the game (the number the game's state keeps, as the area
// table has them): its code overlay and its map's folder ("ton_road_1_1"),
// empty for one without a map.
struct AreaMap {
  std::uint32_t overlay = 0;
  std::string folder;
};
inline constexpr std::size_t kAreaCount = 464;
// Every area of the ROM, by number; nothing for another release.
std::vector<AreaMap> area_maps(const rom::Rom& rom);

class Treasure {
 public:
  static constexpr int kFirstFlag = 0x200, kLastFlag = 0x3FF;
  static constexpr int kCount = kLastFlag - kFirstFlag + 1;
  using Opened = std::bitset<kCount>;  // Bit f - kFirstFlag for flag f.

  // The chest rows in one overlay's contents, in the order they are found.
  static std::vector<Chest> scan(ByteSpan overlay);
  // Every chest of the ROM's area overlays, one for each flag, by flag (which
  // is near enough the order of the story), with its place where known.
  static std::vector<Chest> find(const rom::Rom& rom);

  // The place of an area by its map folder's name (as m "ccho_cas_1f1"):
  // its first one or two parts name the place in the game's own files. The
  // number is one of the game's place names (msg_scenename), which it shows
  // over its map; -1 for one not known. kIslandNearTonfon: a place the game
  // has no name for.
  static constexpr int kIslandNearTonfon = 1000;
  static int place_of_folder(std::string_view folder);

  // The chest flags that are set, or nothing where there is no game yet or
  // it is another release.
  static std::optional<Opened> read(const GuestMemory& memory);
};

}  // namespace bd::game
