#include "assets/game_text.h"

#include <algorithm>
#include <array>
#include <cstdint>

#include "rom/compression.h"

namespace bd::assets {

namespace {

std::uint32_t le32(ByteSpan d, std::size_t at) {
  return static_cast<std::uint32_t>(d[at]) | (static_cast<std::uint32_t>(d[at + 1]) << 8) |
         (static_cast<std::uint32_t>(d[at + 2]) << 16) | (static_cast<std::uint32_t>(d[at + 3]) << 24);
}

void append_utf8(std::string& out, std::uint32_t c) {
  if (c < 0x80) {
    out += static_cast<char>(c);
  } else if (c < 0x800) {
    out += static_cast<char>(0xC0 | (c >> 6));
    out += static_cast<char>(0x80 | (c & 0x3F));
  } else {
    out += static_cast<char>(0xE0 | (c >> 12));
    out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (c & 0x3F));
  }
}

// The numbers a language's files may have, most likely first. The European
// release has German 2, French 3, Italian 4, English 6 and Spanish 7 (its 5
// is empty).
std::vector<int> numbers_of(nds::UserSettings::Language language) {
  using L = nds::UserSettings::Language;
  switch (language) {
    case L::German: return {2};
    case L::French: return {3, 2};
    case L::Italian: return {4};
    case L::Spanish: return {7, 5};
    case L::Japanese: return {0};
    default: return {6, 1};
  }
}

}  // namespace

namespace {

// The texts of msg_<name>.dat<n>, or an error where the ROM has none: a
// language the release does not have is a file of one empty text.
Result<std::vector<std::string>> read_texts(const rom::Rom& rom, std::string_view name, int n,
                                            const std::vector<std::string>* places) {
  const std::string path = "data/msg/msg_" + std::string(name) + ".dat" + std::to_string(n);
  const rom::NamedFile* named = rom.fs().find(path);
  if (named == nullptr) return Error{ErrorCode::NotFound, path};
  auto file = rom.file(named->file_id);
  if (!file) return file.error();
  auto texts = parse_game_text(file.value(), places);
  if (texts && texts.value().size() <= 1) return Error{ErrorCode::NotFound, path + " is empty"};
  return texts;
}

// Whether the game shows its texts in the language of file number `n`: the
// release has its kernel text (names of characters, Djinn, items) in it.
// The American release has English (1) and Spanish (5) only, and shows
// English for any other language the console is set to, but some files
// (msg_field) it has in every number, the others' translations left in:
// those are not what the game shows.
bool shows_language(const rom::Rom& rom, int n) { return static_cast<bool>(read_texts(rom, "kernel", n, nullptr)); }

}  // namespace

Result<std::vector<std::string>> parse_game_text(ByteSpan file, const std::vector<std::string>* places) {
  std::vector<std::uint8_t> unpacked;
  ByteSpan d = file;
  if (!file.empty() && file[0] == 0x40) {
    auto out = rom::lz40_decompress(file);
    if (!out) return out.error();
    unpacked = std::move(out.value());
    d = ByteSpan(unpacked.data(), unpacked.size());
  }
  if (d.size() < 4) return Error{ErrorCode::Corrupt, "a game text file too short"};
  // The offsets end where the first text begins.
  std::size_t first = d.size();
  for (std::size_t i = 0; i + 4 <= d.size() && i < first; i += 4) {
    const std::uint32_t o = le32(d, i);
    if (o != 0xFFFFFFFFu && o >= 4 && o < first) first = o;
  }
  std::vector<std::string> texts;
  texts.reserve(first / 4);
  for (std::size_t i = 0; i + 4 <= first; i += 4) {
    const std::uint32_t o = le32(d, i);
    std::string text;
    if (o != 0xFFFFFFFFu && o < d.size()) {
      for (std::size_t at = o; at + 1 < d.size(); at += 2) {
        const std::uint32_t c = static_cast<std::uint32_t>(d[at]) | (static_cast<std::uint32_t>(d[at + 1]) << 8);
        if (c == 0) break;
        if (c == kPlaceControl && at + 3 < d.size()) {
          const std::size_t n = static_cast<std::size_t>(d[at + 2]) | (static_cast<std::size_t>(d[at + 3]) << 8);
          if (places != nullptr && kFirstPlace + n < places->size()) text += (*places)[kFirstPlace + n];
          at += 2;
          continue;
        }
        if ((c >= 0xF000 && c <= 0xF1FF) || (c >= 0xD800 && c <= 0xDFFF)) continue;
        append_utf8(text, c);
      }
    }
    texts.push_back(std::move(text));
  }
  return texts;
}

Result<std::vector<std::string>> read_game_text(const rom::Rom& rom, std::string_view name,
                                                nds::UserSettings::Language language, bool fill_places) {
  std::vector<std::string> places;
  if (fill_places)
    if (auto field = read_game_text(rom, "field", language)) places = std::move(field.value());
  // The language's numbers the release shows, then English's it shows; and
  // the same unchecked last (a game without kernel texts in those numbers).
  std::vector<int> numbers;
  for (const int n : numbers_of(language))
    if (shows_language(rom, n)) numbers.push_back(n);
  for (const int n : numbers_of(nds::UserSettings::Language::English))
    if (shows_language(rom, n)) numbers.push_back(n);
  for (const int n : numbers_of(language)) numbers.push_back(n);
  for (const int n : numbers_of(nds::UserSettings::Language::English)) numbers.push_back(n);
  for (const int n : numbers) {
    auto texts = read_texts(rom, name, n, fill_places ? &places : nullptr);
    if (texts) return texts;
  }
  return Error{ErrorCode::NotFound, "the ROM has no text msg_" + std::string(name)};
}

}  // namespace bd::assets
