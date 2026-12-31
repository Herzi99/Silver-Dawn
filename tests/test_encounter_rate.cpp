#include <unordered_map>

#include "game/encounter_rate.h"
#include "test.h"

using bd::game::EncounterRate;
using Rate = EncounterRate::Rate;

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

std::uint32_t row(std::size_t i) { return EncounterRate::kTablesEurope + static_cast<std::uint32_t>(i) * EncounterRate::kRowSize; }
std::uint16_t rate(const Memory& m, std::size_t i) { return static_cast<std::uint16_t>(m.read32(row(i)) & 0xFFFF); }

// The tables as the game loads them: row i has area i, rate 20 + i (row 0:
// no battles).
void load(Memory& m) {
  m.words[bd::game::kGameCodeAddress] = bd::game::kEuropeCode;
  for (std::size_t i = 0; i < EncounterRate::kRows; ++i) {
    m.words[row(i)] = (static_cast<std::uint32_t>(i) << 16) | (i == 0 ? 0 : 20 + i);
    m.words[row(i) + 4] = 106 | (107u << 16);
  }
}

}  // namespace

TEST(encounter_rate_scales_the_game_rates) {
  CHECK(EncounterRate::scaled(30, Rate::Normal) == 30);
  // The rate is the way between battles: half as often is twice the way.
  CHECK(EncounterRate::scaled(30, Rate::Half) == 60);
  CHECK(EncounterRate::scaled(200, Rate::Half) == 400);  // 16-bit, as the game reads it.
  CHECK(EncounterRate::scaled(40000, Rate::Half) == 0xFFFF);
  CHECK(EncounterRate::scaled(0, Rate::Half) == 0);  // None stays none.
  CHECK(EncounterRate::scaled(30, Rate::Double) == 15);
  CHECK(EncounterRate::scaled(1, Rate::Double) == 1);  // Never 0, which is none.
  CHECK(EncounterRate::scaled(0, Rate::Double) == 0);
  CHECK(EncounterRate::scaled(30, Rate::Off) == 0);
}

TEST(encounter_rate_writes_the_rates_and_gives_the_game_its_own_back) {
  Memory m;
  load(m);
  EncounterRate e;
  e.frame(m, Rate::Normal);
  CHECK(rate(m, 5) == 25 && e.all_own());
  e.frame(m, Rate::Half);
  CHECK(rate(m, 5) == 50 && rate(m, 0) == 0 && (m.read32(row(5)) >> 16) == 5 && !e.all_own());
  e.frame(m, Rate::Half);
  CHECK(rate(m, 5) == 50);  // Not twice again.
  e.frame(m, Rate::Off);
  CHECK(rate(m, 5) == 0 && rate(m, 9) == 0);
  e.frame(m, Rate::Double);
  CHECK(rate(m, 5) == 12);  // From the game's own 25.
  e.frame(m, Rate::Normal);
  CHECK(rate(m, 5) == 25 && rate(m, 100) == 120 && e.all_own());
}

TEST(encounter_rate_takes_rates_loaded_afresh_as_the_games) {
  Memory m;
  load(m);
  EncounterRate e;
  e.frame(m, Rate::Double);
  CHECK(rate(m, 10) == 15);
  load(m);  // The overlay loaded again: the game's own rates.
  e.frame(m, Rate::Double);
  CHECK(rate(m, 10) == 15);  // Halved once, from 30.
  // Gone (another overlay there), then back.
  m.words[row(2) + 4] = 0;
  e.frame(m, Rate::Half);
  CHECK(m.read32(row(2) + 4) == 0 && e.all_own());
  load(m);
  e.frame(m, Rate::Off);
  CHECK(rate(m, 10) == 0);
  e.frame(m, Rate::Normal);
  CHECK(rate(m, 10) == 30);
}

TEST(encounter_rate_writes_nothing_where_the_tables_are_not_the_games) {
  Memory m;
  load(m);
  m.words[bd::game::kGameCodeAddress] = 0x4A354F42;  // "BO5J".
  EncounterRate e;
  e.frame(m, Rate::Off);
  CHECK(rate(m, 10) == 30);
  load(m);
  m.words[row(3)] = 7u << 16;  // Row 3 is another area.
  e.frame(m, Rate::Off);
  CHECK(rate(m, 10) == 30);
}

TEST(encounter_rate_brings_a_battle_for_tests_in_both_releases) {
  Memory m;
  m.words[bd::game::kGameCodeAddress] = bd::game::kEuropeCode;
  const std::uint32_t eu = bd::game::kEuropeGame.state + EncounterRate::kCountOffset;
  m.words[eu] = 1234;
  CHECK(EncounterRate::bring_battle(m) && m.read32(eu) == EncounterRate::kTestCount);
  m.words[eu] = EncounterRate::kTestCount + 77;  // Walked on: left as it is.
  CHECK(EncounterRate::bring_battle(m) && m.read32(eu) == EncounterRate::kTestCount + 77);
  Memory us;
  us.words[bd::game::kGameCodeAddress] = bd::game::kUsaCode;
  CHECK(EncounterRate::bring_battle(us) &&
        us.read32(bd::game::kUsaGame.state + EncounterRate::kCountOffset) == EncounterRate::kTestCount);
  Memory other;
  other.words[bd::game::kGameCodeAddress] = 0x4A354F42;  // "BO5J".
  CHECK(!EncounterRate::bring_battle(other) && other.words.size() == 1);
}
