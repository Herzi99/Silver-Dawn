// The party as the side column's menu reads it, and the game's textures:
// made-up memory and pictures laid out as the game's.
#include <vector>

#include "assets/texture_picture.h"
#include "test.h"
#include "ui/party_view.h"

using bd::ui::read_party;

namespace {

constexpr std::uint32_t kState = 0x0207B204 - 0x02000000;
constexpr std::uint32_t kGameCode = 0x027FFE0C - 0x02400000;  // The header's copy, in the mirror.

void put(std::vector<std::uint8_t>& ram, std::uint32_t at, std::uint32_t value, unsigned bytes) {
  for (unsigned i = 0; i < bytes; ++i) ram[at + i] = static_cast<std::uint8_t>(value >> (8 * i));
}

void character(std::vector<std::uint8_t>& ram, int who, const char16_t* name, int level, int hp, int max_hp, int pp,
               int max_pp) {
  const std::uint32_t at = kState + 0x28 + static_cast<std::uint32_t>(who) * 0x15C;
  for (std::uint32_t i = 0; name[i] != 0; ++i) put(ram, at + 2 * i, name[i], 2);
  put(ram, at + 0x28, static_cast<std::uint32_t>(level), 1);
  put(ram, at + 0x4E, static_cast<std::uint32_t>(max_hp), 2);
  put(ram, at + 0x50, static_cast<std::uint32_t>(max_pp), 2);
  put(ram, at + 0x52, static_cast<std::uint32_t>(hp), 2);
  put(ram, at + 0x54, static_cast<std::uint32_t>(pp), 2);
}

}  // namespace

TEST(party_view_reads_the_party_in_its_order) {
  std::vector<std::uint8_t> ram(4 << 20, 0);
  put(ram, kGameCode, 0x50354F42, 4);  // "BO5P".
  character(ram, 0, u"Matthew", 3, 41, 52, 19, 19);
  character(ram, 2, u"Karis", 4, 0, 40, 5, 30);
  for (int i = 0; i < 8; ++i) put(ram, kState + 0x2BEE + static_cast<std::uint32_t>(i), 0xFF, 1);
  put(ram, kState + 0x2BEE, 2, 1);
  put(ram, kState + 0x2BEF, 0, 1);
  const auto party = read_party(ram);
  REQUIRE(party.size() == 2);
  CHECK(party[0].name == "Karis" && party[0].who == 2 && party[0].hp == 0 && party[0].max_pp == 30);
  CHECK(party[1].name == "Matthew" && party[1].level == 3 && party[1].hp == 41 && party[1].max_hp == 52);
}

TEST(party_view_reads_the_american_release_at_its_own_state) {
  std::vector<std::uint8_t> ram(4 << 20, 0);
  const std::uint32_t usa = 0x0207B144 - 0x02000000;
  put(ram, kGameCode, 0x45354F42, 4);  // "BO5E".
  const std::uint32_t at = usa + 0x28;
  for (std::uint32_t i = 0; u"Rief"[i] != 0; ++i) put(ram, at + 2 * i, u"Rief"[i], 2);
  put(ram, at + 0x28, 5, 1);
  put(ram, at + 0x4E, 40, 2);
  put(ram, at + 0x52, 30, 2);
  for (int i = 0; i < 8; ++i) put(ram, usa + 0x2BEE + static_cast<std::uint32_t>(i), 0xFF, 1);
  put(ram, usa + 0x2BEE, 0, 1);
  const auto party = read_party(ram);
  REQUIRE(party.size() == 1);
  CHECK(party[0].name == "Rief" && party[0].hp == 30);
  put(ram, kGameCode, 0x4A354F42, 4);  // "BO5J": not known.
  CHECK(read_party(ram).empty());
}

TEST(party_view_finds_none_in_memory_that_is_no_party) {
  std::vector<std::uint8_t> ram(4 << 20, 0);
  put(ram, kGameCode, 0x50354F42, 4);
  CHECK(read_party(ram).empty());  // Character 0, nameless.
  put(ram, kState + 0x2BEE, 9, 1);
  CHECK(read_party(ram).empty());  // No such character.
  CHECK(read_party(std::vector<std::uint8_t>(16, 0)).empty());
}

TEST(texture_picture_decodes_the_formats) {
  const std::vector<std::uint8_t> palette = {0, 0, 0x1F, 0, 0xE0, 0x03};  // Colour 1 red, 2 green.
  const std::vector<std::uint8_t> four = {0x21, 0x00};  // Pixels 1, 2, 0, 0.
  auto p = bd::assets::decode_texture(four, palette, 2, bd::assets::TextureFormat::Palette16);
  REQUIRE(static_cast<bool>(p));
  CHECK(p.value().width == 2 && p.value().height == 2);
  CHECK(p.value().rgba[0] == 255 && p.value().rgba[3] == 255);  // Red.
  CHECK(p.value().rgba[5] == 255 && p.value().rgba[4] == 0);    // Green.
  CHECK(p.value().rgba[11] == 0);                               // Colour 0: see-through.
  const std::vector<std::uint8_t> a3i5 = {0xE1, 0x22};  // Colour 1 opaque; colour 2 at 1/7.
  auto q = bd::assets::decode_texture(a3i5, palette, 2, bd::assets::TextureFormat::A3I5);
  REQUIRE(static_cast<bool>(q));
  CHECK(q.value().rgba[3] == 255 && q.value().rgba[7] == 36);
  CHECK(!bd::assets::decode_texture(four, palette, 3, bd::assets::TextureFormat::Palette16));
}

// The side column's Djinn and chest counters: none before a game is loaded
// (the title, where memory holds no game of the player's), as the party,
// and none while a count is not known.
TEST(side_counters_wait_for_a_loaded_game) {
  using bd::ui::shown_count;
  CHECK(shown_count(false, true, 0) == -1);  // The title: not "Djinn 0/72".
  CHECK(shown_count(false, true, 14) == -1);
  CHECK(shown_count(true, false, 14) == -1);
  CHECK(shown_count(true, true, 0) == 0);
  CHECK(shown_count(true, true, 14) == 14);
  static_assert(shown_count(false, false, 3) == -1);
}
