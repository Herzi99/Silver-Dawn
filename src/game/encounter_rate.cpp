#include "game/encounter_rate.h"

#include <algorithm>

namespace bd::game {

std::uint16_t EncounterRate::scaled(std::uint16_t rate, Rate setting) {
  switch (setting) {
    case Rate::Normal: return rate;
    // The rate is the way between battles (encounter_rate.h): half as
    // often is twice the way, twice as often half of it.
    case Rate::Half: return static_cast<std::uint16_t>(std::min(0xFFFF, rate * 2));
    case Rate::Double: return rate == 0 ? 0 : static_cast<std::uint16_t>(std::max(1, rate / 2));
    case Rate::Off: return 0;
  }
  return rate;
}

bool EncounterRate::bring_battle(GuestMemory& memory) {
  const GameAddresses* game = game_addresses(memory);
  if (game == nullptr) return false;
  const std::uint32_t at = game->state + kCountOffset;
  if (memory.read32(at) < kTestCount) memory.write32(at, kTestCount);
  return true;
}

std::string EncounterRate::test_state(const GuestMemory& memory) {
  const GameAddresses* game = game_addresses(memory);
  if (game == nullptr) return "";
  const std::uint32_t flags = memory.read32(game->flags() + 4 * (kNoBattlesFlag / 32));
  return "the count " + std::to_string(memory.read32(game->state + kCountOffset)) + ", story flag " +
         std::to_string(kNoBattlesFlag) + ((flags >> (kNoBattlesFlag % 32)) & 1 ? " set" : " not set") +
         ", Avoid's word " + std::to_string(memory.read32(game->state + kAvoidOffset));
}

std::uint32_t EncounterRate::tables_found(const GuestMemory& memory) {
  const std::uint32_t at = tables(release_of(memory));
  if (at == 0) return 0;
  for (const Signature& s : kSignature) {
    const std::uint32_t row = at + s.row * kRowSize;
    if ((memory.read32(row) >> 16) != s.area || memory.read32(row + 4) != s.groups) return 0;
  }
  return at;
}

void EncounterRate::frame(GuestMemory& memory, Rate setting) {
  const std::uint32_t tables_at = tables_found(memory);
  if (tables_at == 0) {
    // Not loaded (or not the game's): loaded again, they are the game's own.
    written_set_.fill(false);
    written_any_ = false;
    return;
  }
  if (setting == Rate::Normal && !written_any_) return;
  for (std::size_t i = 0; i < kRows; ++i) {
    const std::uint32_t at = tables_at + static_cast<std::uint32_t>(i) * kRowSize;
    const std::uint32_t word = memory.read32(at);
    const auto rate = static_cast<std::uint16_t>(word & 0xFFFF);
    // A rate that is not the one written: the game's own, loaded afresh.
    if (!written_set_[i] || rate != written_[i]) own_[i] = rate;
    const std::uint16_t want = scaled(own_[i], setting);
    if (want != rate) memory.write32(at, (word & 0xFFFF0000u) | want);
    written_[i] = want;
    written_set_[i] = setting != Rate::Normal;
  }
  written_any_ = setting != Rate::Normal;
}

}  // namespace bd::game
