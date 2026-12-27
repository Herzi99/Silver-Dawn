// The Psynergy wheel (game/psynergy_wheel.h): what it lists and how it casts.
#include <unordered_map>

#include "game/psynergy_wheel.h"
#include "game/quick_heal.h"
#include "test.h"

using bd::game::PsynergyWheel;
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

// An ability's row: its element, icon, what it does on the field, PP.
void put_ability(Memory& m, std::uint16_t id, std::uint8_t element, std::uint16_t icon, std::uint8_t field,
                 std::uint8_t pp) {
  const std::uint32_t at = bd::game::kEuropeGame.abilities + id * QuickHeal::kAbilitySize;
  put8(m, at + 2, element);
  bd::game::write16(m, at + 4, icon);
  put8(m, at + 6, field);
  put8(m, at + 9, pp);
}

std::uint32_t character(int who) { return QuickHeal::character(bd::game::kEuropeGame, who); }

void put_member(Memory& m, int slot, int who, int hp, int pp, std::initializer_list<std::uint16_t> known) {
  put8(m, bd::game::kEuropeGame.party_order() + static_cast<std::uint32_t>(slot), static_cast<std::uint8_t>(who));
  put8(m, bd::game::kEuropeGame.party_order() + static_cast<std::uint32_t>(slot) + 1, 0xFF);
  const std::uint32_t c = character(who);
  bd::game::write16(m, c + QuickHeal::kHp, static_cast<std::uint16_t>(hp));
  bd::game::write16(m, c + QuickHeal::kPp, static_cast<std::uint16_t>(pp));
  bd::game::write16(m, c + PsynergyWheel::kMaxPp, 40);
  int k = 0;
  for (std::uint16_t id : known) bd::game::write16(m, c + QuickHeal::kKnown + 2u * static_cast<std::uint32_t>(k++), id);
}

Memory a_party() {
  Memory m;
  m.write32(bd::game::kGameCodeAddress, bd::game::kEuropeCode);
  put_ability(m, 0xD8, 0, 0x489, 1, 0);   // Move: Venus, on the field.
  put_ability(m, 0x5A, 2, 0x448, 2, 5);   // A Mars one, 5 PP.
  put_ability(m, 0xC6, 0, 0x434, 0, 3);   // Cure: healing, not on the field's list here.
  put_ability(m, 0x30, 3, 0x45C, 3, 12);  // A Jupiter one, 12 PP.
  put_member(m, 0, 0, 50, 20, {0xD8, 0xC6});
  put_member(m, 1, 2, 30, 4, {0x5A, 0x8030});  // The class's mark (bit 15) is no part of the number.
  put_member(m, 2, 3, 0, 30, {0x5A, 0x30});    // Down: cannot cast.
  return m;
}

}  // namespace

TEST(psynergy_wheel_lists_the_field_psynergy_without_healing) {
  const Memory m = a_party();
  const auto list = PsynergyWheel::read(m);
  CHECK(list.size() == 3);
  if (list.size() != 3) return;
  // Venus, Mars, Jupiter: the elements' order, then the party's.
  CHECK(list[0].id == 0xD8 && list[0].element == 0 && list[0].usable && list[0].caster == 0);
  CHECK(list[0].icon == 0x489 + PsynergyWheel::kIconFileBase);
  // Mars: the one with 4 PP cannot pay 5; the other is down: not usable,
  // shown with the one who has the most PP.
  CHECK(list[1].id == 0x5A && list[1].element == 2 && !list[1].usable && list[1].caster == 3 && list[1].caster_pp == 30);
  CHECK(list[2].id == 0x30 && list[2].element == 3 && !list[2].usable && list[2].caster == 3);
}

TEST(psynergy_wheel_another_game_lists_nothing) {
  Memory m = a_party();
  m.write32(bd::game::kGameCodeAddress, 0);
  CHECK(PsynergyWheel::read(m).empty());
}

