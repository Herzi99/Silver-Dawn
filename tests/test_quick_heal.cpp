#include <unordered_map>

#include "game/quick_heal.h"
#include "test.h"

using bd::game::HealMember;
using bd::game::HealSpell;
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

// The game's healing Psynergy as the table has them (power, PP, all).
const HealSpell kRevive{213, 15, 0, false, 0, true};
const HealSpell kCure{198, 3, 70, false, 0}, kCureWell{199, 7, 150, false, 0}, kPly{201, 4, 100, false, 1},
    kWish{204, 9, 80, true, 1};

HealMember member(int who, int hp, int max_hp, int pp, std::vector<HealSpell> spells = {}) {
  HealMember m;
  m.who = who;
  m.hp = hp;
  m.max_hp = max_hp;
  m.pp = pp;
  m.spells = std::move(spells);
  return m;
}

int pp_spent(const std::vector<bd::game::HealCast>& casts) {
  int pp = 0;
  for (const auto& c : casts) pp += c.spell.pp;
  return pp;
}

// An ability in the table at `id`: as Cure's row is laid out.
void put_ability(Memory& m, std::uint16_t id, std::uint8_t target, std::uint8_t flags, std::uint8_t element,
                 std::uint8_t effect, std::uint8_t range, std::uint8_t pp, std::uint16_t power) {
  const std::uint32_t at = bd::game::kEuropeGame.abilities + id * QuickHeal::kAbilitySize;
  put8(m, at, target);
  put8(m, at + 1, flags);
  put8(m, at + 2, element);
  put8(m, at + 3, effect);
  put8(m, at + 8, range);
  put8(m, at + 9, pp);
  bd::game::write16(m, at + 10, power);
}

}  // namespace

TEST(quick_heal_uses_the_games_formula) {
  // At an elemental power of 100 the spell's power; more power, more HP.
  CHECK(QuickHeal::least_heal(70, 100) == 70);
  CHECK(QuickHeal::least_heal(70, 104) == 72);  // 70 * 266 / 256.
  CHECK(QuickHeal::least_heal(100, 150) == 150);
  CHECK(QuickHeal::least_heal(100, 200) == 200);  // At most twice.
  CHECK(QuickHeal::least_heal(100, 400) == 200);
  CHECK(QuickHeal::least_heal(100, 60) == 59);  // The factor rounded down: 153 / 256.
  CHECK(QuickHeal::least_heal(100, 0) == 0);
}

TEST(quick_heal_costs_exactly_the_spells_pp) {
  std::vector<HealMember> party{member(0, 30, 100, 20, {kCure}), member(1, 100, 100, 0)};
  const auto casts = QuickHeal::plan(party);
  // 70 missing: one Cure (70 HP) for 3 PP.
  CHECK(casts.size() == 1u);
  CHECK(casts[0].spell.id == 198);
  CHECK(party[0].hp == 100);
  CHECK(party[0].pp == 17);
  CHECK(pp_spent(casts) == 3);
}

TEST(quick_heal_does_not_revive) {
  std::vector<HealMember> party{member(0, 50, 100, 30, {kCure, kWish}), member(1, 0, 80, 20)};
  const auto casts = QuickHeal::plan(party);
  CHECK(party[1].hp == 0);  // Down stays down.
  CHECK(party[0].hp == 100);
  for (const auto& c : casts)
    for (int t : c.targets) CHECK(t != 1);
  // A downed member alone hurt: nothing to do.
  std::vector<HealMember> down{member(0, 100, 100, 30, {kCure}), member(1, 0, 80, 20)};
  CHECK(QuickHeal::plan(down).empty());
  CHECK(!QuickHeal::anyone_hurt(down));
}

TEST(quick_heal_lets_a_downed_member_cast) {
  // The only healer is down: he still heals the others with his PP.
  std::vector<HealMember> party{member(0, 30, 100, 0), member(1, 0, 80, 20, {kPly}), member(2, 100, 100, 0)};
  CHECK(QuickHeal::can_heal(party));
  const auto casts = QuickHeal::plan(party);
  CHECK(casts.size() == 1u);
  CHECK(casts[0].caster == 1);
  CHECK(casts[0].targets.size() == 1u);
  CHECK(casts[0].targets[0] == 0);
  CHECK(party[0].hp == 100);
  CHECK(party[1].hp == 0);   // Not healed himself,
  CHECK(party[1].pp == 16);  // but his PP paid.
  // A downed Wish: the others alive are healed, not he.
  std::vector<HealMember> wish{member(0, 50, 100, 0), member(1, 0, 80, 20, {kWish}), member(2, 50, 100, 0)};
  const auto c2 = QuickHeal::plan(wish);
  CHECK(c2.size() == 1u);
  CHECK(c2[0].targets.size() == 2u);
  CHECK(wish[1].hp == 0);
}

