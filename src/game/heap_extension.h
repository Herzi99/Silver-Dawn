// More memory for Golden Sun: Dark Dawn's heap.
//
// The game takes nearly all its memory from one heap: an expanded heap of
// Nintendo's NITRO-System (signature "EXPH") at kHeapPointer, from
// 0x02203038 to 0x023E0000 in main memory, some 1.8 MiB. When it runs short
// (many figures, bigger scenes), what does not fit is not shown. The extra
// memory of nds::Arm9Bus (6 MiB at kBase) is given to it here as one more
// free block at the end of its free list, which is kept in the order of
// addresses: the heap takes from it only what no block in its own memory
// can hold, so everything stays where it was as long as that is enough.
//
// The heap's head: +0x18 start, +0x1C end, +0x24/+0x28 the free list's
// first and last block, +0x2C/+0x30 the used list's. A block: a head of 16
// bytes (u16 signature "FR" free or "UD" used, u16 attributes, u32 size of
// what follows the head, the previous and the next block), then its memory.
//
// It is done once a game is loaded (not during the opening), and again
// whenever the heap no longer has a block in the extra memory (after a
// reset, which makes the heap anew). The addresses are those of the European
// release (BO5P, ROM version 0); for another, nothing is done.
#pragma once

#include <cstdint>

#include "game/opening_skip.h"

namespace bd::game {

class HeapExtension {
 public:
  static constexpr std::uint32_t kHeapPointer = 0x02079278;
  static constexpr std::uint32_t kHeapSignature = 0x45585048;  // "EXPH", as read as a word.
  static constexpr std::uint32_t kHeapEnd = 0x1C;
  static constexpr std::uint32_t kFreeHead = 0x24, kFreeTail = 0x28, kUsedHead = 0x2C;
  static constexpr std::uint32_t kBlockHead = 16, kFreeSignature = 0x4652, kUsedSignature = 0x5544;
  static constexpr std::uint32_t kBlockSize = 0x4, kBlockPrevious = 0x8, kBlockNext = 0xC;
  static constexpr std::uint32_t kBase = 0x02800000, kSize = 6 * 1024 * 1024;  // As nds::Arm9Bus.

  enum class Result { NoGame, NoHeap, AlreadyThere, Added, ListsTooLong };

  // Looks at the heap and adds the extra memory where it is missing.
  static Result extend(GuestMemory& memory);
};

}  // namespace bd::game
