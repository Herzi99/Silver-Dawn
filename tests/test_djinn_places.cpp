#include "game/djinn_places.h"

#include <set>
#include <string>

#include "game/djinn_count.h"
#include "test.h"

using bd::game::DjinnCount;
using bd::game::djinn_place;

TEST(djinn_places_has_a_place_for_every_staying_djinn_and_no_other) {
  int with_place = 0;
  for (int bit = 0; bit < DjinnCount::kBits; ++bit) {
    if (djinn_place(bit) != nullptr) ++with_place;
  }
  CHECK(with_place == DjinnCount::kInGame);
  for (int e = 0; e < 4; ++e) {
    for (int n = 0; n < DjinnCount::kPerElement; ++n) {
      CHECK(djinn_place(DjinnCount::bit(DjinnCount::kElements[static_cast<std::size_t>(e)], n)) != nullptr);
    }
  }
  CHECK(djinn_place(-1) == nullptr);
  CHECK(djinn_place(DjinnCount::kBits) == nullptr);
  CHECK(std::string(djinn_place(53)) == "Patcher's Place.");  // Forge, Tyrell's
}
