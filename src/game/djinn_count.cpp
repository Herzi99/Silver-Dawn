#include "game/djinn_count.h"

#include <bit>

namespace bd::game {

int DjinnCount::found(const GuestMemory& memory) {
  if (memory.read32(kGameCodeAddress) != kGameCode || ((memory.read32(kVersionWord) >> 16) & 0xFF) != 0) return -1;
  if ((memory.read32(kFirstName) & 0xFFFF) == 0) return -1;
  int count = 0;
  for (int word = 0; word * 32 < kBits; ++word) {
    std::uint32_t bits = memory.read32(kFound + 4u * static_cast<std::uint32_t>(word));
    const int left = kBits - word * 32;
    if (left < 32) bits &= (1u << left) - 1;
    count += std::popcount(bits);
  }
  return count;
}

}  // namespace bd::game
