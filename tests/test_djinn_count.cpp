#include <cstdint>
#include <unordered_map>
#include <utility>
#include <vector>

#include "game/djinn_count.h"
#include "game/treasure.h"
#include "test.h"

using bd::game::DjinnCount;

namespace {
class Memory : public bd::game::GuestMemory {
 public:
  std::uint32_t read32(std::uint32_t address) const override {
    const auto i = words.find(address);
    return i == words.end() ? 0 : i->second;
  }
  void write32(std::uint32_t address, std::uint32_t value) override { words[address] = value; }
  std::unordered_map<std::uint32_t, std::uint32_t> words;
};
}  // namespace

TEST(djinn_count_counts_the_djinn_that_stay) {
  Memory m;
  CHECK(DjinnCount::found(m) == -1);  // Not this release.
  m.words[bd::game::kGameCodeAddress] = bd::game::kEuropeCode;
  CHECK(DjinnCount::found(m) == -1);  // No game yet.
  m.words[bd::game::kEuropeGame.first_name()] = 'M';
  CHECK(DjinnCount::found(m) == 0);
  // Matthew's Flint and Tyrell's Forge, as in a save.
  m.words[bd::game::kEuropeGame.djinn()] = 1;
  m.words[bd::game::kEuropeGame.djinn() + 4] = 1u << 21;
  CHECK(DjinnCount::found(m) == 2);
  const auto bits = DjinnCount::read(m);
  CHECK(bits && bits->test(DjinnCount::bit(DjinnCount::Element::Venus, 0)));
  CHECK(bits && bits->test(DjinnCount::bit(DjinnCount::Element::Mars, 12)));
  // Isaac's and Garet's Djinn of the start do not count.
  m.words[bd::game::kEuropeGame.djinn()] = 1 | (0x1Fu << 18);
  m.words[bd::game::kEuropeGame.djinn() + 4] = (1u << 21) | (0x1Fu << 27);
  m.words[bd::game::kEuropeGame.djinn() + 8] = 1;
  CHECK(DjinnCount::found(m) == 2);
  // A save of the end: all.
  m.words[bd::game::kEuropeGame.djinn()] = m.words[bd::game::kEuropeGame.djinn() + 4] = m.words[bd::game::kEuropeGame.djinn() + 8] = 0xFFFFFFFFu;
  CHECK(DjinnCount::found(m) == DjinnCount::kInGame);
}

namespace {
// What a save puts into the game's state as it is loaded: words at offsets
// from the state's start, the same in both releases (the save's own block).
using StateWords = std::vector<std::pair<std::uint32_t, std::uint32_t>>;
Memory loaded(bd::game::Release release, const StateWords& words) {
  Memory m;
  const bd::game::GameAddresses* game = bd::game::game_addresses(release);
  m.words[bd::game::kGameCodeAddress] = bd::game::game_code_of(release);
  if (game == nullptr) return m;
  for (const auto& [offset, value] : words) m.words[game->state + offset] = value;
  return m;
}
StateWords save_with(std::uint32_t had0, std::uint32_t had1, std::uint32_t had2, std::uint32_t caught0,
                     std::uint32_t caught1, std::uint32_t caught2) {
  using A = bd::game::GameAddresses;
  return {{A::kFirstNameOffset, 'M'},          {A::kDjinnOffset, had0},      {A::kDjinnOffset + 4, had1},
          {A::kDjinnOffset + 8, had2},         {0xD98, caught0},             {0xD98 + 4, caught1},
          {0xD98 + 8, caught2},                {A::kFlagsOffset + 0x40, 0x3}, {A::kFlagsOffset + 0x64, 0x80000001u}};
}
}  // namespace

TEST(djinn_count_is_the_same_in_both_releases) {
  using bd::game::Release;
  using bd::game::Treasure;
  // The Djinn words of three saves, as each was loaded with the European
  // and the American ROM (their states the same but for the names): the
  // Djinn the party has had, and the game's second set for those caught in
  // the field only. Early (Flint and Forge, Isaac's and Garet's), at
  // Ouroboros (Rief's and Amiti's four came with them) and on the cloud
  // path. The counter shows the first: what the game's Djinn menu holds.
  struct Save {
    StateWords words;
    int djinn;
  };
  const Save saves[] = {
      {save_with(0x007C0001, 0xF8200000, 0x1, 0x1, 0x200000, 0x0), 2},
      {save_with(0x13FC0501, 0xF8204214, 0x403, 0x2000501, 0x204204, 0x402), 14},
      {save_with(0x17FC0501, 0xF8204214, 0x423, 0x6000501, 0x204204, 0x422), 16},
  };
  for (const Save& save : saves) {
    const Memory europe = loaded(Release::Europe, save.words), usa = loaded(Release::Usa, save.words);
    CHECK(DjinnCount::found(europe) == save.djinn);
    CHECK(DjinnCount::found(usa) == save.djinn);
    const auto eu_bits = DjinnCount::read(europe), us_bits = DjinnCount::read(usa);
    CHECK(eu_bits && us_bits && *eu_bits == *us_bits);
    // The chests opened, from the same save's story flags: the same too.
    const auto eu_chests = Treasure::read(europe), us_chests = Treasure::read(usa);
    CHECK(eu_chests && us_chests && *eu_chests == *us_chests && eu_chests->count() == 4);
  }
  // Rief's Djinn (Mercury's first) came with him: found, though never
  // caught in the field.
  const auto bits = DjinnCount::read(loaded(Release::Usa, saves[1].words));
  CHECK(bits && bits->test(DjinnCount::bit(DjinnCount::Element::Mercury, 0)));
  // Another release: nothing.
  CHECK(DjinnCount::found(loaded(Release::Other, {})) == -1);
}

TEST(djinn_count_tab_and_chosen_djinn_agree) {
  using E = DjinnCount::Element;
  CHECK(DjinnCount::element_of(DjinnCount::bit(E::Venus, 0)) == 0);
  CHECK(DjinnCount::element_of(DjinnCount::bit(E::Mars, 17)) == 2);
  CHECK(DjinnCount::element_of(DjinnCount::bit(E::Jupiter, 17)) == 3);
  CHECK(DjinnCount::element_of(20) == -1);  // Isaac's, with him at the start only.
  CHECK(DjinnCount::element_of(-1) == -1);
  // Nothing chosen yet: the tab's first.
  int tab = 0, chosen = -1;
  DjinnCount::agree(tab, chosen);
  CHECK(tab == 0 && chosen == DjinnCount::bit(E::Venus, 0));
  // The Mars tab chosen (the page then forgets the Venus Djinn): Mars' first.
  tab = 2;
  chosen = -1;
  DjinnCount::agree(tab, chosen);
  CHECK(tab == 2 && chosen == DjinnCount::bit(E::Mars, 0));
  // A Djinn of another element chosen: its tab comes along.
  chosen = DjinnCount::bit(E::Mercury, 4);
  DjinnCount::agree(tab, chosen);
  CHECK(tab == 1 && chosen == DjinnCount::bit(E::Mercury, 4));
  // One that does not stay, and a tab out of range.
  tab = 7;
  chosen = 64;
  DjinnCount::agree(tab, chosen);
  CHECK(tab == 3 && chosen == DjinnCount::bit(E::Jupiter, 0));
}
