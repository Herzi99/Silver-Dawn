// How often random battles come in Golden Sun: Dark Dawn: normal, half as
// often, twice as often or never (Settings, Quality of life).
//
// How the game rolls them (overlay 0: 0x0214FC98 in the European release,
// 0x0214FBCC in the American): while the player walks where battles are,
// the field's code finds the encounter table of the place (one of kRows
// rows of kRowSize bytes at tables() in main memory, in the field's
// overlay: the rate, 16-bit, then the area's level, 16-bit, eight enemy
// groups, 16-bit, and their eight weights, 8-bit). A rate of 0 is no
// battles there. Otherwise the rate is the way from one battle to the
// next: made larger by 5 for each level the party's average is above the
// area's (at most 5), and by 15 more while a flag of the save is set
// (Avoid's, by what it does: with it, no battles at all where the party is
// above the area), and changed by a random part rolled after each battle,
// it divides a threshold of the field's; that times the way walked is
// added to a count in the save, and at the threshold the battle comes and
// the count starts again. So the rate is how far apart battles are: twice
// the rate is half as often, half the rate twice as often (where the
// party is not above the area; above it, the levels' part stays).
//
// The tables are data the game only reads, loaded with the overlay: each
// frame the rates are written as the setting wants them, from the rates the
// game loaded (a rate that is not the one written was loaded afresh). Back
// to normal, the game's own are written back. Only where the tables are as
// the game has them (kSignature) and the release is the European or the
// American one; else nothing is written.
//
// The tables are at kTablesEurope in the European release (game code BO5P,
// ROM version 0) and at kTablesUsa in the American (BO5E): overlay 0 is
// loaded 0xC0 bytes lower there, and its code before them is 0xE0 bytes
// shorter.
#pragma once

#include <array>
#include <cstdint>
#include <string>

#include "game/opening_skip.h"
#include "game/release.h"

namespace bd::game {

class EncounterRate {
 public:
  static constexpr std::uint32_t kTablesEurope = 0x021C44E0, kTablesUsa = 0x021C4340;
  static constexpr std::uint32_t tables(Release release) {
    return release == Release::Europe ? kTablesEurope : release == Release::Usa ? kTablesUsa : 0;
  }
  static constexpr std::uint32_t kRowSize = 28;
  static constexpr std::size_t kRows = 146;

  // The tables as the game has them, whatever the rates: rows 2 to 4 are
  // areas 2 to 4, their first two groups 106 and 107.
  struct Signature {
    std::uint32_t row, area, groups;
  };
  static constexpr std::array<Signature, 3> kSignature{{{2, 2, 106 | (107u << 16)},
                                                        {3, 3, 106 | (107u << 16)},
                                                        {4, 4, 106 | (107u << 16)}}};

  enum class Rate { Normal, Half, Double, Off };

  // A rate of the game's as the setting wants it.
  static std::uint16_t scaled(std::uint16_t rate, Rate setting);

  // Once a frame: writes the rates.
  void frame(GuestMemory& memory, Rate setting);

  // Whether the rates in memory are the game's own.
  bool all_own() const { return !written_any_; }

  // For tests (SD_TEST_ENCOUNTER, app/game_screen): the count in the save
  // set past any threshold, so that the next step where battles are brings
  // one, by the game's own roll of the place's groups (where the place has
  // no battles, or Avoid keeps them away, none comes). The count is at
  // kCountOffset in the game's state (GameAddresses::state), in both
  // releases; the game sets it to 0 as the battle comes. Returns whether it
  // was written (not for another release).
  static constexpr std::uint32_t kCountOffset = 0x2C48;
  static constexpr std::uint32_t kTestCount = 0x40000000;
  static bool bring_battle(GuestMemory& memory);
  // What keeps a battle away, for the test's log: the count, story flag
  // kNoBattlesFlag (no random battles while it is set) and the word at
  // kAvoidOffset in the game's state (Avoid's, by what it does). Empty for
  // another release.
  static constexpr std::uint32_t kNoBattlesFlag = 9, kAvoidOffset = 0x2C4C;
  static std::string test_state(const GuestMemory& memory);

 private:
  // Where the tables are, or 0 where they are not as the game has them.
  static std::uint32_t tables_found(const GuestMemory& memory);

  std::array<std::uint16_t, kRows> own_{};      // The game's, as last loaded.
  std::array<std::uint16_t, kRows> written_{};  // What was written, where written_set_.
  std::array<bool, kRows> written_set_{};
  bool written_any_ = false;
};

}  // namespace bd::game
