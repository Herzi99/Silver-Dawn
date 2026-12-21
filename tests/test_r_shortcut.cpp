#include <cstdint>
#include <string>
#include <vector>

#include "game/r_shortcut.h"
#include "test.h"

namespace {

using bd::game::RShortcut;

// A message file of `texts`, as the game keeps them: an offset a text, then
// each text in UTF-16 with its 0.
std::vector<std::uint8_t> message_file(const std::vector<std::u16string>& texts) {
  std::vector<std::uint8_t> file(4 * texts.size());
  for (std::size_t t = 0; t < texts.size(); ++t) {
    const auto at = static_cast<std::uint32_t>(file.size());
    for (int i = 0; i < 4; ++i) file[4 * t + i] = static_cast<std::uint8_t>(at >> (8 * i));
    for (const char16_t c : texts[t]) {
      file.push_back(static_cast<std::uint8_t>(c));
      file.push_back(static_cast<std::uint8_t>(c >> 8));
    }
    file.push_back(0);
    file.push_back(0);
  }
  return file;
}

// Text `t` of a message file.
std::u16string text_of(const std::vector<std::uint8_t>& file, std::size_t t) {
  std::size_t at = static_cast<std::size_t>(file[4 * t]) | static_cast<std::size_t>(file[4 * t + 1]) << 8 |
                   static_cast<std::size_t>(file[4 * t + 2]) << 16 | static_cast<std::size_t>(file[4 * t + 3]) << 24;
  std::u16string text;
  for (; at + 1 < file.size(); at += 2) {
    const auto c = static_cast<char16_t>(file[at] | file[at + 1] << 8);
    if (c == 0) break;
    text += c;
  }
  return text;
}

}  // namespace

TEST(r_shortcut_changes_the_texts_and_moves_those_after_them) {
  std::vector<std::u16string> texts(RShortcut::kHelpText + 2, u"x");
  texts[RShortcut::kBarText] = u"   Mit \uF0172 oder \uF0173 verknüpfen";
  texts[RShortcut::kBarText + 1] = u"next";
  texts[RShortcut::kHelpText] = u"auch mit \uF0172 und \uF0173 verknüpfen.";
  texts[RShortcut::kHelpText + 1] = u"last";
  std::vector<std::uint8_t> file = message_file(texts);
  // As in the game's files, the last offset is 0xFFFFFFFF, past every text.
  const std::size_t last = texts.size() - 1;
  for (int i = 0; i < 4; ++i) file[4 * last + i] = 0xFF;
  CHECK(RShortcut::change_texts(file) == 2);
  CHECK(text_of(file, RShortcut::kBarText) == u"         Mit \uF0172 verknüpfen");
  CHECK(text_of(file, RShortcut::kBarText + 1) == u"next");
  CHECK(text_of(file, RShortcut::kHelpText) == u"auch mit \uF0172 verknüpfen.");
  CHECK(file[4 * last] == 0xFF && file[4 * last + 1] == 0xFF && file[4 * last + 2] == 0xFF && file[4 * last + 3] == 0xFF);
  CHECK(text_of(file, 0) == u"x");
  // Once changed, nothing more to change.
  CHECK(RShortcut::change_texts(file) == 0);
}

TEST(r_shortcut_leaves_a_text_that_is_not_the_release_s) {
  std::vector<std::u16string> texts(RShortcut::kHelpText + 1, u"x");
  texts[RShortcut::kBarText] = u"Set shortcuts for \uF0172 and \uF0173!";
  std::vector<std::uint8_t> file = message_file(texts);
  const std::vector<std::uint8_t> before = file;
  CHECK(RShortcut::change_texts(file) == 0);
  CHECK(file == before);
  // Too short a file for the texts: nothing.
  std::vector<std::uint8_t> short_file = message_file({u"a", u"b"});
  CHECK(RShortcut::change_texts(short_file) == 0);
}

TEST(r_shortcut_every_text_names_l_and_not_r) {
  for (const RShortcut::TextChange& change : RShortcut::text_changes()) {
    CHECK(change.from.find(u"\uF0173") != std::u16string_view::npos);
    CHECK(change.to.find(u"\uF0173") == std::u16string_view::npos);
    CHECK(change.to.find(u"\uF0172") != std::u16string_view::npos);
  }
}
