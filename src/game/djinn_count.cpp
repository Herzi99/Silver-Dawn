#include "game/djinn_count.h"

namespace bd::game {

std::optional<DjinnCount::Found> DjinnCount::read(const GuestMemory& memory) {
  if (memory.read32(kGameCodeAddress) != kGameCode || ((memory.read32(kVersionWord) >> 16) & 0xFF) != 0)
    return std::nullopt;
  if ((memory.read32(kFirstNameAddress) & 0xFFFF) == 0) return std::nullopt;
  Found found;
  for (int i = 0; i < kBits; ++i)
    if ((memory.read32(kFound + 4u * static_cast<std::uint32_t>(i / 32)) >> (i % 32)) & 1u) found.set(static_cast<std::size_t>(i));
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
