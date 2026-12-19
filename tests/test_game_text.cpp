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
  put16(0xF01C);
  put16(0xDC);
  put16(0);
  const auto texts = bd::assets::parse_game_text(bd::ByteSpan(f.data(), f.size()));
  CHECK(texts);
  CHECK(texts.value().size() == 3);
  CHECK(texts.value()[0] == "Ab");
  CHECK(texts.value()[1].empty());
  CHECK(texts.value()[2] == "\xC3\x9C");
}
