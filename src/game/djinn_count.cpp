#include "game/djinn_count.h"

namespace bd::game {

std::optional<DjinnCount::Found> DjinnCount::read(const GuestMemory& memory) {
  const GameAddresses* game = game_addresses(memory);
  if (game == nullptr || (memory.read32(game->first_name()) & 0xFFFF) == 0) return std::nullopt;
  Found found;
  for (int i = 0; i < kBits; ++i)
    if ((memory.read32(game->djinn() + 4u * static_cast<std::uint32_t>(i / 32)) >> (i % 32)) & 1u) found.set(static_cast<std::size_t>(i));
  return found;
}

int DjinnCount::staying(const Found& found) {
  int count = 0;
  for (const Element e : kElements)
    for (int n = 0; n < kPerElement; ++n) count += found.test(static_cast<std::size_t>(bit(e, n))) ? 1 : 0;
  return count;
}

int DjinnCount::found(const GuestMemory& memory) {
  const std::optional<Found> bits = read(memory);
  return bits ? staying(*bits) : -1;
}

}  // namespace bd::game
