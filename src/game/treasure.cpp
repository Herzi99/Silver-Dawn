#include "game/treasure.h"

#include <algorithm>
#include <map>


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

std::vector<AreaMap> area_maps(const rom::Rom& rom) {
  // The area table (in the ARM9 program) gives each area's code overlay and
  // map; the field's table of map files (in overlay 0) the map's folder.
  // Where they are in the European release and in the American (whose ARM9
  // program is 0xC0 bytes shorter before the table, its overlay 0 0xE0 bytes
  // before its own); the numbers of the map files in each are the release's
  // own, the areas' numbers and the folders' names the same in both.
  std::vector<AreaMap> areas;
  const Release release = release_of(rom.header().game_code, rom.header().rom_version);
  if (release == Release::Other) return areas;
  const std::size_t area_table = release == Release::Europe ? 433656 : 433464;
  const std::size_t map_folders = release == Release::Europe ? 842636 : 842412;
  constexpr std::size_t kMaps = 445;
  constexpr std::uint32_t kFirstMapFile = 366;
  auto arm9 = rom.arm9_decompressed();
  const rom::Overlay* field = nullptr;
  for (const rom::Overlay& o : rom.arm9_overlays())
    if (o.id == 0) field = &o;
  auto ov0 = field != nullptr ? rom.load_overlay(*field) : Result<rom::OverlayImage>(Error{ErrorCode::NotFound, ""});
  if (!arm9 || !ov0 || arm9.value().size() < area_table + 12 * kAreaCount ||
      ov0.value().data.size() < map_folders + 4 * kMaps)
    return areas;
  const ByteSpan a9(arm9.value().data(), arm9.value().size());
  const ByteSpan o0(ov0.value().data.data(), ov0.value().data.size());
  areas.resize(kAreaCount);
  for (std::size_t a = 0; a < kAreaCount; ++a) {
    areas[a].overlay = u32(a9, area_table + 12 * a);
    const std::uint16_t map = u16(a9, area_table + 12 * a + 6);
    if (map >= kMaps) continue;
    const std::int32_t v = static_cast<std::int32_t>(u32(o0, map_folders + 4 * map));
    if (v <= 0) continue;
    const std::string* path = rom.fs().path_of(static_cast<std::uint16_t>(static_cast<std::uint32_t>(v) + kFirstMapFile));
    if (path == nullptr) continue;
    std::string_view folder(*path);
    if (const auto slash = folder.rfind('/'); slash != std::string_view::npos) folder = folder.substr(0, slash);
    if (const auto slash = folder.rfind('/'); slash != std::string_view::npos) folder = folder.substr(slash + 1);
    areas[a].folder = std::string(folder);
  }
  return areas;
}

std::vector<Chest> Treasure::find(const rom::Rom& rom) {
  std::map<std::uint16_t, Chest> by_flag;
  for (const rom::Overlay& overlay : rom.arm9_overlays()) {
    if (overlay.id == 0) continue;  // The field's own code: no area's tables.
    auto image = rom.load_overlay(overlay);
    if (!image) continue;
    for (Chest chest : scan(ByteSpan(image.value().data.data(), image.value().data.size()))) {
      chest.overlay = overlay.id;
      by_flag.emplace(chest.flag, chest);  // The first row of a flag wins.
    }
  }
  // The places, by the area code overlay of each area and its map's folder.
  std::map<std::uint32_t, int> place_of_overlay;
  for (const AreaMap& area : area_maps(rom)) {
    if (area.folder.empty() || place_of_overlay.contains(area.overlay)) continue;
    const int place = place_of_folder(area.folder);
    if (place >= 0) place_of_overlay[area.overlay] = place;
  }
  std::vector<Chest> out;
  out.reserve(by_flag.size());
  for (auto [flag, chest] : by_flag) {
    if (const auto p = place_of_overlay.find(chest.overlay); p != place_of_overlay.end()) chest.place = p->second;
    out.push_back(chest);
  }
  return out;
}

int Treasure::place_of_folder(std::string_view folder) {
  // The folders' first parts, and the place each is in (found from the
  // areas' order, their texts and the game's own place names).
  struct Code {
    std::string_view code;
    int place;
  };
  static constexpr Code kCodes[] = {
      {"goma_road", 17}, {"goma", 6},       {"ayks_frst", 7},  {"tink", 9},        {"wdmn", 18},
      {"gate", 19},      {"gnp_ruin", 20},  {"gnp_cave", 21},  {"hrpr_ruin", 24},  {"hrpr", 23},
      {"crid_road", 25}, {"crid", 27},      {"ton_road", 28},  {"ayty", 30},       {"ccho", 32},
      {"barai", 33},     {"urbrs", 34},     {"ton_ruin", 35},  {"nw_cave", 36},    {"trya", 37},
      {"tepe", 38},      {"brfn_ruin", 41}, {"brfn", 42},      {"brdr_cave", 44},  {"brdr", 43},
      {"urgo", 47},      {"saha", 49},      {"crma_frst", 53}, {"crma", 50},       {"yume_dun", 51},
      {"rock_mt", 54},   {"irie_cave", 59}, {"oha", 60},       {"ymti_ruin", 73},  {"ymti", 62},
      {"tnfn", 65},      {"ryu", kIslandNearTonfon},           {"cmpa_cave", 68},  {"cmpa", 67},
      {"hksi_srin", 70}, {"gaia_cave", 71}, {"kazan_cave", 72}, {"bnri_wall", 74},  {"apl", 77},
      {"ghost_ship", 78}, {"oht_isl", 79},  {"trea_isl", 80},
  };
  for (const Code& c : kCodes)
    if (folder.substr(0, c.code.size()) == c.code &&
        (folder.size() == c.code.size() || folder[c.code.size()] == '_'))
      return c.place;
  return -1;
}

std::optional<Treasure::Opened> Treasure::read(const GuestMemory& memory) {
  const GameAddresses* game = game_addresses(memory);
  if (game == nullptr || (memory.read32(game->first_name()) & 0xFFFF) == 0) return std::nullopt;
  Opened opened;
  for (int word = 0; word < kCount / 32; ++word) {
    const std::uint32_t bits = memory.read32(game->flags() + 4u * static_cast<std::uint32_t>(kFirstFlag / 32 + word));
    for (int b = 0; b < 32; ++b)
      if ((bits >> b) & 1u) opened.set(static_cast<std::size_t>(word * 32 + b));
  }
  return opened;
}

}  // namespace bd::game
