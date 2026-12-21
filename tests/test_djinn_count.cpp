#include <unordered_map>

#include "game/djinn_count.h"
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
