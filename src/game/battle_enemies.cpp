#include "game/battle_enemies.h"

namespace bd::game {

namespace {

std::uint16_t read16(const GuestMemory& memory, std::uint32_t address) {
  const std::uint32_t word = memory.read32(address & ~3u);
  return static_cast<std::uint16_t>((address & 2) != 0 ? word >> 16 : word & 0xFFFF);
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

}  // namespace

bool BattleEnemies::read_record(const GuestMemory& memory, std::uint32_t at, BattleEnemy& out) {
  out = BattleEnemy{};
  for (int i = 0; i < kNameLength; ++i) {
    const std::uint16_t c = read16(memory, at + 2u * static_cast<std::uint32_t>(i));
    if (c == 0) break;
    // Letters, digits, spaces and the like; not the game's control codes.
    if (c < 0x20 || (c >= 0xD800 && c < 0xE000) || c >= 0xF000) return false;
    append_utf8(out.name, c);
  }
  out.level = read16(memory, at + kLevel);
  out.most_hp = read16(memory, at + kMostHp);
  out.id = memory.read32(at + kId);
  out.hp = read16(memory, at + kHp);
  return !out.name.empty() && out.level >= 1 && out.level <= 99 && out.most_hp >= 1 && out.most_hp <= 9999 &&
         out.hp <= out.most_hp;
}

std::vector<BattleEnemy> BattleEnemies::read(const GuestMemory& memory) {
  std::vector<BattleEnemy> enemies;
  if (memory.read32(kGameCodeAddress) != kGameCode || ((memory.read32(kVersionWord) >> 16) & 0xFF) != 0)
    return enemies;
  for (int slot = 0; slot < kSlots; ++slot) {
    BattleEnemy e;
    if (read_record(memory, kFirstRecord + static_cast<std::uint32_t>(slot) * kRecordSize, e))
      enemies.push_back(std::move(e));
  }
  return enemies;
}

}  // namespace bd::game
