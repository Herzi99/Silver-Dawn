#include "game/quick_heal.h"

#include <algorithm>

#include "game/party_extension.h"

namespace bd::game {

std::uint16_t read16(const GuestMemory& memory, std::uint32_t address) {
  const std::uint32_t word = memory.read32(address & ~3u);
  return static_cast<std::uint16_t>((address & 2) != 0 ? word >> 16 : word & 0xFFFF);
}

void write16(GuestMemory& memory, std::uint32_t address, std::uint16_t value) {
  const std::uint32_t word = memory.read32(address & ~3u);
  memory.write32(address & ~3u, (address & 2) != 0 ? (word & 0x0000FFFFu) | (std::uint32_t{value} << 16)
                                                   : (word & 0xFFFF0000u) | value);
}

namespace {

std::uint8_t read8(const GuestMemory& memory, std::uint32_t address) {
  return static_cast<std::uint8_t>(memory.read32(address & ~3u) >> ((address & 3) * 8));
}

// HP missing of one alive (none for one who is down).
int missing(const HealMember& m) { return m.hp > 0 ? std::max(0, m.max_hp - m.hp) : 0; }

}  // namespace

bool QuickHeal::known_game(const GuestMemory& memory) { return game_addresses(memory) != nullptr; }

std::optional<HealSpell> QuickHeal::heal_spell(const GuestMemory& memory, std::uint16_t id) {
  const std::uint32_t n = id & kAbilityMask;
  const GameAddresses* game = game_addresses(memory);
  if (n == 0 || game == nullptr) return std::nullopt;
  const std::uint32_t at = game->abilities + n * kAbilitySize;
  const std::uint8_t target = read8(memory, at), flags = read8(memory, at + 1), element = read8(memory, at + 2),
                     effect = read8(memory, at + 3), range = read8(memory, at + 8), pp = read8(memory, at + 9);
  const std::uint16_t power = read16(memory, at + 10);
  const bool revive = (flags & 0x0F) == kCures && effect == kRevives;
  if (target != kTargetParty || (flags & kOnField) == 0 || pp == 0 ||
      !(revive || ((flags & 0x0F) == kRestoresHp && effect == 0 && power != 0)))
    return std::nullopt;
  HealSpell s;
  s.id = static_cast<std::uint16_t>(n);
  s.pp = pp;
  s.power = power;
  s.all = range == kRangeAll;
  s.element = element < 4 ? element : 4;
  s.revive = revive;
  return s;
}

std::uint32_t QuickHeal::character(const GameAddresses& game, int who) {
  const std::uint32_t at = PartyExtension::record(game.state, who);
  return at != 0 ? at : game.state + kCharactersOffset;
}

std::vector<HealMember> QuickHeal::read_party(const GuestMemory& memory) {
  std::vector<HealMember> party;
  const GameAddresses* game = game_addresses(memory);
  if (game == nullptr) return party;
  // The whole party: with a mod's party of more than eight, its members too.
  for (const int who : PartyExtension::order(memory, *game)) {
    const std::uint32_t c = character(*game, who);
    HealMember m;
    m.who = who;
    m.max_hp = read16(memory, c + kMaxHp);
    m.hp = read16(memory, c + kHp);
    m.pp = read16(memory, c + kPp);
    if (m.max_hp == 0 || m.max_hp > 9999 || m.hp > m.max_hp || m.pp > 9999) return {};
    for (int e = 0; e < 4; ++e) m.power[e] = static_cast<std::int16_t>(read16(memory, c + kPower + 4u * e));
    for (int k = 0; k < kKnownCount; ++k)
      if (const std::uint16_t id = read16(memory, c + kKnown + 2u * k); id != 0)
        if (const std::optional<HealSpell> s = heal_spell(memory, id)) m.spells.push_back(*s);
    party.push_back(std::move(m));
  }
  return party;
}

int QuickHeal::least_heal(int power, int elemental_power) {
  // func_0213bfd4's table: points (x, y), a line between each two; x twice
  // the power over 100, y the factor over 256 in 256ths.
  static constexpr int kX[] = {200, 100, 0, -100, -200}, kY[] = {256, 128, 0, -128, -256};
  const int x = std::clamp(2 * (elemental_power - 100), -200, 200);
  int k = 0;
  while (k < 5 && !(x > kX[k])) ++k;
  int factor = -256;
  if (k < 5) {
    const int x0 = k > 0 ? kX[k - 1] : 1920, y0 = k > 0 ? kY[k - 1] : 32;
    factor = kY[k] + (x - kX[k]) * (y0 - kY[k]) / (x0 - kX[k]);
  }
  factor += 0x100;
  return power * factor / 256;
}

int QuickHeal::least_heal(const HealSpell& spell, const HealMember& caster) {
  return least_heal(spell.power, spell.element < 4 ? caster.power[static_cast<std::size_t>(spell.element)] : 100);
}

bool QuickHeal::anyone_hurt(const std::vector<HealMember>& party) {
  return std::any_of(party.begin(), party.end(), [](const HealMember& m) { return missing(m) > 0; });
}

bool QuickHeal::can_revive(const std::vector<HealMember>& party) {
  for (std::size_t t = 0; t < party.size(); ++t) {
    if (party[t].hp > 0 || party[t].max_hp <= 0) continue;
    for (std::size_t c = 0; c < party.size(); ++c)
      for (const HealSpell& s : party[c].spells)
        if (c != t && s.revive && s.pp <= party[c].pp) return true;
  }
  return false;
}

bool QuickHeal::can_heal(const std::vector<HealMember>& party) {
  for (const HealMember& m : party)
    for (const HealSpell& s : m.spells)
      if (s.pp <= m.pp && !s.revive) return true;
  return false;
}

std::vector<HealCast> QuickHeal::plan(std::vector<HealMember>& party, const std::function<int()>& roll) {
  std::vector<HealCast> casts;
  // Those who are down, revived first, by the one with the most PP (not by
  // themselves).
  for (std::size_t t = 0; t < party.size() && static_cast<int>(casts.size()) < kMostCasts; ++t) {
    if (party[t].hp > 0 || party[t].max_hp <= 0) continue;
    int caster = -1;
    const HealSpell* spell = nullptr;
    for (std::size_t c = 0; c < party.size(); ++c)
      for (const HealSpell& s : party[c].spells)
        if (c != t && s.revive && s.pp <= party[c].pp &&
            (caster < 0 || party[c].pp - s.pp > party[static_cast<std::size_t>(caster)].pp - spell->pp)) {
          caster = static_cast<int>(c);
          spell = &s;
        }
    if (caster < 0) continue;
    HealCast cast;
    cast.caster = caster;
    cast.spell = *spell;
    party[static_cast<std::size_t>(caster)].pp -= spell->pp;
    party[t].hp = party[t].max_hp;
    cast.targets.push_back(static_cast<int>(t));
    cast.healed.push_back(party[t].max_hp);
    casts.push_back(std::move(cast));
  }
  while (static_cast<int>(casts.size()) < kMostCasts) {
    // The most wounded: most HP missing (of equal, the first in the order).
    int worst = -1;
    for (std::size_t i = 0; i < party.size(); ++i)
      if (missing(party[i]) > 0 && (worst < 0 || missing(party[i]) > missing(party[static_cast<std::size_t>(worst)])))
        worst = static_cast<int>(i);
    if (worst < 0) break;
    struct Choice {
      int caster = -1;
      HealSpell spell;
      int useful = 0;
    } best;
    // useful / pp compared without division: a / p > b / q as a * q > b * p.
    const auto better = [&](const Choice& c) {
      if (best.caster < 0) return true;
      const long long l = static_cast<long long>(c.useful) * best.spell.pp, r = static_cast<long long>(best.useful) * c.spell.pp;
      if (l != r) return l > r;
      if (c.spell.pp != best.spell.pp) return c.spell.pp < best.spell.pp;
      return party[static_cast<std::size_t>(c.caster)].pp > party[static_cast<std::size_t>(best.caster)].pp;
    };
    for (std::size_t c = 0; c < party.size(); ++c) {
      const HealMember& caster = party[c];
      for (const HealSpell& s : caster.spells) {
        if (s.pp > caster.pp || s.revive) continue;
        const int amount = least_heal(s, caster);
        Choice choice{static_cast<int>(c), s, 0};
        if (s.all) {
          for (const HealMember& t : party) choice.useful += std::min(amount, missing(t));
        } else {
          choice.useful = std::min(amount, missing(party[static_cast<std::size_t>(worst)]));
        }
        if (choice.useful > 0 && better(choice)) best = choice;
      }
    }
    if (best.caster < 0) break;
    HealCast cast;
    cast.caster = best.caster;
    cast.spell = best.spell;
    HealMember& caster = party[static_cast<std::size_t>(best.caster)];
    const int amount = least_heal(best.spell, caster);
    caster.pp -= best.spell.pp;
    for (std::size_t t = 0; t < party.size(); ++t) {
      if (!(best.spell.all || static_cast<int>(t) == worst)) continue;
      HealMember& target = party[t];
      if (target.hp <= 0) continue;  // Down: healing does not revive.
      const int healed = std::min(amount + (roll ? std::clamp(roll(), 0, 3) : 0), target.max_hp - target.hp);
      target.hp += healed;
      cast.targets.push_back(static_cast<int>(t));
      cast.healed.push_back(healed);
    }
    casts.push_back(std::move(cast));
  }
  return casts;
}

std::vector<HealCast> QuickHeal::heal(GuestMemory& memory, const std::function<int()>& roll) {
  std::vector<HealMember> party = read_party(memory);
  std::vector<HealCast> casts = plan(party, roll);
  const GameAddresses* game = game_addresses(memory);
  if (casts.empty() || game == nullptr) return casts;
  for (const HealMember& m : party) {
    const std::uint32_t c = character(*game, m.who);
    write16(memory, c + kHp, static_cast<std::uint16_t>(m.hp));
    write16(memory, c + kPp, static_cast<std::uint16_t>(m.pp));
  }
  return casts;
}

std::string QuickHeal::name(const GuestMemory& memory, int who) {
  std::string out;
  const GameAddresses* game = game_addresses(memory);
  if (game == nullptr || !PartyExtension::known(who, PartyExtension::present(memory))) return out;
  const std::uint32_t c = character(*game, who);
  for (std::uint32_t i = 0; i < 20; ++i) {
    const std::uint32_t u = read16(memory, c + 2 * i);
    if (u == 0) break;
    if (u < 0x80) {
      out += static_cast<char>(u);
    } else if (u < 0x800) {
      out += static_cast<char>(0xC0 | (u >> 6));
      out += static_cast<char>(0x80 | (u & 0x3F));
    } else if (u < 0xD800 || (u >= 0xE000 && u < 0xF000)) {
      out += static_cast<char>(0xE0 | (u >> 12));
      out += static_cast<char>(0x80 | ((u >> 6) & 0x3F));
      out += static_cast<char>(0x80 | (u & 0x3F));
    }
  }
  return out;
}

std::string QuickHeal::describe(const HealCast& cast, const std::vector<std::string>& names,
                                const std::vector<std::string>& spell_names) {
  const auto name = [&](int i) {
    return i >= 0 && static_cast<std::size_t>(i) < names.size() ? names[static_cast<std::size_t>(i)]
                                                                : "member " + std::to_string(i + 1);
  };
  const std::string spell = cast.spell.id < spell_names.size() && !spell_names[cast.spell.id].empty()
                                ? spell_names[cast.spell.id]
                                : "Psynergy " + std::to_string(cast.spell.id);
  std::string text = name(cast.caster) + " casts " + spell + " (" + std::to_string(cast.spell.pp) + " PP) on ";
  for (std::size_t i = 0; i < cast.targets.size(); ++i)
    text += (i > 0 ? ", " : "") + name(cast.targets[i]) + (cast.spell.revive ? " (revived, " : " +") +
            std::to_string(cast.healed[i]) + (cast.spell.revive ? " HP)" : " HP");
  return text;
}

}  // namespace bd::game
