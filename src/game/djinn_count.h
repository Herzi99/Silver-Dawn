// How many Djinn the party has found in Golden Sun: Dark Dawn, for the
// in-game menu's Djinn tracker.
//
// The game keeps one bit for each Djinn found, kBits of them, in kFound in
// its state in main memory (the save's own copy). Found by comparing saves:
// none at the start, Matthew's first Venus Djinn bit 0, Tyrell's Mars Djinn
// bit 53; a save of the end with every Djinn has all kBits set. Of them,
// kInGame stay: eleven (five Venus, six Mars) are with the party early in
// the game only, and are counted while they are.
//
// The addresses are those of the European release (game code BO5P, ROM
// version 0); for another, nothing is read.
#pragma once

#include <cstdint>

#include "game/opening_skip.h"

namespace bd::game {

class DjinnCount {
 public:
  static constexpr std::uint32_t kGameCodeAddress = 0x027FFE0C, kGameCode = 0x50354F42;  // "BO5P".
  static constexpr std::uint32_t kVersionWord = 0x027FFE1C;
  static constexpr std::uint32_t kFound = 0x0207BF9C;
  static constexpr int kBits = 83;
  static constexpr int kInGame = 72;
  // The first character's name, set once a game is loaded or begun.
  static constexpr std::uint32_t kFirstName = 0x0207B22C;

  // The Djinn found, or -1 where there is no game yet or it is another
  // release.
  static int found(const GuestMemory& memory);
};

}  // namespace bd::game
