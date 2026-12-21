#include "game/treasure.h"

#include <cstdint>
#include <unordered_map>
#include <vector>

#include "test.h"

using bd::game::Chest;
using bd::game::Treasure;

namespace {
void put16(std::vector<std::uint8_t>& b, std::size_t at, std::uint16_t v) {
  b[at] = static_cast<std::uint8_t>(v);
  b[at + 1] = static_cast<std::uint8_t>(v >> 8);
}
void put32(std::vector<std::uint8_t>& b, std::size_t at, std::uint32_t v) {
  put16(b, at, static_cast<std::uint16_t>(v));
  put16(b, at + 2, static_cast<std::uint16_t>(v >> 16));
}
void row(std::vector<std::uint8_t>& b, std::size_t at, std::uint32_t type, std::uint16_t action, std::uint32_t parameter) {
  put32(b, at, type);
  put16(b, at + 4, 0x20);
  put16(b, at + 6, 0);
  put16(b, at + 8, 0xFFFF);
  put16(b, at + 10, action);
  put32(b, at + 12, parameter);
}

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

TEST(treasure_scan_finds_chest_rows_and_nothing_else) {
  std::vector<std::uint8_t> b(16 * 6, 0);
  row(b, 0, 4, 4, 0x020D00CEu);        // A chest: flag 0x20d, item 0xce.
  row(b, 16, 4, 0x81, 0x02000000u);    // Type 4 but another action.
  row(b, 32, 9, 4, 0x02100001u);       // Another type.
  row(b, 48, 4, 4, 0x01000005u);       // A flag below the chests'.
  row(b, 64, 4, 4, 0x0332FFF9u);       // Coins.
  const std::vector<Chest> chests = Treasure::scan(bd::ByteSpan(b.data(), b.size()));
  CHECK(chests.size() == 2);
  CHECK(chests[0].flag == 0x20D && chests[0].item == 0xCE && !chests[0].coins());
  CHECK(chests[1].flag == 0x332 && chests[1].coins());
}

TEST(treasure_reads_the_flags_of_a_loaded_game) {
  Memory m;
  CHECK(!Treasure::read(m).has_value());
  m.write32(0x027FFE0C, 0x50354F42);
  m.write32(0x0207B22C, 0x4D);  // A first name: a game is loaded.
  m.write32(bd::game::kEuropeGame.flags() + 4 * (0x200 / 32), 0x3);         // Flags 0x200, 0x201.
  m.write32(bd::game::kEuropeGame.flags() + 4 * (0x332 / 32), 1u << (0x332 % 32));
  const auto opened = Treasure::read(m);
  CHECK(opened.has_value());
  CHECK(opened->test(0) && opened->test(1) && !opened->test(2));
  CHECK(opened->test(0x332 - 0x200));
  CHECK(opened->count() == 3);
}
