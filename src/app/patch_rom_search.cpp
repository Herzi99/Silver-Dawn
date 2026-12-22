#include "app/patch_rom_search.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <system_error>

#include "app/mod_install.h"
#include "app/vcdiff.h"

namespace bd::app {
namespace fs = std::filesystem;
namespace {

std::string lower(std::string text) {
  for (char& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return text;
}

std::string text_of(const fs::path& path) {
  const std::u8string u = path.u8string();
  return std::string(u.begin(), u.end());
}

fs::path path_of(const std::string& text) { return fs::path(std::u8string(text.begin(), text.end())); }

bool read_whole(const fs::path& path, std::vector<std::uint8_t>& out) {
  std::error_code ec;
  const std::uintmax_t size = fs::file_size(path, ec);
  if (ec || size > kMostRomBytes) return false;
  std::ifstream in(path, std::ios::binary);
  if (!in) return false;
  out.resize(static_cast<std::size_t>(size));
  return size == 0 || static_cast<bool>(in.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(size)));
}

// The same file, by two spellings of its path (a games list's and a
// folder's): compared by the file system where both are there.
bool same_file(const fs::path& a, const fs::path& b) {
  if (a == b) return true;
  std::error_code ec;
  const bool same = fs::equivalent(a, b, ec);
  return !ec && same;
}

}  // namespace

std::string dark_dawn_rom_code(const fs::path& file) {
  std::error_code ec;
  if (!fs::is_regular_file(file, ec)) return {};
  const std::uintmax_t size = fs::file_size(file, ec);
  if (ec || size < kRomHeaderBytes || size > kMostRomBytes) return {};
  std::ifstream in(file, std::ios::binary);
  char code[4] = {};
  in.seekg(0x0C);
  if (!in.read(code, sizeof code)) return {};
  const std::string game(code, sizeof code);
  return game == "BO5P" || game == "BO5E" ? game : std::string();
}

std::vector<fs::path> patch_rom_candidates(const std::vector<fs::path>& first, const std::vector<fs::path>& folders,
                                           const fs::path& except) {
  std::vector<fs::path> out;
  const auto take = [&](const fs::path& rom) {
    if (rom.empty() || (!except.empty() && same_file(rom, except))) return;
    for (const fs::path& there : out)
      if (same_file(there, rom)) return;
    if (dark_dawn_rom_code(rom).empty()) return;
    out.push_back(rom);
  };
  for (const fs::path& rom : first) take(rom);
  std::vector<fs::path> looked;
  for (const fs::path& folder : folders) {
    if (folder.empty() || std::any_of(looked.begin(), looked.end(), [&](const fs::path& f) { return same_file(f, folder); }))
      continue;
    looked.push_back(folder);
    std::vector<fs::path> roms;
    std::error_code ec;
    for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
      if (lower(text_of(it->path().extension())) != ".nds") continue;
      roms.push_back(it->path());
    }
    std::sort(roms.begin(), roms.end());
    if (roms.size() > kMostRomsAFolder) roms.resize(kMostRomsAFolder);
    for (const fs::path& rom : roms) take(rom);
  }
  return out;
}

std::string RomHashes::sha1(const fs::path& rom) {
  std::error_code ec;
  const std::uintmax_t size = fs::file_size(rom, ec);
  if (ec) return {};
  const fs::file_time_type time = fs::last_write_time(rom, ec);
  if (ec) return {};
  const auto known = known_.find(rom);
  if (known != known_.end() && known->second.size == size && known->second.time == time) return known->second.sha1;
  ++reads_;
  std::string hash = sha1_of_file(rom).value_or(std::string());
  if (!hash.empty()) known_[rom] = Entry{size, time, hash};
  return hash;
}

std::optional<fs::path> rom_for_vcdiff(const std::vector<fs::path>& candidates, const std::vector<std::uint8_t>& patch,
                                       std::vector<std::uint8_t>& patched) {
  std::vector<std::uint8_t> source;
  for (const fs::path& rom : candidates) {
    if (!read_whole(rom, source)) continue;
    std::string error;
    if (apply_vcdiff(source, patch, patched, error)) return rom;
  }
  patched.clear();
  return std::nullopt;
}

std::optional<fs::path> rom_with_sha1(const std::vector<fs::path>& candidates, std::string_view sha1,
                                      std::string_view game, RomHashes& hashes) {
  if (sha1.empty()) return std::nullopt;
  for (const fs::path& rom : candidates) {
    // The header first: only a ROM of the patch's release is read whole.
    if (!game.empty() && dark_dawn_rom_code(rom) != game) continue;
    if (hashes.sha1(rom) == lower(std::string(sha1))) return rom;
  }
  return std::nullopt;
}

std::string release_named_by(const fs::path& patch) {
  const std::string stem = lower(text_of(patch.stem()));
  for (const char* release : {"eu", "us"}) {
    const std::string r(release);
    if (stem.size() < r.size() + 1) continue;
    // The release as the last word of the name: "_EU", "-EU", " EU", "(EU)".
    std::string tail = stem;
    if (!tail.empty() && tail.back() == ')') tail.pop_back();
    if (tail.size() > r.size() && tail.ends_with(r)) {
      const char before = tail[tail.size() - r.size() - 1];
      if (before == '_' || before == '-' || before == ' ' || before == '(' || before == '.')
        return r == "eu" ? "EU" : "US";
    }
  }
  return {};
}

fs::path rom_sources_file(const fs::path& user_data) {
  return user_data.empty() ? fs::path() : user_data / "rom_sources.txt";
}

RomSources read_rom_sources(const fs::path& file) {
  RomSources sources;
  std::ifstream in(file, std::ios::binary);
  std::string line;
  while (sources.size() < kMostRomSources && std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    const std::size_t tab = line.find('\t');
    if (tab == std::string::npos || tab == 0 || tab + 1 >= line.size()) continue;
    sources.emplace_back(path_of(line.substr(0, tab)), path_of(line.substr(tab + 1)));
  }
  return sources;
}

bool write_rom_sources(const fs::path& file, const RomSources& sources) {
  if (file.empty()) return false;
  std::ofstream out(file, std::ios::binary | std::ios::trunc);
  for (const auto& [patched, source] : sources) out << text_of(patched) << '\t' << text_of(source) << '\n';
  return static_cast<bool>(out);
}

RomSources with_rom_source(RomSources sources, const fs::path& patched, const fs::path& source) {
  sources.erase(std::remove_if(sources.begin(), sources.end(), [&](const auto& s) { return s.first == patched; }),
                sources.end());
  sources.insert(sources.begin(), {patched, source});
  if (sources.size() > kMostRomSources) sources.resize(kMostRomSources);
  return sources;
}

std::optional<fs::path> source_of(const RomSources& sources, const fs::path& patched) {
  for (const auto& [p, source] : sources)
    if (p == patched) return source;
  return std::nullopt;
}

}  // namespace bd::app
