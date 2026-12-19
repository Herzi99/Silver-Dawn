// The Djinn the party has found in Golden Sun: Dark Dawn, for the in-game
// menu's Djinn tracker.
//
// The game keeps one bit for each of its kBits Djinn in kFound, in its state
// in main memory (the save's own copy), so Djinn found before Silver Dawn
// was used, or in a patched game, are there too. Bit i is the Djinn named by
// the game's kernel text kFirstName + i, and the bits go by element: Venus
// 0-22, Mercury 23-40, Mars 41-64, Jupiter 65-82. In each, kPerElement stay
// with the party; the last five Venus and the last six Mars Djinn are with
// Isaac and Garet at the start of the game only. Found by comparing saves:
// none at the start, Matthew's Flint (bit 0), Tyrell's Forge (bit 53); a save
// of the end has all.
//
// The addresses are those of the European release (game code BO5P, ROM
// version 0); for another, nothing is read.
#pragma once

#include <array>
#include <bitset>
#include <cstdint>
#include <optional>

#include "game/opening_skip.h"

namespace bd::game {

class DjinnCount {
 public:
  static constexpr std::uint32_t kGameCodeAddress = 0x027FFE0C, kGameCode = 0x50354F42;  // "BO5P".
  static constexpr std::uint32_t kVersionWord = 0x027FFE1C;
  static constexpr std::uint32_t kFound = 0x0207BF9C;
  static constexpr int kBits = 83;
  static constexpr int kPerElement = 18;
  static constexpr int kInGame = 4 * kPerElement;
  static constexpr int kFirstName = 1242;   // In the kernel text: the names.
  static constexpr int kFirstAbout = 2381;  // And the Djinn guide's words.
  // The first character's name, set once a game is loaded or begun.
  static constexpr std::uint32_t kFirstNameAddress = 0x0207B22C;

  enum class Element { Venus, Mercury, Mars, Jupiter };
  static constexpr std::array<Element, 4> kElements{Element::Venus, Element::Mercury, Element::Mars, Element::Jupiter};
  // The first bit of each element's Djinn; the first kPerElement of them stay.
  static constexpr std::array<int, 4> kFirstBit{0, 23, 41, 65};

  using Found = std::bitset<kBits>;

  // The bits, or nothing where there is no game yet or it is another
  // release.
  static std::optional<Found> read(const GuestMemory& memory);

  // The Djinn found of the kInGame that stay, or -1 for nothing.
  static int found(const GuestMemory& memory);
  static int staying(const Found& found);

  // The bit of an element's n-th Djinn that stays (n < kPerElement).
  static int bit(Element element, int n) { return kFirstBit[static_cast<int>(element)] + n; }
};

}  // namespace bd::game