TEST(quick_heal_revives_with_revive_first) {
  // Kiara is down; Isaac knows Revive and Cure.
  std::vector<HealMember> party{member(0, 40, 100, 30, {kRevive, kCure}), member(1, 0, 80, 0), member(2, 60, 100, 0)};
  CHECK(QuickHeal::can_revive(party));
  const auto casts = QuickHeal::plan(party);
  REQUIRE(!casts.empty());
  CHECK(casts[0].spell.revive);
  CHECK(casts[0].targets[0] == 1);
  CHECK(party[1].hp == 80);  // With all HP, as the game's Revive.
  CHECK(party[0].hp == 100);
  CHECK(party[2].hp == 100);
  CHECK(party[0].pp == 30 - 15 - 3 - 3);
  // Not enough PP for Revive: healing only, the downed stay down.
  std::vector<HealMember> poor{member(0, 40, 100, 10, {kRevive, kCure}), member(1, 0, 80, 0)};
  CHECK(!QuickHeal::can_revive(poor));
  QuickHeal::plan(poor);
  CHECK(poor[1].hp == 0);
  CHECK(poor[0].hp == 100);
  // A downed member who knows Revive revives the other one.
  std::vector<HealMember> both{member(0, 0, 100, 20, {kRevive}), member(1, 0, 80, 0), member(2, 100, 100, 0)};
  const auto c3 = QuickHeal::plan(both);
  CHECK(c3.size() == 1u);
  CHECK(both[1].hp == 80);
  CHECK(both[0].hp == 0);  // 5 PP left: not for himself.
}

TEST(quick_heal_stops_when_the_pp_run_out) {
  std::vector<HealMember> party{member(0, 10, 300, 7, {kCure})};
  const auto casts = QuickHeal::plan(party);
  CHECK(casts.size() == 2u);  // 7 PP: two Cures, 1 PP left.
  CHECK(party[0].pp == 1);
  CHECK(party[0].hp == 150);
  CHECK(!QuickHeal::can_heal(party));
  // No healer at all.
  std::vector<HealMember> none{member(0, 10, 300, 99)};
  CHECK(QuickHeal::plan(none).empty());
  CHECK(!QuickHeal::can_heal(none));
}

TEST(quick_heal_picks_the_cheapest_spell_that_does) {
  // 60 missing: Cure (3 PP) does it, Cure Well (7 PP) is not needed.
  std::vector<HealMember> party{member(0, 40, 100, 50, {kCureWell, kCure})};
  auto casts = QuickHeal::plan(party);
  CHECK(casts.size() == 1u);
  CHECK(casts[0].spell.id == 198);
  CHECK(party[0].pp == 47);
  // Two hurt a little: Wish heals both for 9 PP, but two Cures cost 6.
  std::vector<HealMember> two{member(0, 40, 100, 50, {kCure, kWish}), member(1, 40, 100, 0)};
  casts = QuickHeal::plan(two);
  CHECK(pp_spent(casts) == 6);
  CHECK(two[0].hp == 100);
  CHECK(two[1].hp == 100);
  // Four hurt by 80: Wish (80 to each, 9 PP) beats four Cures and more.
  std::vector<HealMember> four{member(0, 20, 100, 50, {kCure, kWish}), member(1, 20, 100, 0), member(2, 20, 100, 0),
                               member(3, 20, 100, 0)};
  casts = QuickHeal::plan(four);
  CHECK(casts.size() == 1u);
  CHECK(casts[0].spell.id == 204);
  CHECK(casts[0].targets.size() == 4u);
}

