// Finding the ROM a patch was made from. A patch (.xdelta) fits only the ROM
// it was made from, and players often have more than one: the unchanged
// ROM and the ROMs of mods made from it, side by side in one folder. When a
// patch does not fit the ROM set up, the launcher looks for the one it
// fits among the ROMs it knows (the games list, the ROM a patched ROM was
// made from) and the ROMs in the set-up ROM's folder and the patch's.
//
// An .xdelta holds no checksum of the whole ROM it was made from, only
// xdelta3's Adler-32 of every window it makes: whether it fits a ROM is
// known by applying it (app/vcdiff.h refuses a patch for another ROM). A
// mod package's manifest names the SHA-1 of the ROM each patch is made
// from (ui/mod_package.h), which is compared with the ROMs' own.
//
// No user interface here, so that it can be tested with small files.
#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace bd::app {

// No DS ROM is larger (the largest chip holds 512 MiB).
inline constexpr std::uint64_t kMostRomBytes = 512ull * 1024 * 1024;
// A DS ROM's header: the game code lies at 0x0C.
inline constexpr std::uint64_t kRomHeaderBytes = 0x200;

// The game code of a ROM of Golden Sun: Dark Dawn that mods are made for,
// "BO5P" (European) or "BO5E" (American), read from its header; empty for
// any other file (smaller than a DS ROM's header, larger than any DS ROM,
// another game, the Japanese release).
std::string dark_dawn_rom_code(const std::filesystem::path& file);

// The ROMs a patch may have been made from, in the order they are tried:
// those of `first` (the ROMs the launcher knows, in its order), then the
// .nds files in `folders` by name (at most kMostRomsAFolder of each); only
// Dark Dawn ROMs (dark_dawn_rom_code), each once, never `except` (the ROM
// already tried).
inline constexpr std::size_t kMostRomsAFolder = 64;
std::vector<std::filesystem::path> patch_rom_candidates(const std::vector<std::filesystem::path>& first,
                                                        const std::vector<std::filesystem::path>& folders,
                                                        const std::filesystem::path& except);

// The SHA-1 of ROMs, kept while a file's size and time stay the same: a
// ROM of 256 MiB takes a moment to read.
class RomHashes {
 public:
  // Empty if the file cannot be read.
  std::string sha1(const std::filesystem::path& rom);
  // How often a file was read (for the tests).
  int reads() const { return reads_; }

 private:
  struct Entry {
    std::uintmax_t size = 0;
    std::filesystem::file_time_type time{};
    std::string sha1;
  };
  std::map<std::filesystem::path, Entry> known_;
  int reads_ = 0;
};

// The first of `candidates` that `patch` (a VCDIFF, .xdelta) applies to,
// with the patched ROM in `patched`; nothing if it fits none of them.
std::optional<std::filesystem::path> rom_for_vcdiff(const std::vector<std::filesystem::path>& candidates,
                                                    const std::vector<std::uint8_t>& patch,
                                                    std::vector<std::uint8_t>& patched);

// The first of `candidates` whose SHA-1 is `sha1` (in hexadecimal), of
// those whose game code is `game` (any, when empty).
std::optional<std::filesystem::path> rom_with_sha1(const std::vector<std::filesystem::path>& candidates,
                                                   std::string_view sha1, std::string_view game, RomHashes& hashes);

// The release a patch's file name names, as Silver Dusk names its patches:
// "EU" for "Probe_Mod_EU.xdelta" (or "... (EU)", "-EU"), "US" likewise;
// empty when it names none.
std::string release_named_by(const std::filesystem::path& patch);

// Which ROM each patched ROM was made from, as the launcher made them:
// rom_sources.txt in the user data folder, a line each, the patched ROM's
// path and its source's, separated by a tab; the newest first, at most
// kMostRomSources.
inline constexpr std::size_t kMostRomSources = 64;
using RomSources = std::vector<std::pair<std::filesystem::path, std::filesystem::path>>;
std::filesystem::path rom_sources_file(const std::filesystem::path& user_data);
RomSources read_rom_sources(const std::filesystem::path& file);
bool write_rom_sources(const std::filesystem::path& file, const RomSources& sources);
// `patched` made from `source`, first in the list, in place of what it
// said of `patched` before.
RomSources with_rom_source(RomSources sources, const std::filesystem::path& patched,
                           const std::filesystem::path& source);
// The ROM `patched` was made from, if the list says.
std::optional<std::filesystem::path> source_of(const RomSources& sources, const std::filesystem::path& patched);

}  // namespace bd::app
