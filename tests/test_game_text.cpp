#include <string>
#include <cstdint>
#include <vector>

#include "assets/game_text.h"
#include "rom/rom.h"
#include "rom_builder.h"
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

namespace {

// A message file of `texts` (uncompressed).
std::vector<std::uint8_t> text_file(const std::vector<std::string>& texts) {
  std::vector<std::uint8_t> f(4 * texts.size());
  std::vector<std::uint8_t> body;
  for (std::size_t i = 0; i < texts.size(); ++i) {
    const std::uint32_t at = static_cast<std::uint32_t>(f.size() + body.size());
    for (int b = 0; b < 4; ++b) f[4 * i + b] = static_cast<std::uint8_t>(at >> (8 * b));
    for (const char c : texts[i]) {
      body.push_back(static_cast<std::uint8_t>(c));
      body.push_back(0);
    }
    body.push_back(0);
    body.push_back(0);
  }
  f.insert(f.end(), body.begin(), body.end());
  return f;
}

}  // namespace

TEST(game_text_in_the_language_the_release_shows) {
  // As the American release: kernel text in English (1) and Spanish (5)
  // only, the others one empty text; msg_field in every number.
  bd_test::RomSpec spec = bd_test::default_spec();
  spec.game_code = "BO5E";
  for (int n = 0; n < 8; ++n) {
    const bool has = n == 1 || n == 5;
    spec.files.emplace_back("data/msg/msg_kernel.dat" + std::to_string(n),
                            text_file(has ? std::vector<std::string>{"Flint", n == 1 ? "en" : "es"}
                                          : std::vector<std::string>{""}));
    spec.files.emplace_back("data/msg/msg_field.dat" + std::to_string(n),
                            text_file({"field", "number " + std::to_string(n)}));
  }
  auto rom = bd::rom::Rom::from_bytes(bd_test::build_rom(spec).image);
  REQUIRE(rom.ok());
  using Language = bd::nds::UserSettings::Language;
  // German: the release shows English, so its English texts, not the German
  // left in msg_field.dat2.
  auto field = bd::assets::read_game_text(rom.value(), "field", Language::German);
  CHECK(field && field.value()[1] == "number 1");
  auto kernel = bd::assets::read_game_text(rom.value(), "kernel", Language::German);
  CHECK(kernel && kernel.value()[1] == "en");
  // Spanish it shows: its own.
  field = bd::assets::read_game_text(rom.value(), "field", Language::Spanish);
  CHECK(field && field.value()[1] == "number 5");
  kernel = bd::assets::read_game_text(rom.value(), "kernel", Language::Spanish);
  CHECK(kernel && kernel.value()[1] == "es");
  CHECK(!bd::assets::read_game_text(rom.value(), "none", Language::English));
}
