#include "game/texture_slot_extension.h"

#include "game/djinn_count.h"

namespace bd::game {

TextureSlotExtension::Result TextureSlotExtension::extend(GuestMemory& memory) {
  if (memory.read32(DjinnCount::kGameCodeAddress) != DjinnCount::kGameCode) return Result::NoGame;
  if (memory.read32(kLastRegion + kNumber) != 0xFFFF0004u || memory.read32(kLastRegion + kStart) != 0x60000u)
    return Result::NotAsExpected;
  bool changed = false;
  if (memory.read32(kSetUpCall) == kSetUpThree) {
    memory.write32(kSetUpCall, kSetUpFour);
    changed = true;
  }
  const std::uint32_t word = memory.read32(kSlotCount);
  const std::uint32_t slots = word & 0xFFFF;
  if (slots == 4 && memory.read32(kLastRegion + kOpen) == 1) return changed ? Result::Added : Result::AlreadyThere;
  if (slots != 3 && slots != 4) return Result::NotAsExpected;
  memory.write32(kSlotCount, (word & 0xFFFF0000u) | 4);
  if (memory.read32(kLastRegion + kOpen) != 1) {
    // As the manager's reset opens it: all of it free.
    memory.write32(kLastRegion + 0x0, 0);
    memory.write32(kLastRegion + 0x4, 0x20000);
    memory.write32(kLastRegion + kOpen, 1);
  }
  return Result::Added;
}

}  // namespace bd::game
