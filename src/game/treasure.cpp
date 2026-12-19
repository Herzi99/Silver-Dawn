#include "game/treasure.h"

#include <algorithm>
#include <map>

#include "game/djinn_count.h"

namespace bd::game {

namespace {
std::uint16_t u16(ByteSpan b, std::size_t at) { return static_cast<std::uint16_t>(b[at] | b[at + 1] << 8); }
std::uint32_t u32(ByteSpan b, std::size_t at) { return u16(b, at) | static_cast<std::uint32_t>(u16(b, at + 2)) << 16; }
}  // namespace

std::vector<Chest> Treasure::scan(ByteSpan overlay) {
  std::vector<Chest> out;
  for (std::size_t at = 0; at + 16 <= overlay.size(); at += 4) {
    if (u32(overlay, at) != 4 || u16(overlay, at + 8) != 0xFFFF || u16(overlay, at + 10) != 4) continue;
    const std::uint32_t parameter = u32(overlay, at + 12);
    const int flag = static_cast<int>(parameter >> 16);
    if (flag < kFirstFlag || flag > kLastFlag) continue;
    out.push_back(Chest{static_cast<std::uint16_t>(flag), static_cast<std::uint16_t>(parameter & 0xFFFF)});
  }
  return out;
}

std::vector<Chest> Treasure::find(const rom::Rom& rom) {
  std::map<std::uint16_t, Chest> by_flag;
  for (const rom::Overlay& overlay : rom.arm9_overlays()) {
    if (overlay.id == 0) continue;  // The field's own code: no area's tables.
    auto image = rom.load_overlay(overlay);
    if (!image) continue;
    for (const Chest& chest : scan(ByteSpan(image.value().data.data(), image.value().data.size())))
      by_flag.emplace(chest.flag, chest);  // The first row of a flag wins.
  }
  std::vector<Chest> out;
  out.reserve(by_flag.size());
  for (const auto& [flag, chest] : by_flag) out.push_back(chest);
  return out;
}

std::optional<Treasure::Opened> Treasure::read(const GuestMemory& memory) {
  if (memory.read32(DjinnCount::kGameCodeAddress) != DjinnCount::kGameCode ||
      ((memory.read32(DjinnCount::kVersionWord) >> 16) & 0xFF) != 0)
    return std::nullopt;
  if ((memory.read32(DjinnCount::kFirstNameAddress) & 0xFFFF) == 0) return std::nullopt;
  Opened opened;
  for (int word = 0; word < kCount / 32; ++word) {
    const std::uint32_t bits = memory.read32(kFlags + 4u * static_cast<std::uint32_t>(kFirstFlag / 32 + word));
    for (int b = 0; b < 32; ++b)
      if ((bits >> b) & 1u) opened.set(static_cast<std::size_t>(word * 32 + b));
  }
  return opened;
}

}  // namespace bd::game
