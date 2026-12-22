#include <unordered_map>

#include "game/party_extension.h"
#include "game/psynergy_wheel.h"
#include "game/quick_heal.h"
#include "test.h"

using bd::game::PartyExtension;
using bd::game::QuickHeal;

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

void put8(Memory& m, std::uint32_t a, std::uint8_t v) {
  const std::uint32_t w = m.read32(a & ~3u), s = (a & 3) * 8;
  m.write32(a & ~3u, (w & ~(0xFFu << s)) | (std::uint32_t{v} << s));
}

void put_order(Memory& m, std::uint32_t at, std::vector<int> who, int most) {
  for (int i = 0; i < most + 1; ++i)
    put8(m, at + static_cast<std::uint32_t>(i), i < static_cast<int>(who.size()) ? static_cast<std::uint8_t>(who[i]) : 0xFF);
}

void put_member(Memory& m, int who, int hp, int max_hp, int pp) {
  const std::uint32_t c = QuickHeal::character(bd::game::kEuropeGame, who);
  bd::game::write16(m, c + QuickHeal::kMaxHp, static_cast<std::uint16_t>(max_hp));
  bd::game::write16(m, c + QuickHeal::kHp, static_cast<std::uint16_t>(hp));
  bd::game::write16(m, c + QuickHeal::kPp, static_cast<std::uint16_t>(pp));
  bd::game::write16(m, c + QuickHeal::kKnown, 0x80C6);  // Cure.
  for (int e = 0; e < 4; ++e) bd::game::write16(m, c + QuickHeal::kPower + 4u * e, 100);
}

void put_block(Memory& m) {
  m.words[PartyExtension::kBlock] = PartyExtension::kMagic;
  m.words[PartyExtension::kBlock + 4] = PartyExtension::kVersion;
  m.words[PartyExtension::kBlock + 8] = PartyExtension::kBlock;
  m.words[PartyExtension::kBlock + 12] = PartyExtension::kBlock + PartyExtension::kRecordsOffset;
}

}  // namespace

TEST(party_extension_is_not_used_without_its_block) {
  Memory m;
  m.words[bd::game::kGameCodeAddress] = bd::game::kEuropeCode;
  put_order(m, bd::game::kEuropeGame.party_order(), {0, 1, 3}, 8);
  CHECK(!PartyExtension::present(m));
  CHECK((PartyExtension::order(m, bd::game::kEuropeGame) == std::vector<int>{0, 1, 3}));
  // A number no character has: no party (as before).
  put8(m, bd::game::kEuropeGame.party_order() + 1, 10);
  CHECK(PartyExtension::order(m, bd::game::kEuropeGame).empty());
  // Something like the block, but not all of its marks: not used.
  put_order(m, bd::game::kEuropeGame.party_order(), {0, 1}, 8);
  m.words[PartyExtension::kBlock] = PartyExtension::kMagic;
  put_order(m, PartyExtension::kBlock + PartyExtension::kOrderOffset, {0, 10, 1}, 16);
  CHECK(!PartyExtension::present(m));
  CHECK((PartyExtension::order(m, bd::game::kEuropeGame) == std::vector<int>{0, 1}));
  // The records of the game's characters are where they were.
  CHECK(QuickHeal::character(bd::game::kEuropeGame, 3) == bd::game::kEuropeGame.state + 0x28 + 3 * 0x15C);
  CHECK(QuickHeal::character(bd::game::kUsaGame, 7) == bd::game::kUsaGame.state + 0x28 + 7 * 0x15C);
}

TEST(party_extension_reads_a_party_of_sixteen) {
  for (const bd::game::GameAddresses* game : {&bd::game::kEuropeGame, &bd::game::kUsaGame}) {
    Memory m;
    m.words[bd::game::kGameCodeAddress] = game == &bd::game::kEuropeGame ? bd::game::kEuropeCode : bd::game::kUsaCode;
    put_block(m);
    std::vector<int> all{0, 10, 1, 2, 3, 4, 5, 6, 7, 11, 12, 13, 14, 15, 16, 17};
    put_order(m, PartyExtension::kBlock + PartyExtension::kOrderOffset, all, 16);
    put_order(m, game->party_order(), {0, 1, 2, 3, 4, 5, 6, 7}, 8);
    CHECK(PartyExtension::present(m));
    CHECK(PartyExtension::order(m, *game) == all);
    CHECK(QuickHeal::character(*game, 10) == PartyExtension::kBlock + 0x100);
    CHECK(QuickHeal::character(*game, 17) == PartyExtension::kBlock + 0x100 + 7 * 0x15C);
    // Twice the same member: no party.
    put8(m, PartyExtension::kBlock + PartyExtension::kOrderOffset + 2, 10);
    CHECK(PartyExtension::order(m, *game).empty());
  }
}

TEST(quick_heal_heals_a_party_of_more_than_eight) {
  Memory m;
  m.words[bd::game::kGameCodeAddress] = bd::game::kEuropeCode;
  const std::uint32_t cure = bd::game::kEuropeGame.abilities + 198 * QuickHeal::kAbilitySize;
  put8(m, cure, 2);
  put8(m, cure + 1, 0xC1);
  put8(m, cure + 8, 1);
  put8(m, cure + 9, 3);
  bd::game::write16(m, cure + 10, 70);
  put_block(m);
  put_order(m, PartyExtension::kBlock + PartyExtension::kOrderOffset, {0, 10}, 16);
  put_order(m, bd::game::kEuropeGame.party_order(), {0}, 8);
  put_member(m, 0, 78, 78, 30);
  put_member(m, 10, 20, 90, 0);
  const auto party = QuickHeal::read_party(m);
  CHECK(party.size() == 2u);
  CHECK(party[1].who == 10);
  CHECK(!QuickHeal::heal(m).empty());
  CHECK(bd::game::read16(m, QuickHeal::character(bd::game::kEuropeGame, 10) + QuickHeal::kHp) > 20);
  // Without the block the same memory is the game's party alone.
  m.words[PartyExtension::kBlock] = 0;
  CHECK(QuickHeal::read_party(m).size() == 1u);
}
