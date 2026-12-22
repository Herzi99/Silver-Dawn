// A party of more than eight characters, as a mod can keep it (Silver Dawn).
//
// Golden Sun: Dark Dawn keeps the party's order in its state (+0x2BEE:
// up to eight character numbers 0 to 7, -1 behind them) and the eight
// characters' records there (+0x28, 0x15C bytes each: game/release.h,
// ui/party_view.h). A mod may give the party more members (Silver Dawn
// Story Patch: up to 16, its own characters numbered 10 to 17). Such a mod
// keeps, in main memory at kBlock (the end of the game's heap, which its
// arena then ends before):
//
//   +0x000  "P16S" (kMagic), +0x004 its version (1), +0x008 its own
//           address, +0x00C the address of its records (kBlock + 0x100)
//   +0x010  the whole party's order: up to 16 character numbers (0 to 7
//           the game's, 10 to 17 the mod's), -1 behind them; the first
//           four fight, as in the game's own order
//   +0x100  the records of characters 10 to 17, as the game's (0x15C
//           bytes each); +0x134 the game's character each is based on
//
// The game's own order at +0x2BEE then still holds the game's characters
// of the party, in their order, and nothing else.
//
// Nothing here is used unless the block is there with all four of its
// marks (kMagic, the version, its own address, the records' address):
// with the game as it is, or any other mod, everything reads the game's
// own order and records exactly as before.
#pragma once

#include <cstdint>
#include <functional>
#include <vector>

#include "game/opening_skip.h"
#include "game/release.h"

namespace bd::game {

// A byte of guest memory, through its 32-bit word.
inline std::uint8_t read_guest8(const GuestMemory& memory, std::uint32_t address) {
  return static_cast<std::uint8_t>(memory.read32(address & ~3u) >> ((address & 3) * 8));
}

class PartyExtension {
 public:
  // The block's place: the same in both releases (their heaps end at
  // 0x023E0000).
  static constexpr std::uint32_t kBlockEurope = 0x023DF000, kBlockUsa = 0x023DF000;
  static constexpr std::uint32_t kBlock = kBlockEurope, kMagic = 0x53363150, kVersion = 1;
  static_assert(kBlockEurope == kBlockUsa);
  static constexpr std::uint32_t kOrderOffset = 0x10, kRecordsOffset = 0x100;
  static constexpr int kMostMembers = 16, kFirstOwn = 10, kOwnCount = 8;
  static constexpr std::uint32_t kRecordSize = 0x15C, kBaseOffset = 0x134;
  static constexpr int kGameCharacters = 8;

  // Reads a byte of main memory (any address).
  using Read8 = std::function<std::uint8_t(std::uint32_t)>;

  // Whether the block is there.
  static bool present(const Read8& read);
  static bool present(const GuestMemory& memory);

  // The party in its order: with the block, the whole party (up to 16);
  // else the game's own order (up to eight). Empty if what is there is no
  // party (a number twice, or one no character has).
  static std::vector<int> order(const Read8& read, std::uint32_t state);
  static std::vector<int> order(const GuestMemory& memory, const GameAddresses& game);

  // Whether `who` is a character a party can hold: 0 to 7, and with the
  // block 10 to 17.
  static bool known(int who, bool extended) {
    return (who >= 0 && who < kGameCharacters) || (extended && who >= kFirstOwn && who < kFirstOwn + kOwnCount);
  }

  // Where character `who`'s record is (0 if it has none).
  static std::uint32_t record(std::uint32_t state, int who);

  // The game's character a member looks like: itself for 0 to 7, the one
  // its record names for the mod's (-1 if none).
  static int base(const Read8& read, std::uint32_t state, int who);
};

namespace party_extension_detail {

inline std::uint32_t read32(const PartyExtension::Read8& read, std::uint32_t at) {
  return read(at) | static_cast<std::uint32_t>(read(at + 1)) << 8 | static_cast<std::uint32_t>(read(at + 2)) << 16 |
         static_cast<std::uint32_t>(read(at + 3)) << 24;
}
inline constexpr std::uint32_t kStateRecords = 0x28;

}  // namespace party_extension_detail

inline bool PartyExtension::present(const Read8& read) {
  using party_extension_detail::read32;
  return read32(read, kBlock) == kMagic && read32(read, kBlock + 4) == kVersion && read32(read, kBlock + 8) == kBlock &&
         read32(read, kBlock + 12) == kBlock + kRecordsOffset;
}

inline bool PartyExtension::present(const GuestMemory& memory) {
  return present([&memory](std::uint32_t at) { return read_guest8(memory, at); });
}

inline std::vector<int> PartyExtension::order(const Read8& read, std::uint32_t state) {
  const bool extended = present(read);
  const std::uint32_t at = extended ? kBlock + kOrderOffset : state + GameAddresses::kPartyOrderOffset;
  const int most = extended ? kMostMembers : kGameCharacters;
  std::vector<int> out;
  bool seen[kFirstOwn + kOwnCount] = {};
  for (int i = 0; i < most; ++i) {
    const auto who = static_cast<std::int8_t>(read(at + static_cast<std::uint32_t>(i)));
    if (who < 0) break;
    if (!known(who, extended) || seen[who]) return {};
    seen[who] = true;
    out.push_back(who);
  }
  return out;
}

inline std::vector<int> PartyExtension::order(const GuestMemory& memory, const GameAddresses& game) {
  return order([&memory](std::uint32_t at) { return read_guest8(memory, at); }, game.state);
}

inline std::uint32_t PartyExtension::record(std::uint32_t state, int who) {
  if (who >= 0 && who < kGameCharacters)
    return state + party_extension_detail::kStateRecords + static_cast<std::uint32_t>(who) * kRecordSize;
  if (who >= kFirstOwn && who < kFirstOwn + kOwnCount)
    return kBlock + kRecordsOffset + static_cast<std::uint32_t>(who - kFirstOwn) * kRecordSize;
  return 0;
}

inline int PartyExtension::base(const Read8& read, std::uint32_t state, int who) {
  if (who >= 0 && who < kGameCharacters) return who;
  const std::uint32_t at = record(state, who);
  if (at == 0) return -1;
  const std::uint32_t b = party_extension_detail::read32(read, at + kBaseOffset);
  return b < static_cast<std::uint32_t>(kGameCharacters) ? static_cast<int>(b) : -1;
}

}  // namespace bd::game
