#pragma once

namespace bd::game {

// Where a Djinn is found, in English, for the bit of it that DjinnCount
// reads (i18n::tr gives it in the program's language); nullptr for the
// Djinn that are only with the party for a while, and outside 0..82.
const char* djinn_place(int bit);

}  // namespace bd::game
