// What the side panel shows of the party (Silver Dawn): each member's name,
// level, HP and PP, read from the game's memory as it runs.
//
// Dark Dawn keeps its game state at 0x0207B204 (Europe, BO5P) or 0x0207B144
// (USA, BO5E: game/release.h). In it:
//   +0x0028  the eight playable characters, 0x15C bytes each:
//              +0x00  the name, up to 20 characters of UTF-16, ended by 0
//              +0x28  the level (8 bits)
//              +0x4E  the most HP, +0x50 the most PP (16 bits each)
//              +0x52  the HP, +0x54 the PP (16 bits each)
//   +0x2BEE  the party's order: up to eight character numbers (8 bits),
//            the first four in battle; -1 for none.
// As the game's own code reads them (func_02003ff8, func_02003fc4 and the
// party code in the decompilation).
#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace bd::ui {

struct PartyMember {
  int who = 0;       // The character's number (0 to 7; 10 to 17 in a mod's party of more than eight).
  int face = 0;      // The character it looks like (0 to 7: itself, or the one a mod's member is based on).
  std::string name;  // UTF-8.
  int level = 0;
  int hp = 0, max_hp = 0, pp = 0, max_pp = 0;
};

inline constexpr std::uint32_t kMainRamStart = 0x02000000;

// Where the game's state is in the main RAM (`ram` from kMainRamStart), by
// the release in the cartridge header's copy at its end; 0 for another.
std::uint32_t game_state(std::span<const std::uint8_t> ram);

// The party in its order (its first eight; with a mod's party of more than
// eight, game/party_extension.h, of that whole party), from the main RAM (`ram` from kMainRamStart);
// empty when the game has none yet (the title, a new game's start) or what
// is there does not look like a party.
std::vector<PartyMember> read_party(std::span<const std::uint8_t> ram);

}  // namespace bd::ui
