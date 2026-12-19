#include <unordered_map>

#include "game/battle_enemies.h"
#include "test.h"

using bd::game::BattleEnemies;

namespace {

class Memory : public bd::game::GuestMemory {
 public:
  std::uint32_t read32(std::uint32_t address) const override {
    const auto i = words.find(address);
    return i == words.end() ? 0 : i->second;
  }
  void write32(std::uint32_t address, std::uint32_t value) override { words[address] = value; }
  void put16(std::uint32_t address, std::uint16_t v) {
    std::uint32_t& w = words[address & ~3u];
    w = (address & 2) != 0 ? (w & 0xFFFF) | (static_cast<std::uint32_t>(v) << 16) : (w & 0xFFFF0000u) | v;
  }
  void record(int slot, const std::u16string& name, int level, int hp, int most) {
    const std::uint32_t at = BattleEnemies::kFirstRecord + static_cast<std::uint32_t>(slot) * BattleEnemies::kRecordSize;
    for (std::size_t i = 0; i < name.size(); ++i) put16(at + 2 * static_cast<std::uint32_t>(i), name[i]);
    put16(at + BattleEnemies::kLevel, static_cast<std::uint16_t>(level));
    put16(at + BattleEnemies::kMostHp, static_cast<std::uint16_t>(most));
    put16(at + BattleEnemies::kHp, static_cast<std::uint16_t>(hp));
  }
  std::unordered_map<std::uint32_t, std::uint32_t> words;
};

}  // namespace

TEST(battle_enemies_reads_the_records_in_use) {
  Memory m;
  m.words[BattleEnemies::kGameCodeAddress] = BattleEnemies::kGameCode;
  m.record(2, u"Ratte", 4, 0, 35);
  m.record(3, u"Drohne", 5, 26, 46);
  m.record(5, u"K\u00e4fer", 7, 12, 30);
  const auto enemies = BattleEnemies::read(m);
  CHECK(enemies.size() == 3);
  CHECK(enemies[0].name == "Ratte" && enemies[0].hp == 0 && enemies[0].most_hp == 35 && enemies[0].level == 4);
  CHECK(enemies[1].name == "Drohne" && enemies[1].hp == 26 && enemies[1].most_hp == 46);
  CHECK(enemies[2].name == "K\xC3\xA4" "fer");
}

TEST(battle_enemies_leaves_out_what_is_no_enemy) {
  Memory m;
  m.words[BattleEnemies::kGameCodeAddress] = BattleEnemies::kGameCode;
  m.record(0, u"Hoch", 4, 50, 35);     // More HP than its most.
  m.record(1, u"Null", 0, 1, 1);       // No level.
  m.record(2, u"\u0001x", 3, 1, 1);    // A control code in the name.
  CHECK(BattleEnemies::read(m).empty());
  m.words[BattleEnemies::kGameCodeAddress] = 0x45354F42;  // "BO5E": not read.
  m.record(3, u"Ratte", 4, 10, 35);
  CHECK(BattleEnemies::read(m).empty());
}
