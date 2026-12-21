// The game's own texts: data/msg/msg_<name>.dat<n>, one file per language.
//
// A file is LZ40 compressed (or not), and then: 32-bit offsets, one per
// text, up to the first text; each text UTF-16, ending in a zero. Codes
// 0xF000-0xF1FF are the game's controls (colours, names, waits) and are left
// out here. Which number is which language differs between the releases (the
// European English is 6, the American 1), so the numbers of a language are
// tried in turn.
#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "core/bytes.h"
#include "core/result.h"
#include "nds/user_settings.h"
#include "rom/rom.h"

namespace bd::assets {

// The texts of one file, as UTF-8; a text the file has no entry for is empty.
// A place name in a text is the control 0xF01C and a number n: with
// `places` (msg_field's texts), it is filled in from text kFirstPlace + n.
Result<std::vector<std::string>> parse_game_text(ByteSpan file, const std::vector<std::string>* places = nullptr);
inline constexpr std::uint32_t kPlaceControl = 0xF01C;
inline constexpr std::size_t kFirstPlace = 0x2AC;

// The texts of msg_<name> in `language`, or in English where the release
// does not show that language (it has no kernel text in it: the American
// release shows English for a German console, though it has German in some
// files); with `fill_places`, place names filled in.
Result<std::vector<std::string>> read_game_text(const rom::Rom& rom, std::string_view name,
                                                nds::UserSettings::Language language, bool fill_places = false);

}  // namespace bd::assets
