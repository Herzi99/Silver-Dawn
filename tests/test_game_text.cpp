#include <string>
#include <cstdint>
#include <vector>

#include "assets/game_text.h"
#include "test.h"

TEST(game_text_reads_offsets_and_utf16_texts) {
  // Three texts: "Ab", a missing one, "Ü" with a control code in it.
  std::vector<std::uint8_t> f;
  const auto put32 = [&](std::uint32_t v) {
    for (int i = 0; i < 4; ++i) f.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
  };
  const auto put16 = [&](std::uint16_t v) {
    f.push_back(static_cast<std::uint8_t>(v));
    f.push_back(static_cast<std::uint8_t>(v >> 8));
  };
  put32(12);
  put32(0xFFFFFFFFu);
  put32(18);
  put16('A');
  put16('b');
  put16(0);
  put16(0xF000);  // A control: left out.
  put16(0xDC);
  put16(0);
  const auto texts = bd::assets::parse_game_text(bd::ByteSpan(f.data(), f.size()));
  CHECK(texts);
  CHECK(texts.value().size() == 3);
  CHECK(texts.value()[0] == "Ab");
  CHECK(texts.value()[1].empty());
  CHECK(texts.value()[2] == "\xC3\x9C");
}

TEST(game_text_fills_in_place_names) {
  std::vector<std::uint8_t> f;
  const auto put16 = [&](std::uint16_t v) {
    f.push_back(static_cast<std::uint8_t>(v));
    f.push_back(static_cast<std::uint8_t>(v >> 8));
  };
  put16(4);
  put16(0);
  put16(0xF01C);  // The place name number 2.
  put16(2);
  for (const char c : std::string(" Ruins")) put16(static_cast<std::uint16_t>(c));
  put16(0);
  std::vector<std::string> places(bd::assets::kFirstPlace + 3);
  places[bd::assets::kFirstPlace + 2] = "Harapa";
  const auto filled = bd::assets::parse_game_text(bd::ByteSpan(f.data(), f.size()), &places);
  CHECK(filled && filled.value().size() == 1 && filled.value()[0] == "Harapa Ruins");
  const auto bare = bd::assets::parse_game_text(bd::ByteSpan(f.data(), f.size()));
  CHECK(bare && bare.value()[0] == " Ruins");
}
