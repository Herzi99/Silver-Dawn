#include "game/heap_extension.h"

#include <cstdint>
#include <unordered_map>

#include "game/djinn_count.h"
#include "test.h"

using bd::game::HeapExtension;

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

constexpr std::uint32_t kHeap = 0x02203000, kFree1 = 0x022C50B0, kFree2 = 0x022C6218, kUsed = 0x02203038;

// A loaded game with a heap of two free blocks and one used.
Memory game() {
  Memory m;
  m.write32(bd::game::DjinnCount::kGameCodeAddress, bd::game::DjinnCount::kGameCode);
  m.write32(bd::game::DjinnCount::kFirstNameAddress, 0x4D);
  m.write32(HeapExtension::kHeapPointer, kHeap);
  m.write32(kHeap, HeapExtension::kHeapSignature);
  m.write32(kHeap + HeapExtension::kFreeHead, kFree1);
  m.write32(kHeap + HeapExtension::kFreeTail, kFree2);
  m.write32(kHeap + HeapExtension::kUsedHead, kUsed);
  m.write32(kFree1, HeapExtension::kFreeSignature);
  m.write32(kFree1 + HeapExtension::kBlockNext, kFree2);
  m.write32(kFree2, HeapExtension::kFreeSignature);
  m.write32(kFree2 + HeapExtension::kBlockPrevious, kFree1);
  m.write32(kUsed, HeapExtension::kUsedSignature);
  return m;
}
}  // namespace

TEST(heap_extension_adds_one_free_block_after_the_last) {
  Memory m = game();
  CHECK(HeapExtension::extend(m) == HeapExtension::Result::Added);
  CHECK(m.read32(kFree2 + HeapExtension::kBlockNext) == HeapExtension::kBase);
  CHECK(m.read32(kHeap + HeapExtension::kFreeTail) == HeapExtension::kBase);
  CHECK(m.read32(HeapExtension::kBase) == HeapExtension::kFreeSignature);
  CHECK(m.read32(HeapExtension::kBase + HeapExtension::kBlockSize) == HeapExtension::kSize - 16);
  CHECK(m.read32(HeapExtension::kBase + HeapExtension::kBlockPrevious) == kFree2);
  CHECK(m.read32(HeapExtension::kBase + HeapExtension::kBlockNext) == 0);
  // Once there, never again; nor when the game has taken it into use.
  CHECK(HeapExtension::extend(m) == HeapExtension::Result::AlreadyThere);
  m.write32(kFree2 + HeapExtension::kBlockNext, 0);
  m.write32(kUsed + HeapExtension::kBlockNext, HeapExtension::kBase);
  CHECK(HeapExtension::extend(m) == HeapExtension::Result::AlreadyThere);
}

TEST(heap_extension_waits_for_a_game_and_its_heap) {
  Memory m = game();
  m.write32(bd::game::DjinnCount::kFirstNameAddress, 0);
  CHECK(HeapExtension::extend(m) == HeapExtension::Result::NoGame);
  m = game();
  m.write32(kHeap, 0);
  CHECK(HeapExtension::extend(m) == HeapExtension::Result::NoHeap);
  m = game();
  m.write32(kFree1 + HeapExtension::kBlockNext, 0x01000000);  // A list that leaves memory.
  CHECK(HeapExtension::extend(m) == HeapExtension::Result::ListsTooLong);
  CHECK(m.read32(HeapExtension::kBase) == 0);
}

TEST(heap_extension_takes_an_empty_free_list) {
  Memory m = game();
  m.write32(kHeap + HeapExtension::kFreeHead, 0);
  m.write32(kHeap + HeapExtension::kFreeTail, 0);
  CHECK(HeapExtension::extend(m) == HeapExtension::Result::Added);
  CHECK(m.read32(kHeap + HeapExtension::kFreeHead) == HeapExtension::kBase);
}
