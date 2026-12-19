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

TEST(djinn_count_counts_the_bits_of_the_djinn_found) {
  Memory m;
  CHECK(DjinnCount::found(m) == -1);  // Not this release.
  m.words[DjinnCount::kGameCodeAddress] = DjinnCount::kGameCode;
  CHECK(DjinnCount::found(m) == -1);  // No game yet.
  m.words[DjinnCount::kFirstName] = 'M';
  CHECK(DjinnCount::found(m) == 0);
  // Matthew's Venus Djinn and Tyrell's Mars Djinn, as in a save.
  m.words[DjinnCount::kFound] = 1;
  m.words[DjinnCount::kFound + 4] = 1u << 21;
  CHECK(DjinnCount::found(m) == 2);
  // A save of the end: all, and nothing past them counts.
  m.words[DjinnCount::kFound] = m.words[DjinnCount::kFound + 4] = 0xFFFFFFFFu;
  m.words[DjinnCount::kFound + 8] = 0xFFFFFFFFu;
  CHECK(DjinnCount::found(m) == DjinnCount::kBits);
}
