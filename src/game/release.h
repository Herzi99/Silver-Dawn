// Which release of Golden Sun: Dark Dawn runs, and where its main program
// keeps what Silver Dawn's own features read and write.
//
// The European (game code BO5P) and the American release (BO5E, "USA,
// Australia") are the same game built from slightly different programs:
// the code and data are the same, but the ARM9 program is 0xC0 bytes
// shorter in the American one and overlay 0 (the field) 0xE0 bytes, so
// most of what lies after the first difference is a little lower in
// memory. Each address of the American release here was found by matching
// the code around the European one in both programs (the same instructions,
// shifted) and, for data that has no bytes of its own in the ROM, by the
// pointers to it in that code. Only the release's first version (0) is
// known; for any other release (the Japanese one, BO5J, or a later
// version) the features stay off.
//
// The game code is the cartridge header's, which the console copies to
// kGameCodeAddress in main memory; its version is the third byte of the
// word at kVersionWord.
#pragma once

#include <array>
#include <cstdint>
#include <string_view>

#include "game/opening_skip.h"

namespace bd::game {

enum class Release { Other, Europe, Usa };

inline constexpr std::uint32_t kGameCodeAddress = 0x027FFE0C, kVersionWord = 0x027FFE1C;
inline constexpr std::uint32_t kEuropeCode = 0x50354F42;  // "BO5P", as read as a word.
inline constexpr std::uint32_t kUsaCode = 0x45354F42;     // "BO5E".

// The release from the header's game code (as a word) and its version word.
constexpr Release release_of(std::uint32_t game_code, std::uint32_t version_word) {
  if (((version_word >> 16) & 0xFF) != 0) return Release::Other;
  return game_code == kEuropeCode ? Release::Europe : game_code == kUsaCode ? Release::Usa : Release::Other;
}
// From the header's game code as text ("BO5P") and its version.
constexpr Release release_of(std::string_view game_code, int version = 0) {
  if (version != 0) return Release::Other;
  return game_code == "BO5P" ? Release::Europe : game_code == "BO5E" ? Release::Usa : Release::Other;
}
// The release that runs, from the header's copy in main memory.
inline Release release_of(const GuestMemory& memory) {
  return release_of(memory.read32(kGameCodeAddress), memory.read32(kVersionWord));
}
// The game code of a release, as a word, for tests and the log.
constexpr std::uint32_t game_code_of(Release release) {
  return release == Release::Europe ? kEuropeCode : release == Release::Usa ? kUsaCode : 0;
}

// A feature's table of one release: `europe` or `usa`, or nothing.
template <class T>
constexpr const T* for_release(Release release, const T& europe, const T& usa) {
  return release == Release::Europe ? &europe : release == Release::Usa ? &usa : nullptr;
}

// What several features share: the game's state and the field.
struct GameAddresses {
  // The game's state (ui/party_view.h): the eight characters from +0x28,
  // the flags, the party's order, the Psynergy shortcuts and the Djinn
  // found at the offsets below. It is one block: the same offsets in both
  // releases.
  std::uint32_t state = 0;
  // The table of abilities (game/quick_heal.h), in the ARM9 program.
  std::uint32_t abilities = 0;
  // The current scene object, and the virtual tables of the field's
  // control object: as a save is loaded, and as it is made again after the
  // game's menu was open.
  std::uint32_t scene_pointer = 0;
  std::array<std::uint32_t, 2> field_tables{};
  // Pointers to the actors of the party's characters 0 to 7 (overlay 0).
  std::uint32_t characters = 0;
  // The pointer to the game's heap (game/heap_extension.h).
  std::uint32_t heap_pointer = 0;

  static constexpr std::uint32_t kFlagsOffset = 0xB08, kPartyOrderOffset = 0x2BEE;
  static constexpr std::uint32_t kShortcutLOffset = 0x2C60, kShortcutROffset = 0x2C64;
  // The Djinn the party has had (game/djinn_count.h). Behind it, at
  // +0xD98, a second set of the same bits holds only the Djinn caught in
  // the field, without those that come with a member who joins.
  static constexpr std::uint32_t kDjinnOffset = 0xD88, kFirstNameOffset = 0x28;
  constexpr std::uint32_t flags() const { return state + kFlagsOffset; }
  constexpr std::uint32_t party_order() const { return state + kPartyOrderOffset; }
  constexpr std::uint32_t shortcut_l() const { return state + kShortcutLOffset; }
  constexpr std::uint32_t shortcut_r() const { return state + kShortcutROffset; }
  constexpr std::uint32_t djinn() const { return state + kDjinnOffset; }
  constexpr std::uint32_t first_name() const { return state + kFirstNameOffset; }
  constexpr bool is_field_table(std::uint32_t table) const {
    return table == field_tables[0] || table == field_tables[1];
  }
};

inline constexpr GameAddresses kEuropeGame{
    .state = 0x0207B204,
    .abilities = 0x02062E14,
    .scene_pointer = 0x020792FC,
    .field_tables = {0x021DCFAC, 0x021E0E3C},
    .characters = 0x021ED664,
    .heap_pointer = 0x02079278,
};
inline constexpr GameAddresses kUsaGame{
    .state = 0x0207B144,
    .abilities = 0x02062D54,
    .scene_pointer = 0x0207923C,
    .field_tables = {0x021DCE0C, 0x021E0C9C},
    .characters = 0x021ED4C4,
    .heap_pointer = 0x020791B8,
};

inline const GameAddresses* game_addresses(Release release) { return for_release(release, kEuropeGame, kUsaGame); }
inline const GameAddresses* game_addresses(const GuestMemory& memory) { return game_addresses(release_of(memory)); }

}  // namespace bd::game
