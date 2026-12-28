// The Djinn the party has found in Golden Sun: Dark Dawn, for the in-game
// menu's Djinn tracker.
//
// The game keeps one bit for each of its kBits Djinn in its state
// in main memory (the save's own copy), so Djinn found before Silver Dawn
// was used, or in a patched game, are there too. Bit i is the Djinn named by
// the game's kernel text kFirstName + i, and the bits go by element: Venus
// 0-22, Mercury 23-40, Mars 41-64, Jupiter 65-82. In each, kPerElement stay
// with the party; the last five Venus and the last six Mars Djinn are with
// Isaac and Garet at the start of the game only. Found by comparing saves:
// none at the start, Matthew's Flint (bit 0), Tyrell's Forge (bit 53); a save
// of the end has all.
//
// A bit is set for every Djinn the party has had: those caught in the field
// and those that come with a member who joins (Rief's, Amiti's, Eoleo's,
// Sveta's, Himi's), and Isaac's and Garet's of the start: what the game's
// own Djinn guide counts (a save at Ouroboros: "25 / 83", the 14 Djinn the
// party holds in the game's Djinn menu and Isaac's and Garet's eleven). The
// game's second set of these bits, for the Djinn caught in the field only,
// lacks the ones that came with a member (there: 10).
//
// They are at GameAddresses::djinn() (game/release.h), in the European and
// the American release; for another, nothing is read.
#pragma once

#include <array>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "game/opening_skip.h"
#include "game/release.h"

namespace bd::game {

class DjinnCount {
 public:
  static constexpr int kBits = 83;
  static constexpr int kPerElement = 18;
  static constexpr int kInGame = 4 * kPerElement;
  static constexpr int kFirstName = 1242;   // In the kernel text: the names.
  static constexpr int kFirstAbout = 2381;  // And the Djinn guide's words.
  // The first character's name (GameAddresses::first_name()) is set once a
  // game is loaded or begun.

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
  // The element (0-3, in kElements' order) of a Djinn that stays, or -1.
  static int element_of(int bit) {
    for (int e = 0; e < 4; ++e)
      if (bit >= kFirstBit[static_cast<std::size_t>(e)] && bit < kFirstBit[static_cast<std::size_t>(e)] + kPerElement) return e;
    return -1;
  }
  // The tracker's page shows an element's tab and one chosen Djinn; they
  // always agree: a chosen Djinn that stays brings its element's tab, and
  // with none (-1, or one that does not stay) the tab's first is chosen.
  static void agree(int& tab, int& chosen) {
    tab = tab < 0 ? 0 : tab > 3 ? 3 : tab;
    const int e = element_of(chosen);
    if (e >= 0) tab = e;
    else chosen = kFirstBit[static_cast<std::size_t>(tab)];
  }
};

}  // namespace bd::game
