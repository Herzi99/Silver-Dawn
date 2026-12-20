// The enemies of a battle in Golden Sun: Dark Dawn, for their HP bars
// (Settings, Quality of life).
//
// In a battle the game keeps a record of kRecordSize bytes for each enemy, in
// an array at kFirstRecord in main memory: the name, UTF-16, up to 20
// characters, at 0; the level at kLevel, the most HP at kMostHp and the HP
// now at kHp (16-bit each). A slot not in use is zero. Found in a battle
// against a Ratte (35 HP) and a Drohne (46 HP), which took 20 damage: its
// record said 26 then.
//
// The addresses are those of the European release (game code BO5P, ROM
// version 0); for another, nothing is read.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "game/opening_skip.h"

namespace bd::game {

struct BattleEnemy {
  std::string name;  // UTF-8.
  std::uint32_t id = 0;  // The enemy's number in the game's table of enemies.
  int level = 0;
  int hp = 0;
  int most_hp = 0;
};

class BattleEnemies {
 public:
  static constexpr std::uint32_t kGameCodeAddress = 0x027FFE0C, kGameCode = 0x50354F42;  // "BO5P".
  static constexpr std::uint32_t kVersionWord = 0x027FFE1C;
  // The slots looked at: two before the first enemy seen, and five after.
  static constexpr std::uint32_t kFirstRecord = 0x02160F34;
  static constexpr std::uint32_t kRecordSize = 0x194;
  static constexpr int kSlots = 8;
  // kId: the enemy's number in the game's enemy table (a Ratte, number 34,
  // had 34 there).
  static constexpr std::uint32_t kId = 0x134, kLevel = 0x28, kMostHp = 0x2A, kHp = 0x52;
  static constexpr int kNameLength = 20;

  // The enemies in their records now, in the order of their slots; a slot
  // that does not look like an enemy (no name, a level or HP out of range)
  // is left out. Empty for another release.
  static std::vector<BattleEnemy> read(const GuestMemory& memory);

  // One record at `at`, or false where it is not an enemy's.
  static bool read_record(const GuestMemory& memory, std::uint32_t at, BattleEnemy& out);
};

}  // namespace bd::game
