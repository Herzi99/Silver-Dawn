#include "game/heap_extension.h"

#include "game/djinn_count.h"

namespace bd::game {

namespace {

bool in_heap_memory(std::uint32_t address) { return address >= 0x02000000u && address < 0x02400000u; }
bool in_extra(std::uint32_t address) { return address - HeapExtension::kBase < HeapExtension::kSize; }

// Walks a list of blocks from `first`: whether one is in the extra memory,
// or nothing when the list does not end in time or leaves main memory.
enum class Walk { None, Found, Broken };
Walk walk(const GuestMemory& memory, std::uint32_t first) {
  std::uint32_t block = first;
  for (int i = 0; i < 65536; ++i) {
    if (block == 0) return Walk::None;
    if (in_extra(block)) return Walk::Found;
    if (!in_heap_memory(block) || (block & 3) != 0) return Walk::Broken;
    block = memory.read32(block + HeapExtension::kBlockNext);
  }
  return Walk::Broken;
}

}  // namespace

HeapExtension::Result HeapExtension::extend(GuestMemory& memory) {
  if (memory.read32(DjinnCount::kGameCodeAddress) != DjinnCount::kGameCode ||
      ((memory.read32(DjinnCount::kVersionWord) >> 16) & 0xFF) != 0)
    return Result::NoGame;
  if ((memory.read32(DjinnCount::kFirstNameAddress) & 0xFFFF) == 0) return Result::NoGame;
  const std::uint32_t heap = memory.read32(kHeapPointer);
  if (!in_heap_memory(heap) || (heap & 3) != 0 || memory.read32(heap) != kHeapSignature) return Result::NoHeap;
  const Walk free_blocks = walk(memory, memory.read32(heap + kFreeHead));
  const Walk used_blocks = walk(memory, memory.read32(heap + kUsedHead));
  if (free_blocks == Walk::Found || used_blocks == Walk::Found) return Result::AlreadyThere;
  if (free_blocks == Walk::Broken || used_blocks == Walk::Broken) return Result::ListsTooLong;
  // One free block over all of the extra memory, after the last free block.
  const std::uint32_t last = memory.read32(heap + kFreeTail);
  if (last != 0 && !in_heap_memory(last)) return Result::NoHeap;
  memory.write32(kBase, kFreeSignature);  // And no attributes.
  memory.write32(kBase + kBlockSize, kSize - kBlockHead);
  memory.write32(kBase + kBlockPrevious, last);
  memory.write32(kBase + kBlockNext, 0);
  if (last != 0) memory.write32(last + kBlockNext, kBase);
  else memory.write32(heap + kFreeHead, kBase);
  memory.write32(heap + kFreeTail, kBase);
  // And the heap's end after it, for checks that a block lies in the heap.
  memory.write32(heap + kHeapEnd, kBase + kSize);
  return Result::Added;
}

}  // namespace bd::game