TEST(psynergy_wheel_casts_through_l) {
  Memory m = a_party();
  PsynergyWheel wheel;
  const std::uint32_t l = PsynergyWheel::kButtonL;
  // L held by the player: let go for a frame first, so that the game sees a
  // new press; the Psynergy put on L.
  CHECK((wheel.frame(m, l, 0xD8) & l) == 0);
  CHECK(bd::game::read16(m, bd::game::kEuropeGame.shortcut_l()) == (PsynergyWheel::kShortcutSet | 0xD8));
  for (int i = 0; i < PsynergyWheel::kPressFrames; ++i) CHECK((wheel.frame(m, 0, 0) & l) != 0);
  CHECK(!wheel.casting());
  CHECK((wheel.frame(m, 0, 0) & l) == 0);
  // Another wish while one is cast is not taken.
  wheel.frame(m, 0, 0x5A);
  wheel.frame(m, 0, 0x30);
  CHECK(bd::game::read16(m, bd::game::kEuropeGame.shortcut_l()) == (PsynergyWheel::kShortcutSet | 0x5A));
}

TEST(psynergy_wheel_puts_its_caster_on_l) {
  Memory m = a_party();
  // L as the player left it: another's Psynergy, cast by character 2.
  m.write32(bd::game::kEuropeGame.shortcut_l(), 0x00021000u | 0x5A);
  PsynergyWheel wheel;
  // Character 3's Jupiter one: the high half names character 3, who pays.
  wheel.frame(m, 0, 0x30);
  CHECK(m.read32(bd::game::kEuropeGame.shortcut_l()) == (0x00030000u | PsynergyWheel::kShortcutSet | 0x30));
  for (int i = 0; i < PsynergyWheel::kPressFrames; ++i) wheel.frame(m, 0, 0);
  // The leader's own: character 0.
  wheel.frame(m, 0, 0xD8);
  CHECK(m.read32(bd::game::kEuropeGame.shortcut_l()) == (PsynergyWheel::kShortcutSet | 0xD8));
  for (int i = 0; i < PsynergyWheel::kPressFrames; ++i) wheel.frame(m, 0, 0);
  // One nobody knows: the caster on L is left as it is.
  m.write32(bd::game::kEuropeGame.shortcut_l(), 0x00020000u | PsynergyWheel::kShortcutSet | 0x5A);
  wheel.frame(m, 0, 0x77);
  CHECK(m.read32(bd::game::kEuropeGame.shortcut_l()) == (0x00020000u | PsynergyWheel::kShortcutSet | 0x77));
}

TEST(psynergy_wheel_says_why_it_waits) {
  PsynergyWheel::Readiness r;
  r.on = r.known = r.field = r.shortcuts = true;
  CHECK(PsynergyWheel::waits(r) == nullptr);
  PsynergyWheel::Readiness off = r;
  off.on = false;
  CHECK(PsynergyWheel::waits(off) != nullptr);
  PsynergyWheel::Readiness battle = r;
  battle.battle = true;
  CHECK(PsynergyWheel::waits(battle) != nullptr);
  PsynergyWheel::Readiness menu = r;
  menu.menu = true;
  CHECK(PsynergyWheel::waits(menu) != nullptr);
  PsynergyWheel::Readiness scene = r;
  scene.field = false;
  CHECK(PsynergyWheel::waits(scene) != nullptr);
  PsynergyWheel::Readiness hidden = r;
  hidden.shortcuts = false;
  CHECK(PsynergyWheel::waits(hidden) != nullptr);
}

TEST(psynergy_wheel_lists_psynergy_from_equipped_items) {
  // An equipped item's Psynergy is in its wearer's list with 0x4000 (the
  // game's mark for those from items): the wheel shows and casts it as any
  // other, under the one who wears it.
  Memory m = a_party();
  put_ability(m, 0x136, 3, 0x4EF, 8, 6);  // A Psynergy only an item gives, on the field.
  put_member(m, 0, 0, 50, 20, {0xD8, 0xC6, 0x4000 | 0x136});
  const auto list = PsynergyWheel::read(m);
  bool found = false;
  for (const auto& p : list)
    if (p.id == 0x136) found = p.caster == 0 && p.usable && p.icon == 0x4EF + PsynergyWheel::kIconFileBase;
  CHECK(found);
  PsynergyWheel wheel;
  wheel.frame(m, 0, 0x136);
  CHECK(bd::game::read16(m, bd::game::kEuropeGame.shortcut_l()) == (PsynergyWheel::kShortcutSet | 0x136));
}
