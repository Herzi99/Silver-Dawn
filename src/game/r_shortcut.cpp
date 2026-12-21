#include "game/r_shortcut.h"

#include <algorithm>
#include <string>

#include "game/release.h"
#include "rom/compression.h"

namespace bd::game {
namespace {

// The texts as the release has them, and as they are to be: L's button is
// \uF017 and '2', R's \uF017 and '3'.
constexpr RShortcut::TextChange kChanges[] = {
    // English (msg_field.dat1 and .dat6).
    {RShortcut::kBarText, u"Set shortcuts for \uF0172 and \uF0173.", u"       Set a shortcut for \uF0172."},
    {RShortcut::kHelpText, u"Assign those to \uF0172 and \uF0173.", u"Assign one to \uF0172."},
    // German (.dat2).
    {RShortcut::kBarText, u"   Mit \uF0172 oder \uF0173 verknüpfen", u"         Mit \uF0172 verknüpfen"},
    {RShortcut::kHelpText, u"auch mit \uF0172 und \uF0173 verknüpfen.", u"auch mit \uF0172 verknüpfen."},
    // French (.dat3).
    {RShortcut::kBarText, u"\uF0172 ou \uF0173: créer un raccourci", u"       \uF0172: créer un raccourci"},
    {RShortcut::kHelpText, u"assignez-les à \uF0172 et \uF0173.", u"assignez-les à \uF0172."},
    // Italian (.dat4).
    {RShortcut::kBarText, u"Assegna la psinergia a \uF0172 o \uF0173.", u"     Assegna la psinergia a \uF0172."},
    {RShortcut::kHelpText, u"... assegnale a \uF0172 e \uF0173.", u"... assegnale a \uF0172."},
    // Spanish (.dat5 and .dat7).
    {RShortcut::kBarText, u"Configura atajos para \uF0172 y \uF0173.", u"    Configura un atajo para \uF0172."},
    {RShortcut::kHelpText, u"puedes asignarlas a los botones \uF0172 y \uF0173.", u"puedes asignarlas al botón \uF0172."},
};

std::uint32_t read32(const std::vector<std::uint8_t>& b, std::size_t at) {
  return static_cast<std::uint32_t>(b[at]) | static_cast<std::uint32_t>(b[at + 1]) << 8 |
         static_cast<std::uint32_t>(b[at + 2]) << 16 | static_cast<std::uint32_t>(b[at + 3]) << 24;
}

void put32(std::vector<std::uint8_t>& b, std::size_t at, std::uint32_t value) {
  for (int i = 0; i < 4; ++i) b[at + i] = static_cast<std::uint8_t>(value >> (8 * i));
}

}  // namespace

std::span<const RShortcut::TextChange> RShortcut::text_changes() { return kChanges; }

std::size_t RShortcut::change_texts(std::vector<std::uint8_t>& file) {
  if (file.size() < 4) return 0;
  const std::uint32_t first = read32(file, 0);
  if (first % 4 != 0 || first > file.size()) return 0;
  const std::size_t count = first / 4;
  std::size_t changed = 0;
  for (const TextChange& change : kChanges) {
    if (change.text >= count) continue;
    const std::uint32_t at = read32(file, 4 * change.text);
    // The text, with its 0, exactly as `from`.
    const std::size_t units = change.from.size() + 1;
    if (at < first || at % 2 != 0 || at + 2 * units > file.size()) continue;
    bool same = true;
    for (std::size_t i = 0; i < units && same; ++i) {
      const char16_t c = static_cast<char16_t>(file[at + 2 * i] | file[at + 2 * i + 1] << 8);
      same = c == (i < change.from.size() ? change.from[i] : u'\0');
    }
    if (!same) continue;
    std::vector<std::uint8_t> to;
    for (const char16_t c : change.to) {
      to.push_back(static_cast<std::uint8_t>(c));
      to.push_back(static_cast<std::uint8_t>(c >> 8));
    }
    to.push_back(0);
    to.push_back(0);
    const std::size_t old_size = file.size();
    const auto old_end = static_cast<std::ptrdiff_t>(at + 2 * units);
    file.erase(file.begin() + at, file.begin() + old_end);
    file.insert(file.begin() + at, to.begin(), to.end());
    // The texts after it moved by as much (not the offset past the last
    // text: 0xFFFFFFFF, in the game's files).
    const auto moved = static_cast<std::int64_t>(to.size()) - static_cast<std::int64_t>(2 * units);
    for (std::size_t t = 0; t < count; ++t) {
      const std::uint32_t o = read32(file, 4 * t);
      if (o > at && o <= old_size) put32(file, 4 * t, static_cast<std::uint32_t>(o + moved));
    }
    ++changed;
  }
  return changed;
}

std::vector<RShortcut::CartridgeChange> RShortcut::cartridge_changes(const rom::Rom& rom) {
  std::vector<CartridgeChange> changes;
  if (release_of(rom.header().game_code, rom.header().rom_version) == Release::Other) return changes;
  for (int n = 1; n <= kFiles; ++n) {
    const rom::NamedFile* named = rom.fs().find("data/msg/msg_field.dat" + std::to_string(n));
    if (named == nullptr || named->file_id >= rom.fs().ranges().size()) continue;
    auto file = rom.file(named->file_id);
    if (!file) continue;
    auto texts = rom::lz40_decompress(file.value());
    if (!texts) continue;
    std::vector<std::uint8_t> raw = std::move(texts.value());
    if (change_texts(raw) == 0) continue;
    // In the file's place (the rest of it 0), so that nothing else changes:
    // compressed again, it is a little smaller than it was.
    std::vector<std::uint8_t> packed = rom::lz40_compress(ByteSpan(raw.data(), raw.size()));
    if (packed.size() > file.value().size()) continue;
    packed.resize(file.value().size(), 0);
    changes.push_back({rom.fs().ranges()[named->file_id].offset, std::move(packed)});
  }
  return changes;
}

}  // namespace bd::game