TEST(quick_heal_heals_the_most_wounded_from_the_one_with_most_pp) {
  std::vector<HealMember> party{member(0, 90, 100, 5, {kCure}), member(1, 10, 100, 12, {kCure})};
  const auto casts = QuickHeal::plan(party);
  CHECK(!casts.empty());
  CHECK(casts[0].caster == 1);      // The one with more PP,
  CHECK(casts[0].targets[0] == 1);  // on the most wounded.
  CHECK(party[0].hp == 100);
  CHECK(party[1].hp == 100);
}

TEST(quick_heal_adds_the_random_part_and_never_overheals) {
  std::vector<HealMember> party{member(0, 50, 100, 30, {kCure})};
  const auto casts = QuickHeal::plan(party, [] { return 3; });
  CHECK(casts.size() == 1u);
  CHECK(casts[0].healed[0] == 50);
  CHECK(party[0].hp == 100);
  std::vector<HealMember> more{member(0, 20, 200, 30, {kCure})};
  const auto c2 = QuickHeal::plan(more, [] { return 3; });
  CHECK(c2[0].healed[0] == 73);
}

TEST(quick_heal_reads_the_party_and_its_spells_from_memory) {
  Memory m;
  m.words[bd::game::kGameCodeAddress] = bd::game::kEuropeCode;
  put_ability(m, 198, 2, 0xC1, 0, 0, 1, 3, 70);     // Cure.
  put_ability(m, 204, 2, 0xC1, 1, 0, 0xFF, 9, 80);  // Wish.
  put_ability(m, 213, 2, 0xC2, 0, 0x0C, 1, 15, 0);  // Revive: no.
  put_ability(m, 426, 2, 0xC1, 4, 0, 1, 0, 50);     // An herb: costs no PP.
  put_ability(m, 39, 1, 0x85, 0, 0, 2, 4, 12);      // Quake: the enemies.
  CHECK(QuickHeal::heal_spell(m, 198).has_value());
  CHECK(QuickHeal::heal_spell(m, 0x8000 | 198).has_value());  // Bit 15: of the class.
  CHECK(QuickHeal::heal_spell(m, 204)->all);
  CHECK(QuickHeal::heal_spell(m, 213)->revive);  // Revive.
  CHECK(!QuickHeal::heal_spell(m, 426).has_value());
  CHECK(!QuickHeal::heal_spell(m, 39).has_value());

  // Party: characters 0 and 2.
  put8(m, bd::game::kEuropeGame.party_order(), 0);
  put8(m, bd::game::kEuropeGame.party_order() + 1, 2);
  put8(m, bd::game::kEuropeGame.party_order() + 2, 0xFF);
  const auto put_member = [&](int who, int hp, int max_hp, int pp, std::vector<std::uint16_t> known) {
    const std::uint32_t c = QuickHeal::character(bd::game::kEuropeGame, who);
    bd::game::write16(m, c + QuickHeal::kMaxHp, static_cast<std::uint16_t>(max_hp));
    bd::game::write16(m, c + QuickHeal::kHp, static_cast<std::uint16_t>(hp));
    bd::game::write16(m, c + QuickHeal::kPp, static_cast<std::uint16_t>(pp));
    for (int e = 0; e < 4; ++e) bd::game::write16(m, c + QuickHeal::kPower + 4u * e, 100);
    for (std::size_t k = 0; k < known.size(); ++k) bd::game::write16(m, c + QuickHeal::kKnown + 2u * static_cast<std::uint32_t>(k), known[k]);
  };
  put_member(0, 39, 78, 29, {0xD8, 0x30, 0x8027, 0x80C6});  // Move, Growth, Quake, Cure.
  put_member(2, 50, 78, 8, {0x57});
  const auto party = QuickHeal::read_party(m);
  CHECK(party.size() == 2u);
  CHECK(party[0].spells.size() == 1u);
  CHECK(party[1].spells.size() == 0u);

  const auto casts = QuickHeal::heal(m);
  CHECK(pp_spent(casts) == 6);  // Cure on Matthew (39), Cure on the other (28).
  const auto after = QuickHeal::read_party(m);
  CHECK(after[0].hp == 78);
  CHECK(after[0].pp == 23);
  CHECK(after[1].hp == 78);
  CHECK(after[1].pp == 8);
  CHECK(QuickHeal::heal(m).empty());  // Nobody hurt now.

  // Another game: nothing.
  m.words[bd::game::kGameCodeAddress] = 0;
  CHECK(QuickHeal::read_party(m).empty());
}
