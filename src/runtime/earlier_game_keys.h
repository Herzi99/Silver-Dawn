// The game keys of earlier releases whose game libraries this program can
// use as they are (game_library_host.h, check_game_library).
//
// A game library carries the game key of the program it was built for
// (BdGameLibrary::built_for). The key was made differently before
// (tools/ci/game_key.py, --earlier): from every file of the builder, byte for
// byte, so that a change to the builder's messages made a new key, and a
// Windows checkout, its lines ended in CR LF, had a key of its own. Each
// earlier key is listed with the key of now that the same files make
// (`same_as`): a library built for it is used while this program's key is
// that one, and built again once the translator or the runtime's files
// change. tools/ci/test_game_key.py checks every line against the releases
// named in its comment.
#pragma once

#include <string_view>

namespace bd::runtime {

struct EarlierGameKey {
  const char* key;      // As the library says it was built for.
  const char* same_as;  // The key of now its files make.
};

inline constexpr EarlierGameKey kEarlierGameKeys[] = {
    // v0.1.0-pre.432 to v0.1.0-pre.469: Linux, then Windows.
    {"ac931b6412eecc5e", "46ae8bbdb4b81faa"},
    {"ebe15eed27a9b101", "46ae8bbdb4b81faa"},
    // v0.1.0-pre.228 to v0.1.0-pre.428: Linux, then Windows. Their
    // translator differs from pre.432's only in how many processes it runs
    // at once (translate_game.py, MOST_JOBS): the libraries are the same.
    {"55879afb1ad31aa2", "46ae8bbdb4b81faa"},
    {"64c47aa60fce9fe4", "46ae8bbdb4b81faa"},
};

// Whether a library built for `built_for` is used by a program of the game
// key `key`: the same key, or an earlier one of the same files.
inline bool game_key_accepted(std::string_view built_for, std::string_view key) {
  if (built_for == key) return true;
  for (const EarlierGameKey& earlier : kEarlierGameKeys)
    if (built_for == earlier.key && key == earlier.same_as) return true;
  return false;
}

}  // namespace bd::runtime
