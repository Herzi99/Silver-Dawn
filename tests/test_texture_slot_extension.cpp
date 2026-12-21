#include "game/texture_slot_extension.h"

#include <cstdint>
#include <unordered_map>

#include "game/djinn_count.h"
#include "test.h"

using bd::game::TextureSlotExtension;
using Result = TextureSlotExtension::Result;

namespace {
class Memory : public bd::game::GuestMemory {
 public:
  std::uint32_t read32(std::uint32_t address) const override {
    const auto i = words.find(address);
    return i == words.end() ? 0 : i->second;
  }
  void write32(std::uint32_t address, std::uint32_t value) override { words[address] = value; }
  std::unordered_map<std::uint32_t, std::uint32_t> words;
};

// The game in the field: three slots, region 4 closed, the set-up call as
// in the ROM; the u16 after the number of slots is something else.
Memory game() {
  Memory m;
  m.write32(bd::game::kGameCodeAddress, bd::game::kEuropeCode);
  m.write32(TextureSlotExtension::kEurope.slot_count, 0xABCD0003);
  m.write32(TextureSlotExtension::kEurope.set_up_call, TextureSlotExtension::kSetUpThree);
  m.write32(TextureSlotExtension::kEurope.last_region() + 0x0, 0);
  m.write32(TextureSlotExtension::kEurope.last_region() + 0x4, 0x20000);
  m.write32(TextureSlotExtension::kEurope.last_region() + TextureSlotExtension::kOpen, 0);
  m.write32(TextureSlotExtension::kEurope.last_region() + TextureSlotExtension::kNumber, 0xFFFF0004);
  m.write32(TextureSlotExtension::kEurope.last_region() + TextureSlotExtension::kStart, 0x60000);
  return m;
}
}  // namespace

TEST(texture_slot_extension_opens_the_fourth_slot_now_and_for_later_scenes) {
  Memory m = game();
  CHECK(TextureSlotExtension::extend(m) == Result::Added);
  CHECK(m.read32(TextureSlotExtension::kEurope.slot_count) == 0xABCD0004);
  CHECK(m.read32(TextureSlotExtension::kEurope.set_up_call) == TextureSlotExtension::kSetUpFour);
  CHECK(m.read32(TextureSlotExtension::kEurope.last_region() + TextureSlotExtension::kOpen) == 1);
  CHECK(m.read32(TextureSlotExtension::kEurope.last_region() + 0x4) == 0x20000);
  CHECK(TextureSlotExtension::extend(m) == Result::AlreadyThere);
}

TEST(texture_slot_extension_patches_the_set_up_again_when_the_overlay_comes_back) {
  Memory m = game();
  CHECK(TextureSlotExtension::extend(m) == Result::Added);
  m.write32(TextureSlotExtension::kEurope.set_up_call, TextureSlotExtension::kSetUpThree);
  CHECK(TextureSlotExtension::extend(m) == Result::Added);
  CHECK(m.read32(TextureSlotExtension::kEurope.set_up_call) == TextureSlotExtension::kSetUpFour);
}

TEST(texture_slot_extension_keeps_textures_already_in_region_4) {
  Memory m = game();
  m.write32(TextureSlotExtension::kEurope.slot_count, 4);
  m.write32(TextureSlotExtension::kEurope.last_region() + TextureSlotExtension::kOpen, 1);
  m.write32(TextureSlotExtension::kEurope.last_region() + 0x4, 0x8000);
  CHECK(TextureSlotExtension::extend(m) == Result::Added);  // Only the set-up call.
  CHECK(m.read32(TextureSlotExtension::kEurope.last_region() + 0x4) == 0x8000);
}

TEST(texture_slot_extension_does_nothing_in_another_game_or_when_the_regions_differ) {
  Memory other = game();
  other.write32(bd::game::kGameCodeAddress, 0x4A354F42);  // BO5J
  CHECK(TextureSlotExtension::extend(other) == Result::NoGame);
  CHECK(other.read32(TextureSlotExtension::kEurope.set_up_call) == TextureSlotExtension::kSetUpThree);
  Memory moved = game();
  moved.write32(TextureSlotExtension::kEurope.last_region() + TextureSlotExtension::kStart, 0x40000);
  CHECK(TextureSlotExtension::extend(moved) == Result::NotAsExpected);
  CHECK(moved.read32(TextureSlotExtension::kEurope.slot_count) == 0xABCD0003);
}
