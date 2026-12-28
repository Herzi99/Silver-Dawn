#include "app/build_tools.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string_view>
#include <iterator>
#include <fstream>
#include <cctype>
#include <system_error>

#include "app/child_process.h"
#include "app/vcdiff.h"
#include "core/checksum.h"
#include "game_library_host.h"
#include "ui/build_progress.h"

namespace bd::app {

namespace {

bool is_builder(const std::filesystem::path& folder) {
  std::error_code ec;
  return std::filesystem::is_regular_file(folder / "tools" / "gamebuilder" / "build_game.py", ec) &&
         std::filesystem::is_regular_file(folder / "tools" / "translator" / "translate_game.py", ec) &&
         std::filesystem::is_regular_file(folder / "src" / "runtime" / "game_library_glue.cpp", ec);
}

FoundTool find_tool(const std::vector<std::vector<std::string>>& candidates, std::array<int, 3> least,
                    const char* name) {
  FoundTool best;
  best.problem = std::string(name) + " was not found";
  for (const std::vector<std::string>& command : candidates) {
    std::vector<std::string> ask = command;
    ask.emplace_back("--version");
    const ProgramOutput out = run_program(ask, 10000);
    if (!out.started || (ChildProcess::kExitCodeKnown && out.exit_code != 0)) continue;
    const auto version = ui::version_in(out.output);
    if (!version) continue;
    std::string text = std::to_string((*version)[0]) + "." + std::to_string((*version)[1]) + "." +
                       std::to_string((*version)[2]);
    if (*version < least) {
      best.problem = std::string(name) + " " + text + " was found; " + std::to_string(least[0]) + "." +
                     std::to_string(least[1]) + " or later is needed";
      continue;
    }
    best.found = true;
    best.command = command;
    best.version = text;
    best.problem.clear();
    return best;
  }
  return best;
}

}  // namespace

std::string utf8(const std::filesystem::path& path) {
  const std::u8string s = path.u8string();
  return std::string(s.begin(), s.end());
}

std::filesystem::path from_utf8(const std::string& text) {
  return std::filesystem::path(std::u8string(text.begin(), text.end()));
}

std::optional<std::filesystem::path> find_builder() {
  const char* base_text = SDL_GetBasePath();
  if (base_text == nullptr) return std::nullopt;
  const std::filesystem::path base = from_utf8(base_text);
  if (is_builder(base / "builder")) return base / "builder";
  // A build of the source tree: the program is in the build folder, which
  // is in the source tree or next to it.
  std::filesystem::path folder = base;
  for (int up = 0; up < 4 && folder.has_parent_path(); ++up) {
    if (is_builder(folder)) return folder;
    const std::filesystem::path parent = folder.parent_path();
    if (parent == folder) break;
    folder = parent;
  }
  return std::nullopt;
}

FoundTool find_python() {
#if defined(_WIN32)
  // The Python launcher first: "python" may be the Store's placeholder.
  return find_tool({{"py", "-3"}, {"python"}, {"python3"}}, {3, 10, 0}, "Python");
#else
  return find_tool({{"python3"}, {"python"}}, {3, 10, 0}, "Python");
#endif
}

std::optional<Download> python_download() {
#if defined(_WIN32) && (defined(_M_X64) || defined(__x86_64__))
  return Download{"Python 3.13.16",
                  "https://api.nuget.org/v3-flatcontainer/python/3.13.16/python.3.13.16.nupkg",
                  "95fad176338f1d6a799e45946488063f4aa61764e6cff2f132ddeffbf7a04c34",
                  14817881,
                  "tools",
                  "tools/python.exe",
                  "python-3.13.16"};
#else
  return std::nullopt;
#endif
}

std::filesystem::path tools_folder(const std::filesystem::path& user_data) {
  return user_data.empty() ? std::filesystem::path() : user_data / "tools";
}

std::filesystem::path game_library_path(const std::filesystem::path& user_data) {
  return user_data / "game" / runtime::GameLibrary::file_name();
}

std::uint32_t program_code_id(const nds::Program& program) {
  std::vector<std::uint8_t> all(program.arm9.begin(), program.arm9.end());
  for (const nds::OverlayCode& o : program.overlays) {
    const std::uint32_t head[2] = {static_cast<std::uint32_t>(o.id), o.load_address};
    for (const std::uint32_t v : head)
      for (int b = 0; b < 4; ++b) all.push_back(static_cast<std::uint8_t>(v >> (8 * b)));
    all.insert(all.end(), o.image.begin(), o.image.end());
  }
  return crc32(ByteSpan(all.data(), all.size()));
}

bool is_release_code(std::uint32_t code_id) { return code_id == kReleaseCode; }

std::string code_variant(std::uint32_t code_id) {
  if (is_release_code(code_id)) return {};
  char text[16];
  std::snprintf(text, sizeof text, "%08x", static_cast<unsigned>(code_id));
  return text;
}

std::filesystem::path game_library_build_path(const std::filesystem::path& user_data, std::uint32_t code_id) {
  const std::string variant = code_variant(code_id);
  if (variant.empty()) return game_library_path(user_data);
  return user_data / "game" / variant / runtime::GameLibrary::file_name();
}

std::string save_file_name(std::string_view game_code, std::uint32_t code_id) {
  const std::string variant = code_variant(code_id);
  return std::string(game_code) + (variant.empty() ? "" : "-" + variant) + ".sav";
}

std::uint32_t rom_data_crc(ByteSpan rom) {
  constexpr std::size_t kFrom = 0x8000;
  if (rom.size() < 0x84) return 0;
  const std::size_t used = std::min<std::size_t>(le32(rom, 0x80), rom.size());
  if (used <= kFrom) return 0;
  return crc32(rom.subspan(kFrom, used - kFrom));
}

bool is_data_mod(ByteSpan rom, std::string_view game_code) {
  const std::uint32_t release = game_code == "BO5P" ? kReleaseDataCrc : game_code == "BO5E" ? kAmericanReleaseDataCrc : 0;
  if (release == 0) return false;
  // Silver Dusk's footer, 32 bytes before the end (is_silver_dusk_rom).
  constexpr std::string_view kFoot = "SDFOOT01";
  if (rom.size() >= 32 &&
      std::equal(kFoot.begin(), kFoot.end(), rom.end() - 32, [](char a, std::uint8_t b) { return static_cast<std::uint8_t>(a) == b; }))
    return true;
  return rom_data_crc(rom) != release;
}

std::string mod_save_id(const std::filesystem::path& rom) {
  std::error_code ec;
  std::filesystem::path full = std::filesystem::absolute(rom, ec);
  if (ec) full = rom;
  std::string text = utf8(full.lexically_normal());
#if defined(_WIN32)
  // Windows' paths are the same in any case.
  for (char& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
#endif
  char id[16];
  std::snprintf(id, sizeof id, "%08x",
                static_cast<unsigned>(crc32(ByteSpan(reinterpret_cast<const std::uint8_t*>(text.data()), text.size()))));
  return id;
}

bool has_mod_save(std::string_view game_code, std::uint32_t code_id, bool mod) {
  return mod && code_id != 0 && code_id == release_code_of(game_code);
}

std::string game_save_file_name(std::string_view game_code, std::uint32_t code_id, bool mod,
                                const std::filesystem::path& rom) {
  if (!has_mod_save(game_code, code_id, mod)) return save_file_name(game_code, code_id);
  return std::string(game_code) + "-mod-" + mod_save_id(rom) + ".sav";
}

std::vector<std::filesystem::path> save_side_files(const std::filesystem::path& save) {
  std::filesystem::path fought = save, records = save;
  fought.replace_extension(".gegner.txt");
  records.replace_extension(".uebung.txt");
  return {fought, records};
}

bool take_over_shared_save(const std::filesystem::path& saves, std::string_view game_code, std::uint32_t code_id,
                           bool mod, const std::filesystem::path& rom, std::string& error) {
  error.clear();
  if (saves.empty() || !has_mod_save(game_code, code_id, mod)) return false;
  const std::filesystem::path shared = saves / save_file_name(game_code, code_id);
  const std::filesystem::path own = saves / game_save_file_name(game_code, code_id, mod, rom);
  // Only a mod with no save of its own yet: once it has one, it is its own.
  if (!take_over_save_file(shared, own, error)) return false;
  const std::vector<std::filesystem::path> from = save_side_files(shared), to = save_side_files(own);
  for (std::size_t i = 0; i < from.size(); ++i) {
    std::string side_error;
    if (!take_over_save_file(from[i], to[i], side_error) && !side_error.empty() && error.empty())
      error = utf8(from[i].filename()) + ": " + side_error;
  }
  return true;
}

std::uint32_t release_code_of(std::string_view game_code) {
  return game_code == "BO5P" ? kReleaseCode : game_code == "BO5E" ? kAmericanReleaseCode : 0;
}

std::filesystem::path release_library_path(const std::filesystem::path& user_data, std::string_view game_code) {
  const std::uint32_t release = release_code_of(game_code);
  if (release == 0) return {};
  return game_library_build_path(user_data, release);
}

std::filesystem::path release_code_path(const std::filesystem::path& user_data, std::string_view game_code) {
  // Each release has its own file; the American one's is named by its game code.
  // both-releases: the European one keeps the name it always had.
  if (game_code == "BO5P") return user_data / "game" / "release-code.bin";
  return user_data / "game" / ("release-code-" + std::string(game_code) + ".bin");
}

namespace {
constexpr std::uint32_t kCodeMagic = 0x43444253u;  // "SBDC"
void put32(std::vector<std::uint8_t>& out, std::uint32_t v) {
  for (int b = 0; b < 4; ++b) out.push_back(static_cast<std::uint8_t>(v >> (8 * b)));
}
bool get32(const std::vector<std::uint8_t>& in, std::size_t& at, std::uint32_t& v) {
  if (at + 4 > in.size()) return false;
  v = static_cast<std::uint32_t>(in[at]) | static_cast<std::uint32_t>(in[at + 1]) << 8 |
      static_cast<std::uint32_t>(in[at + 2]) << 16 | static_cast<std::uint32_t>(in[at + 3]) << 24;
  at += 4;
  return true;
}
}  // namespace

bool save_program_code(const std::filesystem::path& path, const nds::Program& program) {
  std::vector<std::uint8_t> out;
  put32(out, kCodeMagic);
  put32(out, program.arm9_load_address);
  put32(out, static_cast<std::uint32_t>(program.arm9.size()));
  out.insert(out.end(), program.arm9.begin(), program.arm9.end());
  put32(out, static_cast<std::uint32_t>(program.overlays.size()));
  for (const nds::OverlayCode& o : program.overlays) {
    put32(out, static_cast<std::uint32_t>(o.id));
    put32(out, o.load_address);
    put32(out, static_cast<std::uint32_t>(o.image.size()));
    out.insert(out.end(), o.image.begin(), o.image.end());
  }
  std::error_code ec;
  std::filesystem::create_directories(path.parent_path(), ec);
  std::filesystem::path part = path;
  part += ".new";
  {
    std::ofstream file(part, std::ios::binary | std::ios::trunc);
    file.write(reinterpret_cast<const char*>(out.data()), static_cast<std::streamsize>(out.size()));
    if (!file) return false;
  }
  std::filesystem::rename(part, path, ec);
  return !ec;
}

std::optional<nds::Program> load_program_code(const std::filesystem::path& path) {
  std::ifstream file(path, std::ios::binary);
  if (!file) return std::nullopt;
  std::vector<std::uint8_t> in((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
  std::size_t at = 0;
  std::uint32_t magic = 0, size = 0, count = 0;
  nds::Program program;
  if (!get32(in, at, magic) || magic != kCodeMagic || !get32(in, at, program.arm9_load_address) ||
      !get32(in, at, size) || at + size > in.size())
    return std::nullopt;
  program.arm9.assign(in.begin() + static_cast<std::ptrdiff_t>(at), in.begin() + static_cast<std::ptrdiff_t>(at + size));
  at += size;
  if (!get32(in, at, count) || count > 4096) return std::nullopt;
  for (std::uint32_t i = 0; i < count; ++i) {
    nds::OverlayCode o;
    std::uint32_t id = 0;
    if (!get32(in, at, id) || !get32(in, at, o.load_address) || !get32(in, at, size) || at + size > in.size())
      return std::nullopt;
    o.id = static_cast<int>(id);
    o.image.assign(in.begin() + static_cast<std::ptrdiff_t>(at), in.begin() + static_cast<std::ptrdiff_t>(at + size));
    at += size;
    program.overlays.push_back(std::move(o));
  }
  return program;
}

namespace {
bool read_file(const std::filesystem::path& p, std::vector<std::uint8_t>& out) {
  std::ifstream in(p, std::ios::binary);
  if (!in) return false;
  out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  return true;
}
}  // namespace

std::string patch_base_problem(std::string_view game_code, std::uint32_t code_id) {
  if (game_code == "BO5J")
    return "this is the Japanese version of the game; Silver Dusk makes patches for the European (BO5P) and the "
           "American (BO5E) one, whose code lies at other addresses";
  // A European or American ROM, unchanged or already changed (a mod built
  // on another mod): whether the patch was made from this very ROM, the
  // patch itself checks.
  (void)code_id;
  if (game_code != "BO5P" && game_code != "BO5E") return "this is not Golden Sun: Dark Dawn";
  return {};
}

std::string patch_base_hint(std::string_view game_code, std::uint64_t size, std::uint32_t file_crc) {
  if (game_code == "BO5P" && size == kReleaseRomSize && file_crc == kReleaseRomCrc) return {};
  char text[16];
  std::snprintf(text, sizeof text, "%08x", static_cast<unsigned>(file_crc));
  return std::string("a patch fits only the ROM it was built from, and this ROM (CRC-32 ") + text +
         (size < kReleaseRomSize ? ", trimmed" : "") +
         ") is another: choose the ROM the patch was built from, unchanged or changed as it was then";
}

bool write_patched_rom(const std::filesystem::path& rom, const std::filesystem::path& patch,
                       std::filesystem::path& written, std::string& error) {
  std::vector<std::uint8_t> source, delta, patched;
  if (!read_file(rom, source) || !read_file(patch, delta)) {
    error = "the ROM or the patch could not be read";
    return false;
  }
  if (!apply_vcdiff(source, delta, patched, error)) {
    const std::string game_code = source.size() >= 0x10 ? std::string(reinterpret_cast<const char*>(source.data()) + 0x0C, 4) : std::string();
    const std::string hint = patch_base_hint(game_code, source.size(), crc32(ByteSpan(source.data(), source.size())));
    if (!hint.empty()) error += "; " + hint;
    return false;
  }
  return write_patched_rom_bytes(rom, patch, patched, written, error);
}

bool write_patched_rom_bytes(const std::filesystem::path& rom, const std::filesystem::path& patch,
                             const std::vector<std::uint8_t>& patched, std::filesystem::path& written,
                             std::string& error) {
  const std::string stem = patch.stem().empty() ? std::string("patched") : utf8(patch.stem());
  std::filesystem::path out = rom.parent_path() / from_utf8(stem + ".nds");
  for (int n = 2;; ++n) {
    std::vector<std::uint8_t> there;
    std::error_code ec;
    if (!std::filesystem::exists(out, ec) || (read_file(out, there) && there == patched)) break;
    if (n > 99) {
      error = "too many patched ROMs of that name next to the ROM";
      return false;
    }
    out = rom.parent_path() / from_utf8(stem + " (" + std::to_string(n) + ").nds");
  }
  std::ofstream file(out, std::ios::binary | std::ios::trunc);
  file.write(reinterpret_cast<const char*>(patched.data()), static_cast<std::streamsize>(patched.size()));
  file.close();
  if (!file) {
    error = "the patched ROM could not be written";
    return false;
  }
  written = out;
  return true;
}

bool take_over_save_file(const std::filesystem::path& from, const std::filesystem::path& to, std::string& error) {
  error.clear();
  std::error_code ec;
  if (from.empty() || to.empty() || from == to || !std::filesystem::is_regular_file(from, ec) ||
      std::filesystem::exists(to, ec))
    return false;
  std::filesystem::create_directories(to.parent_path(), ec);
  if (!std::filesystem::copy_file(from, to, ec)) {
    error = ec.message();
    return false;
  }
  return true;
}

bool is_silver_dusk_rom(const std::filesystem::path& rom) {
  std::ifstream in(rom, std::ios::binary | std::ios::ate);
  if (!in) return false;
  const std::streamoff size = in.tellg();
  if (size < 32) return false;
  char foot[8] = {};
  in.seekg(size - 32);
  in.read(foot, sizeof foot);
  return in && std::string_view(foot, sizeof foot) == "SDFOOT01";
}

std::filesystem::path known_games_file(const std::filesystem::path& user_data) {
  return user_data.empty() ? std::filesystem::path() : user_data / "games.txt";
}

std::vector<KnownGame> read_known_games(const std::filesystem::path& file) {
  std::vector<KnownGame> games;
  std::ifstream in(file, std::ios::binary);
  std::string line;
  while (games.size() < kMostKnownGames && std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    std::vector<std::string> fields;
    std::size_t from = 0;
    for (int i = 0; i < 3; ++i) {
      const std::size_t tab = line.find('\t', from);
      if (tab == std::string::npos) break;
      fields.push_back(line.substr(from, tab - from));
      from = tab + 1;
    }
    if (fields.size() != 3 || from >= line.size() || fields[0].size() != 4 || fields[1].empty() || fields[1].size() > 8 ||
        (fields[2] != "0" && fields[2] != "1"))
      continue;
    KnownGame game;
    char* end = nullptr;
    game.code_id = static_cast<std::uint32_t>(std::strtoul(fields[1].c_str(), &end, 16));
    if (end == nullptr || *end != '\0') continue;
    game.game_code = fields[0];
    game.mod = fields[2] == "1";
    game.rom = from_utf8(line.substr(from));
    games.push_back(std::move(game));
  }
  return games;
}

std::vector<KnownGame> with_known_game(std::vector<KnownGame> games, const KnownGame& game) {
  std::erase_if(games, [&](const KnownGame& g) { return g.rom == game.rom; });
  games.insert(games.begin(), game);
  if (games.size() > kMostKnownGames) games.resize(kMostKnownGames);
  return games;
}

std::optional<std::uint32_t> code_before(const std::vector<KnownGame>& games, const KnownGame& game) {
  for (const KnownGame& g : games)
    if (g.rom == game.rom) return g.code_id != game.code_id && g.game_code == game.game_code ? std::optional(g.code_id) : std::nullopt;
  return std::nullopt;
}

std::string update_backup_folder_name(const std::string& version) {
  // The version as a folder's name, without the commit after it ("0.1.0-pre.469
  // (abc1234)"): what is not a letter, a digit, '.' or '-' becomes '_'.
  std::string name = "update-from-" + version.substr(0, version.find(' '));
  for (char& c : name)
    if (!std::isalnum(static_cast<unsigned char>(c)) && c != '.' && c != '-') c = '_';
  return name;
}

bool is_update_backup_folder(std::string_view name) {
  // The update's own, and those of before, named after the version updated
  // to ("before-v0.1.0-pre.436"). A mod update's are "before-<id>-<version>"
  // (mod_install.h): never one of these.
  return name.starts_with("update-from-") ||
         (name.size() > 8 && name.starts_with("before-v") && std::isdigit(static_cast<unsigned char>(name[8])));
}

std::size_t back_up_saves(const std::filesystem::path& user_data, const std::string& version, std::string& error) {
  error.clear();
  if (user_data.empty()) return 0;
  const std::filesystem::path saves = user_data / "saves";
  const std::filesystem::path into = saves / update_backup_folder_name(version);
  std::size_t copied = 0;
  bool made = false;
  std::error_code ec;
  for (std::filesystem::directory_iterator it(saves, ec), end; !ec && it != end; it.increment(ec)) {
    std::error_code e;
    const std::string file = utf8(it->path().filename());
    // The saves, the keeper's copies of them, and the files beside them.
    if (!it->is_regular_file(e) || !(file.ends_with(".sav") || file.ends_with(".sav.backup") ||
                                     file.ends_with(".gegner.txt") || file.ends_with(".uebung.txt")))
      continue;
    const std::filesystem::path to = into / it->path().filename();
    if (std::filesystem::exists(to, e)) continue;
    std::filesystem::create_directories(into, e);
    made = true;
    if (std::filesystem::copy_file(it->path(), to, e)) ++copied;
    else if (error.empty()) error = file + ": " + e.message();
  }
  if (made) {
    // The newest: the one kept when only so many are.
    std::filesystem::last_write_time(into, std::filesystem::file_time_type::clock::now(), ec);
    prune_update_backups(saves, kMostUpdateBackups);
  }
  return copied;
}

std::size_t prune_update_backups(const std::filesystem::path& saves, std::size_t keep) {
  std::vector<std::pair<std::filesystem::file_time_type, std::filesystem::path>> folders;
  std::error_code ec;
  for (std::filesystem::directory_iterator it(saves, ec), end; !ec && it != end; it.increment(ec)) {
    std::error_code e;
    if (!it->is_directory(e) || !is_update_backup_folder(utf8(it->path().filename()))) continue;
    folders.emplace_back(std::filesystem::last_write_time(it->path(), e), it->path());
  }
  if (folders.size() <= keep) return 0;
  // Newest first; of the same time, by name.
  std::sort(folders.begin(), folders.end(), [](const auto& a, const auto& b) {
    return a.first != b.first ? a.first > b.first : a.second > b.second;
  });
  std::size_t removed = 0;
  for (std::size_t i = keep; i < folders.size(); ++i) {
    std::error_code e;
    if (std::filesystem::remove_all(folders[i].second, e) > 0 && !e) ++removed;
  }
  return removed;
}

bool write_known_games(const std::filesystem::path& file, const std::vector<KnownGame>& games) {
  if (file.empty()) return false;
  std::error_code ec;
  std::filesystem::create_directories(file.parent_path(), ec);
  std::filesystem::path temporary = file;
  temporary += ".new";
  {
    std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
    for (const KnownGame& g : games) {
      char code[16];
      std::snprintf(code, sizeof code, "%08x", static_cast<unsigned>(g.code_id));
      out << g.game_code << '\t' << code << '\t' << (g.mod ? '1' : '0') << '\t' << utf8(g.rom) << '\n';
    }
    if (!out) return false;
  }
  std::filesystem::rename(temporary, file, ec);
  return !ec;
}

namespace {

// A file the builder writes in a folder of the game folder.
bool builder_file(const std::string& name) {
  const std::string library = runtime::GameLibrary::file_name();
  const std::string old = runtime::GameLibrary::old_file_name();
  return name == library || name == "build.log" || name == library + ".new" || name == old || name == old + ".new";
}

// An older version's copy of the library: silver-dawn-game-<anything>.dll
// (.so), or bright-dawn-game-<anything>.dll of before the rename.
bool library_copy(const std::string& name) {
  for (const std::string library : {runtime::GameLibrary::file_name(), runtime::GameLibrary::old_file_name()}) {
    const std::size_t dot = library.rfind('.');
    const std::string stem = library.substr(0, dot) + "-", extension = library.substr(dot);
    if (name.size() > stem.size() + extension.size() && name.starts_with(stem) && name.ends_with(extension)) return true;
  }
  return false;
}

// A library of the old name, half-written or beside one of the name of now.
bool old_library_left(const std::filesystem::path& folder, const std::string& name) {
  const std::string old = runtime::GameLibrary::old_file_name();
  if (name == old + ".new") return true;
  std::error_code ec;
  return name == old && std::filesystem::is_regular_file(folder / runtime::GameLibrary::file_name(), ec);
}

bool code_folder_name(const std::string& name) {
  return name.size() == 8 && std::all_of(name.begin(), name.end(), [](char c) {
           return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
         });
}

}  // namespace

std::vector<std::filesystem::path> stale_game_files(const std::filesystem::path& game_folder,
                                                    const std::vector<std::uint32_t>& keep) {
  std::vector<std::filesystem::path> stale;
  std::error_code ec;
  const std::string library = runtime::GameLibrary::file_name();
  for (std::filesystem::directory_iterator it(game_folder, ec), end; !ec && it != end; it.increment(ec)) {
    const std::filesystem::path& p = it->path();
    const std::string name = utf8(p.filename());
    std::error_code e;
    if (it->is_regular_file(e)) {
      if (name == library + ".new" || library_copy(name) || old_library_left(game_folder, name)) stale.push_back(p);
      continue;
    }
    if (!it->is_directory(e) || !code_folder_name(name)) continue;
    const std::uint32_t code = static_cast<std::uint32_t>(std::strtoul(name.c_str(), nullptr, 16));
    const bool kept = std::find(keep.begin(), keep.end(), code) != keep.end();
    std::vector<std::filesystem::path> mine;
    bool other = false;
    for (std::filesystem::directory_iterator in(p, e), done; !e && in != done; in.increment(e)) {
      const std::string inner = utf8(in->path().filename());
      std::error_code e2;
      if (in->is_regular_file(e2) && builder_file(inner)) {
        if (!kept || inner == library + ".new" || old_library_left(p, inner)) mine.push_back(in->path());
      } else {
        other = true;
      }
    }
    if (!kept && !other && !e) stale.push_back(p);  // The folder, with the builder's files.
    else stale.insert(stale.end(), mine.begin(), mine.end());
  }
  return stale;
}

std::size_t rename_old_game_libraries(const std::filesystem::path& user_data) {
  if (user_data.empty()) return 0;
  const std::filesystem::path game = user_data / "game";
  std::vector<std::filesystem::path> folders{game};
  std::error_code ec;
  for (std::filesystem::directory_iterator it(game, ec), end; !ec && it != end; it.increment(ec)) {
    std::error_code e;
    if (it->is_directory(e) && code_folder_name(utf8(it->path().filename()))) folders.push_back(it->path());
  }
  std::size_t renamed = 0;
  for (const std::filesystem::path& folder : folders) {
    const std::filesystem::path old = folder / runtime::GameLibrary::old_file_name();
    const std::filesystem::path now = folder / runtime::GameLibrary::file_name();
    std::error_code e;
    if (!std::filesystem::is_regular_file(old, e) || std::filesystem::exists(now, e)) continue;
    std::filesystem::rename(old, now, e);
    if (!e) ++renamed;
  }
  return renamed;
}

std::size_t remove_stale_game_files(const std::filesystem::path& game_folder, const std::vector<std::uint32_t>& keep) {
  std::size_t removed = 0;
  for (const std::filesystem::path& p : stale_game_files(game_folder, keep)) {
    std::error_code ec;
    if (std::filesystem::remove_all(p, ec) > 0 && !ec) ++removed;
  }
  return removed;
}

std::optional<std::filesystem::path> newest_rom_written(const std::vector<std::filesystem::path>& folders,
                                                        const std::filesystem::path& except,
                                                        std::filesystem::file_time_type since,
                                                        std::filesystem::file_time_type now,
                                                        std::chrono::seconds settle,
                                                        std::filesystem::file_time_type* when) {
  std::optional<std::filesystem::path> newest;
  std::filesystem::file_time_type newest_time = since;
  for (const std::filesystem::path& folder : folders) {
    std::error_code ec;
    for (std::filesystem::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
      const std::filesystem::path& p = it->path();
      std::string ext = p.extension().string();
      for (char& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
      std::error_code ec2;
      if (ext != ".nds" || p == except || !it->is_regular_file(ec2)) continue;
      const std::filesystem::file_time_type t = it->last_write_time(ec2);
      if (!ec2 && t > newest_time && now - t >= settle) {
        newest_time = t;
        newest = p;
      }
    }
  }
  if (newest && when != nullptr) *when = newest_time;
  return newest;
}

std::filesystem::path game_library_path(const std::filesystem::path& user_data, std::uint32_t code_id,
                                        std::string_view game_code) {
  const std::string variant = code_variant(code_id);
  if (!variant.empty()) {
    std::error_code ec;
    const std::filesystem::path own = user_data / "game" / variant / runtime::GameLibrary::file_name();
    if (std::filesystem::is_regular_file(own, ec)) return own;
  }
  return release_library_path(user_data, game_code);
}

LauncherOpening launcher_opening(const LauncherFacts& facts) {
  if (facts.built_in || facts.game_ready) return LauncherOpening::Launcher;
  if (facts.known_games || facts.rom_remembered || facts.library_kept) return LauncherOpening::SetUpInLauncher;
  return LauncherOpening::FirstSetup;
}

SetupCause setup_cause(bool other_version, bool damaged, bool code_changed, bool mod) {
  if (other_version) return SetupCause::NewVersion;
  if (code_changed && mod) return SetupCause::ChangedMod;
  if (damaged) return SetupCause::Damaged;
  return SetupCause::NotYet;
}

bool any_game_library(const std::filesystem::path& user_data) {
  if (user_data.empty()) return false;
  const std::filesystem::path folder = user_data / "game";
  const std::string name = runtime::GameLibrary::file_name();
  std::error_code ec;
  // The release's library at the top, those of changed codes a folder down.
  for (std::filesystem::recursive_directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
    std::error_code ec2;
    if (it.depth() >= 1 && it->is_directory(ec2)) it.disable_recursion_pending();
    if (it->path().filename() == name && it->is_regular_file(ec2)) return true;
  }
  return false;
}

}  // namespace bd::app
