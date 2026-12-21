#include "game/texture_slot_extension.h"

namespace bd::game {

TextureSlotExtension::Result TextureSlotExtension::extend(GuestMemory& memory) {
  const Addresses* at = for_release(release_of(memory), kEurope, kUsa);
  if (at == nullptr) return Result::NoGame;
  const std::uint32_t last_region = at->last_region();
  if (memory.read32(last_region + kNumber) != 0xFFFF0004u || memory.read32(last_region + kStart) != 0x60000u)
    return Result::NotAsExpected;
  bool changed = false;
  if (memory.read32(at->set_up_call) == kSetUpThree) {
    memory.write32(at->set_up_call, kSetUpFour);
    changed = true;
  }
  const std::uint32_t word = memory.read32(at->slot_count);
  const std::uint32_t slots = word & 0xFFFF;
  if (slots == 4 && memory.read32(last_region + kOpen) == 1) return changed ? Result::Added : Result::AlreadyThere;
  if (slots != 3 && slots != 4) return Result::NotAsExpected;
  memory.write32(at->slot_count, (word & 0xFFFF0000u) | 4);
  if (memory.read32(last_region + kOpen) != 1) {
    // As the manager's reset opens it: all of it free.
    memory.write32(last_region + 0x0, 0);
    memory.write32(last_region + 0x4, 0x20000);
    memory.write32(last_region + kOpen, 1);
  }
  return Result::Added;
}

}  // namespace bd::game
