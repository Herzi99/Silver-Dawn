// Which release runs, and that Silver Dawn's features use the American
// release's own addresses there: made-up memory laid out as each game's.
#include <unordered_map>

#include "game/battle_enemies.h"
#include "game/djinn_count.h"
#include "game/encounter_rate.h"
#include "game/menu_wheel.h"
#include "game/party_follow.h"
#include "game/practice_battle.h"
#include "game/psynergy_wheel.h"
#include "game/quick_heal.h"
#include "game/release.h"
#include "game/stick_walk.h"
#include "game/texture_slot_extension.h"
#include "game/treasure.h"
#include "input/bindings.h"
#include "test.h"

using bd::game::GameAddresses;
using bd::game::Release;
using bd::game::release_of;

namespace {

class Memory : public bd::game::GuestMemory {
 public:
  explicit Memory(std::uint32_t game_code = bd::game::kUsaCode) { words[bd::game::kGameCodeAddress] = game_code; }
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

constexpr const GameAddresses& kUsa = bd::game::kUsaGame;
constexpr const GameAddresses& kEurope = bd::game::kEuropeGame;

}  // namespace

TEST(release_is_told_by_the_game_code_and_version) {
  CHECK(release_of(0x50354F42u, 0) == Release::Europe);  // "BO5P".
  CHECK(release_of(0x45354F42u, 0) == Release::Usa);     // "BO5E".
  CHECK(release_of(0x4A354F42u, 0) == Release::Other);   // "BO5J".
  CHECK(release_of(0x45354F42u, 1u << 16) == Release::Other);  // A later version.
  CHECK(release_of(0x45354F42u, 0x80) == Release::Usa);  // Only the version byte counts.
  CHECK(release_of(std::string_view("BO5P")) == Release::Europe);
  CHECK(release_of(std::string_view("BO5E")) == Release::Usa);
  CHECK(release_of(std::string_view("BO5E"), 1) == Release::Other);
  CHECK(release_of(std::string_view("BO5J")) == Release::Other);
  CHECK(release_of(Memory(bd::game::kUsaCode)) == Release::Usa);
  CHECK(release_of(Memory(0)) == Release::Other);
  CHECK(bd::game::game_addresses(Release::Other) == nullptr);
  CHECK(bd::game::game_addresses(Release::Usa) == &bd::game::kUsaGame);
}

TEST(release_tables_agree) {
  // The game's state lies 0xC0 lower in the American release, as the data
  // of its shorter ARM9 program; what comes after overlay 0's code 0x1A0.
  CHECK(kEurope.state - kUsa.state == 0xC0);
  CHECK(kEurope.abilities - kUsa.abilities == 0xC0);
  CHECK(kEurope.scene_pointer - kUsa.scene_pointer == 0xC0);
  CHECK(kEurope.heap_pointer - kUsa.heap_pointer == 0xC0);
  CHECK(kEurope.characters - kUsa.characters == 0x1A0);
  CHECK(kEurope.field_tables[0] - kUsa.field_tables[0] == 0x1A0);
  CHECK(kEurope.field_tables[1] - kUsa.field_tables[1] == 0x1A0);
  // As the features had the European addresses.
  CHECK(kEurope.party_order() == 0x0207DDF2 && kEurope.flags() == 0x0207BD0C);
  CHECK(kEurope.shortcut_l() == 0x0207DE64 && kEurope.shortcut_r() == 0x0207DE68);
  CHECK(kEurope.djinn() == 0x0207BF8C && kEurope.first_name() == 0x0207B22C);
  CHECK(kUsa.djinn() == 0x0207BECC && kUsa.first_name() == 0x0207B16C);
  // The features' own tables use the same.
  using bd::game::PartyFollow;
  CHECK(PartyFollow::kUsa.state == kUsa.state && PartyFollow::kUsa.flags == kUsa.flags());
  CHECK(PartyFollow::kUsa.characters == kUsa.characters && PartyFollow::kUsa.heap_pointer == kUsa.heap_pointer);
  CHECK(PartyFollow::kEurope.people - PartyFollow::kUsa.people == 0x1A0);
  CHECK(PartyFollow::kEurope.others - PartyFollow::kUsa.others == 0x1A0);
  CHECK(PartyFollow::addresses(Release::Usa) == &PartyFollow::kUsa);
  CHECK(PartyFollow::addresses(Release::Other) == nullptr);
  using bd::game::MenuWheel;
  for (std::size_t i = 0; i < MenuWheel::kEurope.page_tables.size(); ++i)
    CHECK(MenuWheel::kEurope.page_tables[i] - MenuWheel::kUsa.page_tables[i] == 0x1A0);
  for (std::size_t i = 0; i < MenuWheel::kEurope.row_tables.size(); ++i)
    CHECK(MenuWheel::kEurope.row_tables[i] - MenuWheel::kUsa.row_tables[i] == 0x1A0);
  CHECK(bd::game::PracticeBattle::kUsa.party_order == kUsa.party_order());
  CHECK(bd::game::QuickHeal::play_sound(Release::Usa) == 0x0202E550);
  CHECK(bd::game::QuickHeal::play_sound(Release::Other) == 0);
}

TEST(release_quick_heal_and_wheel_use_the_american_addresses) {
  using bd::game::QuickHeal;
  Memory m;
  // Cure in the American table of abilities; Move, a field Psynergy.
  const auto ability = [&](std::uint16_t id, std::uint8_t flags, std::uint8_t pp, std::uint16_t power,
                           std::uint8_t field) {
    const std::uint32_t at = kUsa.abilities + id * QuickHeal::kAbilitySize;
    put8(m, at, 2);
    put8(m, at + 1, flags);
    put8(m, at + 6, field);
    put8(m, at + 8, 1);
    put8(m, at + 9, pp);
    bd::game::write16(m, at + 10, power);
  };
  ability(198, 0xC1, 3, 70, 0);
  ability(0xD8, 0x40, 0, 0, 1);
  put8(m, kUsa.party_order(), 0);
  put8(m, kUsa.party_order() + 1, 0xFF);
  const std::uint32_t c = QuickHeal::character(kUsa, 0);
  bd::game::write16(m, c + QuickHeal::kMaxHp, 78);
  bd::game::write16(m, c + QuickHeal::kHp, 39);
  bd::game::write16(m, c + QuickHeal::kPp, 29);
  for (int e = 0; e < 4; ++e) bd::game::write16(m, c + QuickHeal::kPower + 4u * e, 100);
  bd::game::write16(m, c + QuickHeal::kKnown, 0x80C6);  // Cure.
  bd::game::write16(m, c + QuickHeal::kKnown + 2, 0xD8);  // Move.
  CHECK(QuickHeal::known_game(m));
  const auto party = QuickHeal::read_party(m);
  REQUIRE(party.size() == 1u);
  CHECK(party[0].hp == 39 && party[0].spells.size() == 1u);
  CHECK(QuickHeal::heal(m).size() == 1u);
  CHECK(QuickHeal::read_party(m)[0].hp == 78);
  // The wheel lists Move and casts it from the American L.
  const auto list = bd::game::PsynergyWheel::read(m);
  REQUIRE(list.size() == 1u);
  CHECK(list[0].id == 0xD8 && list[0].caster == 0);
  bd::game::PsynergyWheel wheel;
  wheel.frame(m, 0, 0xD8);
  CHECK(bd::game::read16(m, kUsa.shortcut_l()) == (bd::game::PsynergyWheel::kShortcutSet | 0xD8));
  CHECK(m.read32(kEurope.shortcut_l()) == 0);  // Nothing written where the European one is.
  // The European memory laid out the same is not read as the American.
  m.words[bd::game::kGameCodeAddress] = bd::game::kEuropeCode;
  CHECK(QuickHeal::read_party(m).empty());
}

TEST(release_djinn_chests_and_battles_of_the_american_release) {
  Memory m;
  CHECK(!bd::game::DjinnCount::read(m).has_value());  // No game loaded yet.
  m.write32(kUsa.first_name(), 0x4D);
  m.write32(kUsa.djinn(), 0x3);
  m.write32(kUsa.flags() + 4 * (0x200 / 32), 0x1);
  CHECK(bd::game::DjinnCount::found(m) == 2);
  const auto opened = bd::game::Treasure::read(m);
  CHECK(opened.has_value() && opened->count() == 1);

  using bd::game::BattleEnemies;
  const std::uint32_t at = BattleEnemies::first_record(Release::Usa) + 2 * BattleEnemies::kRecordSize;
  bd::game::write16(m, at, u'R');
  bd::game::write16(m, at + BattleEnemies::kLevel, 4);
  bd::game::write16(m, at + BattleEnemies::kMostHp, 35);
  bd::game::write16(m, at + BattleEnemies::kHp, 20);
  const auto enemies = BattleEnemies::read(m);
  REQUIRE(enemies.size() == 1u);
  CHECK(enemies[0].hp == 20 && enemies[0].most_hp == 35);
  CHECK(BattleEnemies::first_record(Release::Other) == 0);
}

TEST(release_encounter_rates_in_the_american_tables) {
  using bd::game::EncounterRate;
  Memory m;
  const std::uint32_t tables = EncounterRate::tables(Release::Usa);
  for (const auto& s : EncounterRate::kSignature) {
    m.write32(tables + s.row * EncounterRate::kRowSize, (s.area << 16) | 40);
    m.write32(tables + s.row * EncounterRate::kRowSize + 4, s.groups);
  }
  EncounterRate rate;
  rate.frame(m, EncounterRate::Rate::Double);
  CHECK((m.read32(tables + 2 * EncounterRate::kRowSize) & 0xFFFF) == 20);
  rate.frame(m, EncounterRate::Rate::Normal);
  CHECK((m.read32(tables + 2 * EncounterRate::kRowSize) & 0xFFFF) == 40);
}

TEST(release_field_and_menu_of_the_american_release) {
  Memory m;
  constexpr std::uint32_t kControl = 0x02260788, kCharacter = 0x022F4AC4;
  m.words[kUsa.scene_pointer] = kControl;
  m.words[kControl] = kUsa.field_tables[1];
  m.words[kUsa.characters] = kCharacter;
  // The stick walks there: the pace is written into the field's control.
  using bd::game::StickWalk;
  StickWalk::Input input;
  input.stick_x = 32767;
  input.stick_directions = bd::input::directions_from_stick(input.stick_x, input.stick_y);
  StickWalk().frame(m, input);
  CHECK(m.read32(kControl + StickWalk::kPaceOffset) != 0);
  using bd::game::MenuWheel;
  CHECK(MenuWheel::shown(m) == MenuWheel::Shown::Field);
  m.words[kControl] = MenuWheel::kUsa.page_tables[3];
  CHECK(MenuWheel::shown(m) == MenuWheel::Shown::Page);
  m.words[kControl] = MenuWheel::kUsa.row_tables[0];
  CHECK(MenuWheel::next_button(m) == MenuWheel::kRight);
  // A click in the menu's bar is A there.
  m.words[kControl] = MenuWheel::kUsa.page_tables[0];
  MenuWheel wheel;
  CHECK(wheel.frame(m, 0, 0, true, false, MenuWheel::clicks(true, true, false, MenuWheel::Mouse::Left)) == MenuWheel::kA);
  CHECK(wheel.menu_shown());
  m.words[kControl] = MenuWheel::kEurope.page_tables[3];  // The European table means nothing here.
  CHECK(MenuWheel::shown(m) == MenuWheel::Shown::Other);
  m.words[bd::game::kGameCodeAddress] = 0;
  m.words[kControl] = MenuWheel::kUsa.page_tables[3];
  CHECK(MenuWheel::shown(m) == MenuWheel::Shown::Other);
  m.words[kControl + StickWalk::kPaceOffset] = 0;
  StickWalk().frame(m, input);
  CHECK(m.read32(kControl + StickWalk::kPaceOffset) == 0);
}

TEST(release_texture_slot_of_the_american_release) {
  using bd::game::TextureSlotExtension;
  Memory m;
  const auto& at = TextureSlotExtension::kUsa;
  m.write32(at.slot_count, 3);
  m.write32(at.set_up_call, TextureSlotExtension::kSetUpThree);
  m.write32(at.last_region() + TextureSlotExtension::kNumber, 0xFFFF0004);
  m.write32(at.last_region() + TextureSlotExtension::kStart, 0x60000);
  CHECK(TextureSlotExtension::extend(m) == TextureSlotExtension::Result::Added);
  CHECK(m.read32(at.slot_count) == 4 && m.read32(at.set_up_call) == TextureSlotExtension::kSetUpFour);
}
