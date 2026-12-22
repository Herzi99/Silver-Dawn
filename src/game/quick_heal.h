// Quick heal on the field (Silver Dawn): a click or touch on its slot, or R, heals
// the whole party with the healing Psynergy its members know, as if each
// spell were cast in turn from the game's menu: it costs the caster exactly
// the spell's PP, and heals as much as the game's own formula gives.
//
// Golden Sun: Dark Dawn (Europe, BO5P, and USA, BO5E, version 0: the
// addresses of each in game/release.h) keeps, in the main program (always
// in memory):
//   abilities   the table of abilities, kAbilitySize bytes each, by number
//               (func_0200407c: the number's low 12 bits times 12 plus the
//               table): +0x00 the kind of target (2: the party), +0x01
//               flags (0x40 usable on the field, 0x80 in battle; the low
//               four bits what it does: 1 restores HP), +0x02 the element
//               (0 Venus, 1 Mercury, 2 Mars, 3 Jupiter, 4 none), +0x03 the
//               effect (0 for plain healing; 0x0C Revive, 0x01 Cure Poison;
//               with the low bits 2),
//               +0x08 the range (1 one, 0xFF all), +0x09 the PP it costs,
//               +0x0A the power (16 bits). The healing Psynergy are Cure,
//               Ply, Wish, Boon and Fresh Breeze and their stronger kinds
//               (numbers 198 to 212); the items that heal are in the same
//               table, but cost no PP.
//   state       the game's state (ui/party_view.h): the eight characters,
//               kCharacterSize bytes each from +0x28: +0x4E the most HP,
//               +0x52 the HP, +0x54 the PP (16 bits each); +0x62 the
//               elemental power of each element (16 bits, every four
//               bytes: power, then resistance); +0x72 the Psynergy known,
//               32 numbers of 16 bits (0 for none; bit 15 marks those of the
//               class). +0x2BEE the party's order.
// As the game's own code reads them (func_020040c4 lists the Psynergy known
// that are usable in battle, func_02004124 those usable on the field).
//
// How much a spell heals is the game's battle formula (overlay 337, at
// 0x0213E17C): the power times a factor of the caster's elemental power of
// the spell's element (func_0213bfd4: 256 + 1.28 times twice the power over
// 100, at most 200 either way, in 256ths), truncated, plus a random 0 to 3;
// no more than the HP missing, and nothing for one who is down (0 HP):
// healing does not revive. Revive (number 213, 15 PP) brings one who is down
// back with all HP (the battle's effect 0x0C, at 0x0213F460).
//
// Which spells are cast (plan()): first, while someone is down and someone
// else knows Revive and has its PP, it is cast on them (by the one with the
// most PP); without, they stay down. Then, until everyone alive has all their HP, or
// no one can cast a healing spell any more, of every spell a member can
// still pay for (one who is down too: the quick heal is a rest, and a downed
// member's PP are there to spend), the one that heals the most HP for each PP (counting only
// HP that is missing), a spell for one on the most wounded (most HP
// missing); of equal ones, the cheaper, then the caster with the most PP.
//
// With any other release, nothing is done.
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "game/opening_skip.h"
#include "game/release.h"

namespace bd::game {

struct HealSpell {
  std::uint16_t id = 0;
  int pp = 0;          // What it costs.
  int power = 0;
  bool all = false;    // The whole party (else one).
  int element = 4;     // 0 to 3, 4 for none.
  bool revive = false;  // Revives one who is down, with all HP (else heals).
};

struct HealMember {
  int who = 0;  // The character's number (0 to 7; 10 to 17 in a mod's party of more than eight).
  int hp = 0, max_hp = 0, pp = 0;
  std::array<int, 4> power{100, 100, 100, 100};  // Elemental power, by element.
  std::vector<HealSpell> spells;                  // The healing and reviving Psynergy it knows.
};

struct HealCast {
  int caster = 0;  // Index in the party given to plan().
  HealSpell spell;
  std::vector<int> targets;  // Indexes in the party.
  std::vector<int> healed;   // HP each target got.
};

class QuickHeal {
 public:
  static constexpr std::uint32_t kAbilitySize = 12, kAbilityMask = 0xFFF;
  static constexpr std::uint32_t kTargetParty = 2, kOnField = 0x40, kRestoresHp = 1, kRangeAll = 0xFF;
  static constexpr std::uint32_t kCures = 2, kRevives = 0x0C;  // What it does (low bits), and the effect.

