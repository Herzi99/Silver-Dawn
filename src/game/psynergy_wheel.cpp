#include "game/psynergy_wheel.h"

#include <algorithm>
#include <array>

#include "game/quick_heal.h"

namespace bd::game {

namespace {

std::uint8_t read8(const GuestMemory& memory, std::uint32_t address) {
  return static_cast<std::uint8_t>(memory.read32(address & ~3u) >> ((address & 3) * 8));
}

// The wheel's order of the elements: Venus, Mars, Jupiter, Mercury, none.
int element_rank(int element) {
  static constexpr std::array<int, 5> kRank{0, 3, 1, 2, 4};
  return element >= 0 && element < 5 ? kRank[static_cast<std::size_t>(element)] : 4;
}

}  // namespace

std::vector<WheelPsynergy> PsynergyWheel::read(const GuestMemory& memory) {
  std::vector<WheelPsynergy> out;
  const GameAddresses* game = game_addresses(memory);
  if (game == nullptr) return out;
  bool seen[8] = {};
  for (std::uint32_t i = 0; i < 8; ++i) {
    const std::uint8_t who = read8(memory, game->party_order() + i);
    if (who == 0xFF) break;
    if (who >= 8 || seen[who]) return {};
    seen[who] = true;
    const std::uint32_t c = QuickHeal::character(*game, who);
    const int hp = read16(memory, c + QuickHeal::kHp), pp = read16(memory, c + QuickHeal::kPp),
              max_pp = read16(memory, c + kMaxPp);
    if (pp > 9999 || max_pp > 9999) return {};
    for (int k = 0; k < QuickHeal::kKnownCount; ++k) {
      const std::uint16_t id = read16(memory, c + QuickHeal::kKnown + 2u * k) & QuickHeal::kAbilityMask;
      if (id == 0) continue;
      const std::uint32_t at = game->abilities + id * QuickHeal::kAbilitySize;
      if (read8(memory, at + 6) == 0) continue;  // Nothing it does on the field (or healing only).
      const int cost = read8(memory, at + 9);
      const bool can = hp > 0 && pp >= cost;
      WheelPsynergy* p = nullptr;
      for (WheelPsynergy& q : out)
        if (q.id == id) p = &q;
      if (p == nullptr) {
        WheelPsynergy n;
        n.id = id;
        const int element = read8(memory, at + 2);
        n.element = element < 4 ? element : 4;
        n.pp = cost;
        const std::uint16_t icon = read16(memory, at + 4);
        n.icon = icon != 0xFFFF ? icon + kIconFileBase : -1;
        out.push_back(n);
        p = &out.back();
      }
      // The caster: one able to cast it before one who is not; of those,
      // the one with the most PP.
      if (p->caster < 0 || (can && !p->usable) || (can == p->usable && pp > p->caster_pp)) {
        p->caster = who;
        p->caster_pp = pp;
        p->caster_max_pp = max_pp;
      }
      p->usable = p->usable || can;
    }
  }
  std::stable_sort(out.begin(), out.end(), [](const WheelPsynergy& a, const WheelPsynergy& b) {
    return element_rank(a.element) < element_rank(b.element);
  });
  return out;
}

std::uint32_t PsynergyWheel::frame(GuestMemory& memory, std::uint32_t held, std::uint16_t cast) {
  const std::uint32_t l = kButtonL;
  const GameAddresses* game = game_addresses(memory);
  if (cast != 0 && press_ == 0 && game != nullptr) {
    // L let go first for a frame where it is held, so that the game sees a
    // new press.
    // Its caster with it: the game takes the PP from the one L names, not
    // from the leader.
    const std::uint16_t id = cast & QuickHeal::kAbilityMask;
    const std::uint32_t shortcut = kShortcutSet | id;
    int caster = -1;
    for (const WheelPsynergy& p : read(memory))
      if (p.id == id) caster = p.caster;
    if (caster >= 0) memory.write32(game->shortcut_l(), shortcut | static_cast<std::uint32_t>(caster) << kCasterShift);
    else write16(memory, game->shortcut_l(), static_cast<std::uint16_t>(shortcut));
    press_ = kPressFrames + 1;
  }
  if (press_ > 0) {
    held = press_ > kPressFrames ? held & ~l : held | l;
    --press_;
  }
  return held;
}

const char* PsynergyWheel::waits(const Readiness& r) {
  if (!r.on) return "it is off (Settings)";
  if (!r.known) return "the game is not one it knows";
  if (r.battle) return "a battle's enemies are in memory";
  if (r.menu) return "the game's menu is open (a right click is B there)";
  if (!r.field) return "the game's scene is not the field";
  if (!r.shortcuts) return "the field's shortcuts are not on the touch screen";
  return nullptr;
}

}  // namespace bd::game
