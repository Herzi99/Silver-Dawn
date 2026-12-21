#include <unordered_map>

#include "game/practice_battle.h"
#include "temp_dir.h"
#include "test.h"

using bd::game::PracticeBattle;
using bd::game::PracticeSetup;

namespace {

class Memory : public bd::game::GuestMemory {
 public:
  std::uint32_t read32(std::uint32_t address) const override {
    const auto i = words.find(address);
    return i == words.end() ? 0 : i->second;
  }
  void write32(std::uint32_t address, std::uint32_t value) override { words[address] = value; }
  std::unordered_map<std::uint32_t, std::uint32_t> words;
};

void flag(Memory& m, std::uint32_t n, bool on, const PracticeBattle::Addresses& at = PracticeBattle::kEurope) {
  std::uint32_t& w = m.words[at.flags + 4 * (n / 32)];
  w = on ? w | (1u << (n % 32)) : w & ~(1u << (n % 32));
}

void battle_code(Memory& m, const PracticeBattle::Addresses& at = PracticeBattle::kEurope) {
  for (std::uint32_t i = 0; i < PracticeBattle::kEnemyCount; ++i) {
    const std::uint32_t row = at.enemies() + i * PracticeBattle::kEnemySize;
    m.words[row] = PracticeBattle::kFirstEnemy + i;
    m.words[row + 4] = 10 | (100u << 16);  // Level 10, 100 HP.
    m.words[row + 0x54] = 50;              // Experience.
  }
  m.words[at.groups() + 4] = PracticeBattle::kNoEnemy;
}

}  // namespace

TEST(practice_battle_checks_the_setup) {
  PracticeSetup s;
  s.enemies = {{34, 9}, {12, 3}, {5, 1}, {40, 1}};
  s.strength = 1000;
  s.party = {0, 0, 3, 9, 1, 2, 4};
  const PracticeSetup c = PracticeBattle::checked(s);
  CHECK(c.enemies.size() == 2);  // 3 + 2 is the most; id 5 is no enemy.
  CHECK(c.enemies[0].count == 3);
  CHECK(c.enemies[1].count == 2);
  CHECK(c.strength == PracticeBattle::kMostStrength);
  CHECK(c.party.size() == 4);
  CHECK(c.party[0] == 0 && c.party[1] == 3);
}

TEST(practice_battle_fills_the_group_and_puts_it_back) {
  // In both releases, each with its own addresses.
  for (const auto& [code, at] : {std::pair{bd::game::kEuropeCode, PracticeBattle::kEurope},
                                 std::pair{bd::game::kUsaCode, PracticeBattle::kUsa}}) {
    Memory m;
    m.words[bd::game::kGameCodeAddress] = code;
    m.words[at.party_order & ~3u] = 0x01000000;  // Party order bytes start at ...F2.
    PracticeBattle p;
    p.set({{{34, 2}}, 200, {}});
    flag(m, PracticeBattle::kFightFlag, true, at);
    p.frame(m, true, {});  // Waits for the battle code.
    battle_code(m, at);
    const std::uint32_t row = at.enemies() + (34 - PracticeBattle::kFirstEnemy) * PracticeBattle::kEnemySize;
    const std::uint32_t group = at.groups() + PracticeBattle::kGroup * PracticeBattle::kGroupSize;
    const std::uint32_t before = m.words[row + 4];
    p.frame(m, false, {});
    CHECK(m.words[group + 4] == (34u | (2u << 16) | (2u << 24)));
    CHECK(m.words[group + 8] == PracticeBattle::kNoEnemy);
    CHECK((m.words[row + 4] & 0xFF) == 20);
    CHECK((m.words[row + 4] >> 16) == 200);
    CHECK(m.words[row + 0x54] == 25);  // A quarter, times 200%.
    CHECK(((m.words[at.flags + 4 * (PracticeBattle::kFightFlag / 32)] >> (PracticeBattle::kFightFlag % 32)) & 1) == 0);
    bd::game::BattleEnemy down;
    down.id = 34;
    p.frame(m, false, {});      // The battle.
    p.frame(m, false, {down});  // Won.
    p.frame(m, true, {down});   // Back on the field, the battle code still there.
    CHECK(m.words[row + 4] == before);
    CHECK(m.words[row + 0x54] == 50);
    CHECK(!p.take_note().empty());
  }
}

TEST(practice_battle_keeps_its_records) {
  bd_test::TempDir dir;
  const std::filesystem::path file = dir.path() / "x.uebung.txt";
  {
    Memory m;
    m.words[bd::game::kGameCodeAddress] = bd::game::kEuropeCode;
    PracticeBattle p;
    p.set_file(file);
    p.set({{{34, 1}}, 250, {}});
    flag(m, PracticeBattle::kFightFlag, true);
    battle_code(m);
    p.frame(m, true, {});
    p.frame(m, true, {});
    bd::game::BattleEnemy down;
    down.id = 34;
    for (int i = 0; i < 5; ++i) p.frame(m, false, {down});
    p.frame(m, true, {down});
  }
  PracticeBattle q;
  q.set_file(file);
  const PracticeBattle::Records r = q.records();
  CHECK(r.beaten.at(34) == 250);
  CHECK(r.rewarded.at(34));
  CHECK(r.fastest.at("34x1@250") == 4);  // The first frame off the field starts it.
}
