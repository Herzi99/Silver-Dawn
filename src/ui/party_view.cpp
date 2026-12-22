#include "ui/party_view.h"

#include "game/party_extension.h"
#include "game/release.h"

namespace bd::ui {
namespace {

constexpr std::uint32_t kOrderOffset = 0x2BEE;
constexpr int kMostMembers = 8;

std::uint32_t u8_at(std::span<const std::uint8_t> ram, std::uint32_t address) {
  const std::uint32_t i = address - kMainRamStart;
  return i < ram.size() ? ram[i] : 0;
}
int s16_at(std::span<const std::uint8_t> ram, std::uint32_t address) {
  return static_cast<std::int16_t>(u8_at(ram, address) | u8_at(ram, address + 1) << 8);
}

void append_utf8(std::string& out, std::uint32_t c) {
  if (c < 0x80) {
    out += static_cast<char>(c);
  } else if (c < 0x800) {
    out += static_cast<char>(0xC0 | c >> 6);
    out += static_cast<char>(0x80 | (c & 0x3F));
  } else {
    out += static_cast<char>(0xE0 | c >> 12);
    out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (c & 0x3F));
  }
}

std::uint32_t u32_at(std::span<const std::uint8_t> ram, std::uint32_t address) {
  return u8_at(ram, address) | u8_at(ram, address + 1) << 8 | u8_at(ram, address + 2) << 16 | u8_at(ram, address + 3) << 24;
}

}  // namespace

std::uint32_t game_state(std::span<const std::uint8_t> ram) {
  // The header's copy is at the end of the 4 MiB (0x027FFE00 is a mirror
  // of 0x023FFE00).
  constexpr std::uint32_t kMirror = 0x00400000;
  const game::GameAddresses* game = game::game_addresses(
      game::release_of(u32_at(ram, game::kGameCodeAddress - kMirror), u32_at(ram, game::kVersionWord - kMirror)));
  return game != nullptr ? game->state : 0;
}

std::vector<PartyMember> read_party(std::span<const std::uint8_t> ram) {
  std::vector<PartyMember> party;
  const std::uint32_t state = game_state(ram);
  if (state == 0 || ram.size() < state + kOrderOffset + kMostMembers - kMainRamStart) return party;
  // The party in its order (a mod's party of more than eight from its own
  // block, game/party_extension.h): its first eight.
  const game::PartyExtension::Read8 read = [ram](std::uint32_t a) { return static_cast<std::uint8_t>(u8_at(ram, a)); };
  for (const int who : game::PartyExtension::order(read, state)) {
    if (static_cast<int>(party.size()) >= kMostMembers) break;
    const std::uint32_t at = game::PartyExtension::record(state, who);
    PartyMember m;
    m.who = who;
    m.face = game::PartyExtension::base(read, state, who);
    if (m.face < 0) return {};
    for (std::uint32_t i = 0; i < 20; ++i) {
      const std::uint32_t c = u8_at(ram, at + 2 * i) | u8_at(ram, at + 2 * i + 1) << 8;
      if (c == 0) break;
      append_utf8(m.name, c);
    }
    m.level = static_cast<int>(u8_at(ram, at + 0x28));
    m.max_hp = s16_at(ram, at + 0x4E);
    m.max_pp = s16_at(ram, at + 0x50);
    m.hp = s16_at(ram, at + 0x52);
    m.pp = s16_at(ram, at + 0x54);
    // Not yet a party: no name, or numbers no character has.
    if (m.name.empty() || m.level < 1 || m.level > 99 || m.max_hp < 1 || m.hp < 0 || m.hp > m.max_hp || m.pp < 0 ||
        m.max_pp < 0 || m.pp > m.max_pp)
      return {};
    party.push_back(std::move(m));
  }
  return party;
}

}  // namespace bd::ui