  static constexpr std::uint32_t kCharactersOffset = 0x28, kCharacterSize = 0x15C;
  static constexpr std::uint32_t kMaxHp = 0x4E, kHp = 0x52, kPp = 0x54, kPower = 0x62, kKnown = 0x72;
  static constexpr int kKnownCount = 32;
  static constexpr int kMostCasts = 64;  // A plan ends here whatever is left (never reached).

  // The Psynergy shortcuts L and R (R at GameAddresses::shortcut_r(): 16
  // bits, the ability's number in the low 12 and 0x1000 when one is set; 0
  // for none), and R as
  // the quick heal sets it while it is on, so that the game draws Cure's
  // icon in R's slot (QuickHealSlot keeps it). The player's own R is put
  // back while the menu's pages are shown (where R is chosen, and the game
  // saved) and when the quick heal is switched off. While R is Cure, R and
  // touches on the game's R element are kept from the game: it cannot cast
  // Cure from a shortcut (it jumps to where there is no code).
  static constexpr std::uint16_t kCureShortcut = 0x10C6;
  // The game's function that plays a sound (func_0202e610 in the European
  // release, func_0202e550 in the American: number, volume, 0, 0), and the
  // sound the menu plays as Cure heals (overlay 326, at 0x021F9E20 in the
  // European release: Psynergy that restores HP).
  static constexpr std::uint32_t kPlaySoundEurope = 0x0202E610, kPlaySoundUsa = 0x0202E550;
  static constexpr std::uint32_t kHealSound = 0x4006803F, kHealVolume = 0x3C;

  // Whether the game is one these addresses are for (game/release.h).
  static bool known_game(const GuestMemory& memory);
  // The game's function that plays a sound in `release`, or 0.
  static constexpr std::uint32_t play_sound(Release release) {
    return release == Release::Europe ? kPlaySoundEurope : release == Release::Usa ? kPlaySoundUsa : 0;
  }
  // Character `who`'s record: in the game's state, or for the members 10 to
  // 17 of a mod's party of more than eight, in its block
  // (game/party_extension.h).
  static std::uint32_t character(const GameAddresses& game, int who);

  // Ability `id` if it is a healing Psynergy usable on the field (restores
  // HP, costs PP, has a power), or one that revives (Revive).
  static std::optional<HealSpell> heal_spell(const GuestMemory& memory, std::uint16_t id);

  // The party in its order (up to eight; up to 16 with a mod's party of
  // more than eight, game/party_extension.h), with the healing Psynergy each
  // knows; empty if there is none or it does not look like one.
  static std::vector<HealMember> read_party(const GuestMemory& memory);

  // HP a spell of `power` heals, cast with `elemental_power`, before the
  // random part (0 to 3) is added.
  static int least_heal(int power, int elemental_power);
  static int least_heal(const HealSpell& spell, const HealMember& caster);

  // The casts that heal `party` (changed: HP and PP as after them). `roll`
  // gives the random part of each heal (0 to 3); without, 0.
  static std::vector<HealCast> plan(std::vector<HealMember>& party, const std::function<int()>& roll = {});

  // Whether anyone alive is hurt, and whether anyone could heal (with a
  // healing spell and the PP for it, downed or not).
  static bool anyone_hurt(const std::vector<HealMember>& party);
  static bool can_heal(const std::vector<HealMember>& party);
  // Whether someone is down and someone knows Revive and has its PP.
  static bool can_revive(const std::vector<HealMember>& party);

  // Heals the party in memory now: the casts made, HP and PP written.
  // Empty when nothing was done.
  static std::vector<HealCast> heal(GuestMemory& memory, const std::function<int()>& roll = {});

  // Character `who`'s name (UTF-8), as the game has it.
  static std::string name(const GuestMemory& memory, int who);
  // Where the abilities' names begin in msg_kernel's texts (an ability's
  // number after it).
  static constexpr std::size_t kAbilityNames = 1015;

  // A cast for the log: "Matthew casts Cure on Kiara (+72 HP), 3 PP".
  static std::string describe(const HealCast& cast, const std::vector<std::string>& names,
                              const std::vector<std::string>& spell_names);
};

// A 16-bit value in guest memory, through its 32-bit word.
std::uint16_t read16(const GuestMemory& memory, std::uint32_t address);
void write16(GuestMemory& memory, std::uint32_t address, std::uint16_t value);

}  // namespace bd::game
