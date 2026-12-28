#include <algorithm>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include <cstdlib>

#include "app/build_tools.h"
#include "nds/program.h"
#include "earlier_game_keys.h"
#include "app/fetch.h"
#include "core/checksum.h"
#include "core/sha256.h"
#include "game_library_host.h"
#include "test.h"

namespace {

namespace fs = std::filesystem;

struct TempDir {
  fs::path path;
  TempDir() {
    path = fs::temp_directory_path() /
           ("bd_build_tools_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(path);
  }
  ~TempDir() {
    std::error_code ec;
    fs::remove_all(path, ec);
  }
};

void write(const fs::path& p, const std::string& text) {
  std::ofstream(p, std::ios::binary) << text;
}

std::string read(const fs::path& p) {
  std::ifstream in(p, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

// "Golden Sun: Dark Dawn, the town of Patchpatch, built again and again." to
// its Silver Dusk line, as the town builder writes patches (see test_vcdiff).
const std::string kSource = "Golden Sun: Dark Dawn, the town of Patchpatch, built again and again.";
const std::string kTarget = "Golden Sun: Silver Dusk, the town of Patchpatch, built again and again and again!";
const std::vector<std::uint8_t> kPatch = {
    0xD6, 0xC3, 0xC4, 0x00, 0x00, 0x05, 0x45, 0x00, 0x32, 0x51, 0x00, 0x22, 0x06, 0x01, 0x8D, 0xE8,
    0x1C, 0x53, 0x47, 0x6F, 0x6C, 0x64, 0x65, 0x6E, 0x20, 0x53, 0x75, 0x6E, 0x3A, 0x20, 0x53, 0x69,
    0x6C, 0x76, 0x65, 0x72, 0x20, 0x44, 0x75, 0x73, 0x6B, 0x20, 0x61, 0x6E, 0x64, 0x20, 0x61, 0x67,
    0x61, 0x69, 0x6E, 0x21, 0x01, 0x17, 0x13, 0x2F, 0x01, 0x0B, 0x15};

}  // namespace

TEST(build_tools_names_a_changed_game_apart) {
  CHECK(bd::app::code_variant(bd::app::kReleaseCode).empty());
  CHECK(bd::app::save_file_name("BO5P", bd::app::kReleaseCode) == "BO5P.sav");
  CHECK(bd::app::save_file_name("BO5P", 0xfecd612bu) == "BO5P-fecd612b.sav");
  const fs::path user = "user";
  CHECK(bd::app::game_library_build_path(user, bd::app::kReleaseCode) == bd::app::game_library_path(user));
  CHECK(bd::app::game_library_build_path(user, 0xfecd612bu).parent_path() == user / "game" / "fecd612b");
  // Not built yet: the release's library, whose translations are checked.
  CHECK(bd::app::game_library_path(user, 0xfecd612bu) == bd::app::game_library_path(user));
  // A mod of the American game borrows the American release's library (in
  // its folder of its own), never the European one; another game has none.
  const fs::path american = user / "game" / "9bcb2552" / bd::app::game_library_path(user).filename();
  CHECK(bd::app::release_code_of("BO5P") == bd::app::kReleaseCode);
  CHECK(bd::app::release_code_of("BO5E") == bd::app::kAmericanReleaseCode);
  CHECK(bd::app::release_code_of("BO5J") == 0);
  CHECK(bd::app::release_library_path(user, "BO5P") == bd::app::game_library_path(user));
  CHECK(bd::app::release_library_path(user, "BO5E") == american);
  CHECK(bd::app::release_library_path(user, "BO5J").empty());
  CHECK(bd::app::game_library_path(user, 0x9bcb2552u, "BO5E") == american);
  CHECK(bd::app::game_library_path(user, 0x5b79f5e4u, "BO5E") == american);
  CHECK(bd::app::game_library_path(user, 0x5b79f5e4u, "BO5J").empty());
  // The release's code kept for each release's mods.
  CHECK(bd::app::release_code_path(user, "BO5P") == user / "game" / "release-code.bin");
  CHECK(bd::app::release_code_path(user, "BO5E") == user / "game" / "release-code-BO5E.bin");
}

TEST(build_tools_writes_a_patched_rom_next_to_the_rom) {
  TempDir dir;
  write(dir.path / "game.nds", kSource);
  std::ofstream(dir.path / "Mod.xdelta", std::ios::binary)
      .write(reinterpret_cast<const char*>(kPatch.data()), static_cast<std::streamsize>(kPatch.size()));
  fs::path written;
  std::string error;
  CHECK(bd::app::write_patched_rom(dir.path / "game.nds", dir.path / "Mod.xdelta", written, error));
  CHECK(written == dir.path / "Mod.nds");
  CHECK(read(written) == kTarget);
  // Again: the same file, not a second one.
  CHECK(bd::app::write_patched_rom(dir.path / "game.nds", dir.path / "Mod.xdelta", written, error));
  CHECK(written == dir.path / "Mod.nds");
  // Another file of that name is never written over.
  write(dir.path / "Mod.nds", "something else");
  CHECK(bd::app::write_patched_rom(dir.path / "game.nds", dir.path / "Mod.xdelta", written, error));
  CHECK(written == dir.path / "Mod (2).nds");
  CHECK(read(dir.path / "Mod.nds") == "something else");
  // A patch for another ROM is refused and writes nothing.
  write(dir.path / "other.nds", "Golden Sun: Dark Dawn, the town of Patchpitch, built again and again.");
  CHECK(!bd::app::write_patched_rom(dir.path / "other.nds", dir.path / "Mod.xdelta", written, error));
  CHECK(error.rfind("this patch is for another ROM; a patch fits only the ROM it was built from", 0) == 0);
}

TEST(build_tools_takes_over_a_save_only_where_there_is_none) {
  TempDir dir;
  const fs::path from = dir.path / "saves" / "BO5P-11111111.sav", to = dir.path / "saves" / "BO5P-22222222.sav";
  fs::create_directories(from.parent_path());
  write(from, "the game so far");
  std::string error;
  CHECK(bd::app::take_over_save_file(from, to, error));
  CHECK(read(to) == "the game so far");
  CHECK(read(from) == "the game so far");
  write(to, "played on");
  CHECK(!bd::app::take_over_save_file(from, to, error));
  CHECK(error.empty());
  CHECK(read(to) == "played on");
  CHECK(!bd::app::take_over_save_file(dir.path / "none.sav", dir.path / "new.sav", error));
}

TEST(build_tools_knows_the_code_a_rom_had_before_it_changed) {
  using bd::app::KnownGame;
  const std::vector<KnownGame> games = {{"mod.nds", "BO5P", 0x11111111u, true}, {"original.nds", "BO5P", 0xa7765a6au, false}};
  CHECK(bd::app::code_before(games, {"mod.nds", "BO5P", 0x22222222u, true}) == std::optional<std::uint32_t>(0x11111111u));
  CHECK(!bd::app::code_before(games, {"mod.nds", "BO5P", 0x11111111u, true}));
  CHECK(!bd::app::code_before(games, {"other.nds", "BO5P", 0x22222222u, true}));
}

TEST(build_tools_backs_up_the_saves_before_an_update_and_overwrites_nothing) {
  TempDir dir;
  const fs::path saves = dir.path / "saves";
  fs::create_directories(saves);
  write(saves / "BO5P.sav", "the original");
  write(saves / "BO5P-11111111.sav", "a mod");
  write(saves / "BO5P.sav.backup", "the run before");
  write(saves / "BO5P.gegner.txt", "enemies fought");
  write(saves / "BO5P.uebung.txt", "training records");
  write(saves / "notes.txt", "not a save");
  std::string error;
  // Named after the version updated from, without its commit.
  CHECK(bd::app::back_up_saves(dir.path, "0.1.0-pre.469 (abc1234)", error) == 5);
  CHECK(error.empty());
  const fs::path into = saves / "update-from-0.1.0-pre.469";
  CHECK(read(into / "BO5P.sav") == "the original");
  CHECK(read(into / "BO5P-11111111.sav") == "a mod");
  CHECK(read(into / "BO5P.gegner.txt") == "enemies fought");
  CHECK(read(into / "BO5P.uebung.txt") == "training records");
  CHECK(!fs::exists(into / "notes.txt"));
  // Again: what is there already is kept as it was.
  write(saves / "BO5P.sav", "played on");
  CHECK(bd::app::back_up_saves(dir.path, "0.1.0-pre.469 (abc1234)", error) == 0);
  CHECK(read(into / "BO5P.sav") == "the original");
  CHECK(read(saves / "BO5P.sav") == "played on");
}

TEST(build_tools_keeps_the_last_ten_update_backups_and_every_mod_backup) {
  TempDir dir;
  const fs::path saves = dir.path / "saves";
  fs::create_directories(saves);
  write(saves / "BO5P.sav", "the original");
  const auto now = fs::file_time_type::clock::now();
  // Of before, named after the version updated to, the oldest first.
  for (int n = 0; n < 6; ++n) {
    const fs::path old = saves / ("before-v0.1.0-pre." + std::to_string(400 + n));
    fs::create_directories(old);
    write(old / "BO5P.sav", "old");
    fs::last_write_time(old, now - std::chrono::hours(100 - n));
  }
  // A mod update's: never removed.
  fs::create_directories(saves / "before-probe-mod-1.0.0");
  fs::last_write_time(saves / "before-probe-mod-1.0.0", now - std::chrono::hours(1000));
  fs::create_directories(saves / "my-own-folder");
  fs::last_write_time(saves / "my-own-folder", now - std::chrono::hours(1000));
  std::string error;
  for (int n = 0; n < 7; ++n) {
    write(saves / "BO5P.sav", "played " + std::to_string(n));
    CHECK(bd::app::back_up_saves(dir.path, "0.1.0-pre." + std::to_string(470 + n), error) == 1);
    fs::last_write_time(saves / ("update-from-0.1.0-pre." + std::to_string(470 + n)), now - std::chrono::hours(50 - n));
  }
  std::vector<std::string> left;
  for (const auto& entry : fs::directory_iterator(saves))
    if (entry.is_directory() && bd::app::is_update_backup_folder(entry.path().filename().string()))
      left.push_back(entry.path().filename().string());
  CHECK(left.size() == bd::app::kMostUpdateBackups);
  // The three oldest of before went; the newest of before and every new one stay.
  CHECK(!fs::exists(saves / "before-v0.1.0-pre.400"));
  CHECK(!fs::exists(saves / "before-v0.1.0-pre.402"));
  CHECK(fs::exists(saves / "before-v0.1.0-pre.403"));
  CHECK(fs::exists(saves / "update-from-0.1.0-pre.476"));
  CHECK(read(saves / "update-from-0.1.0-pre.476" / "BO5P.sav") == "played 6");
  CHECK(fs::exists(saves / "before-probe-mod-1.0.0"));
  CHECK(fs::exists(saves / "my-own-folder"));
  CHECK(read(saves / "BO5P.sav") == "played 6");
  CHECK(!bd::app::is_update_backup_folder("before-probe-mod-1.0.0"));
  CHECK(bd::app::is_update_backup_folder("before-v0.1.1-pre.71"));
}

namespace {

// A stand-in ROM of `game_code`: data after the header that rom_data_crc
// covers, and whose CRC is made `crc` by four bytes in it (CRC-32 is linear,
// so the bits to set are found by elimination), as the release's is.
std::vector<std::uint8_t> rom_with_data_crc(const char* game_code, std::uint32_t crc, std::size_t size = 0x9000) {
  std::vector<std::uint8_t> rom(size + 0x200, 0xff);
  for (std::size_t i = 0; i < size; ++i) rom[i] = static_cast<std::uint8_t>(i * 7 + 3);
  for (int i = 0; i < 4; ++i) rom[0x0c + i] = static_cast<std::uint8_t>(game_code[i]);
  for (int i = 0; i < 4; ++i) rom[0x80 + i] = static_cast<std::uint8_t>(size >> (8 * i));
  constexpr std::size_t kAt = 0x8100;
  for (int i = 0; i < 4; ++i) rom[kAt + i] = 0;
  const auto data_crc = [&] { return bd::app::rom_data_crc(bd::ByteSpan(rom.data(), rom.size())); };
  const std::uint32_t base = data_crc();
  std::uint32_t effect[32];
  for (int b = 0; b < 32; ++b) {
    rom[kAt + b / 8] ^= static_cast<std::uint8_t>(1u << (b % 8));
    effect[b] = data_crc() ^ base;
    rom[kAt + b / 8] ^= static_cast<std::uint8_t>(1u << (b % 8));
  }
  // Gaussian elimination over GF(2): which bits together change base to crc.
  std::uint32_t rows[32], picks[32];
  for (int b = 0; b < 32; ++b) rows[b] = effect[b], picks[b] = 1u << b;
  std::uint32_t want = base ^ crc, chosen = 0;
  for (int bit = 31, r = 0; bit >= 0; --bit) {
    int p = r;
    while (p < 32 && !(rows[p] >> bit & 1)) ++p;
    if (p == 32) continue;
    std::swap(rows[p], rows[r]);
    std::swap(picks[p], picks[r]);
    for (int q = 0; q < 32; ++q)
      if (q != r && (rows[q] >> bit & 1)) rows[q] ^= rows[r], picks[q] ^= picks[r];
    if (want >> bit & 1) want ^= rows[r], chosen ^= picks[r];
    ++r;
  }
  for (int b = 0; b < 32; ++b)
    if (chosen >> b & 1) rom[kAt + b / 8] ^= static_cast<std::uint8_t>(1u << (b % 8));
  return rom;
}

bd::ByteSpan span(const std::vector<std::uint8_t>& bytes) { return bd::ByteSpan(bytes.data(), bytes.size()); }

}  // namespace

TEST(build_tools_knows_a_mod_that_keeps_the_release_code_by_its_data) {
  using bd::app::is_data_mod;
  // The releases, European and American, as Nintendo made them.
  std::vector<std::uint8_t> eu = rom_with_data_crc("BO5P", bd::app::kReleaseDataCrc);
  std::vector<std::uint8_t> us = rom_with_data_crc("BO5E", bd::app::kAmericanReleaseDataCrc);
  CHECK(bd::app::rom_data_crc(span(eu)) == bd::app::kReleaseDataCrc);
  CHECK(!is_data_mod(span(eu), "BO5P"));
  CHECK(!is_data_mod(span(us), "BO5E"));
  // Trimmed after the used part, or its secure area decrypted: still the release.
  std::vector<std::uint8_t> trimmed(eu.begin(), eu.begin() + 0x9000);
  CHECK(!is_data_mod(span(trimmed), "BO5P"));
  eu[0x4000] ^= 0x55;
  CHECK(!is_data_mod(span(eu), "BO5P"));
  // One byte of data changed (a text, a town): a mod, in both releases.
  eu[0x8800] ^= 1;
  us[0x8800] ^= 1;
  CHECK(is_data_mod(span(eu), "BO5P"));
  CHECK(is_data_mod(span(us), "BO5E"));
  eu[0x8800] ^= 1;
  us[0x8800] ^= 1;
  // Silver Dusk's footer: a mod, whatever its data.
  for (std::vector<std::uint8_t>* rom : {&eu, &us}) {
    const std::string foot = "SDFOOT01";
    std::copy(foot.begin(), foot.end(), rom->end() - 32);
  }
  CHECK(is_data_mod(span(eu), "BO5P"));
  CHECK(is_data_mod(span(us), "BO5E"));
  // The European release's data under another game's code: nothing to compare.
  std::vector<std::uint8_t> japanese = rom_with_data_crc("BO5J", 0x12345678u);
  CHECK(!is_data_mod(span(japanese), "BO5J"));
}

TEST(build_tools_gives_a_mod_with_the_release_code_a_save_of_its_own) {
  using bd::app::game_save_file_name;
  using bd::app::kAmericanReleaseCode;
  using bd::app::kReleaseCode;
  const fs::path town = fs::path("ROMs") / "SilverDusk_EU.nds";
  const std::string id = bd::app::mod_save_id(town);
  CHECK(id.size() == 8);
  CHECK(id == bd::app::mod_save_id(fs::absolute(town)));
  CHECK(id != bd::app::mod_save_id(fs::path("ROMs") / "SilverDusk_US.nds"));
  // The originals keep their names, European and American.
  CHECK(game_save_file_name("BO5P", kReleaseCode, false, "clean.nds") == "BO5P.sav");
  CHECK(game_save_file_name("BO5E", kAmericanReleaseCode, false, "us.nds") == "BO5E-9bcb2552.sav");
  // A mod of the release's code: its own, in both releases.
  CHECK(game_save_file_name("BO5P", kReleaseCode, true, town) == "BO5P-mod-" + id + ".sav");
  CHECK(game_save_file_name("BO5E", kAmericanReleaseCode, true, town) == "BO5E-mod-" + id + ".sav");
  // A mod of changed code keeps the one of its code.
  CHECK(game_save_file_name("BO5P", 0x12345678u, true, town) == "BO5P-12345678.sav");
  CHECK(game_save_file_name("BO5E", 0x12345678u, true, town) == "BO5E-12345678.sav");
}

TEST(build_tools_makes_a_mods_own_save_from_the_shared_one_once_and_leaves_the_original) {
  for (const auto& [code, release] : {std::pair<const char*, std::uint32_t>{"BO5P", bd::app::kReleaseCode},
                                      std::pair<const char*, std::uint32_t>{"BO5E", bd::app::kAmericanReleaseCode}}) {
    TempDir dir;
    const fs::path saves = dir.path / "saves";
    fs::create_directories(saves);
    const std::string shared = bd::app::save_file_name(code, release);
    const fs::path mod = dir.path / "mod.nds";
    const std::string own_name = bd::app::game_save_file_name(code, release, true, mod);
    CHECK(own_name != shared);
    const fs::path own = saves / own_name;
    std::string error;
    // No shared save yet: nothing to copy.
    CHECK(!bd::app::take_over_shared_save(saves, code, release, true, mod, error));
    CHECK(!fs::exists(own));
    write(saves / shared, "played with the mod and the original");
    const fs::path stem = (saves / shared).replace_extension("");
    write(fs::path(stem.string() + ".gegner.txt"), "fought");
    write(fs::path(stem.string() + ".uebung.txt"), "records");
    // The original itself has no save of its own apart from it.
    CHECK(!bd::app::take_over_shared_save(saves, code, release, false, mod, error));
    CHECK(bd::app::take_over_shared_save(saves, code, release, true, mod, error));
    CHECK(error.empty());
    CHECK(read(own) == "played with the mod and the original");
    const std::vector<fs::path> sides = bd::app::save_side_files(own);
    CHECK(read(sides[0]) == "fought");
    CHECK(read(sides[1]) == "records");
    // The original's are as they were, all of them.
    CHECK(read(saves / shared) == "played with the mod and the original");
    CHECK(read(fs::path(stem.string() + ".gegner.txt")) == "fought");
    // Once the mod has its own, it is never taken again.
    write(own, "the mod played on");
    write(saves / shared, "the original played on");
    CHECK(!bd::app::take_over_shared_save(saves, code, release, true, mod, error));
    CHECK(read(own) == "the mod played on");
    CHECK(read(saves / shared) == "the original played on");
  }
}

TEST(build_tools_names_the_files_beside_a_save) {
  const std::vector<fs::path> sides = bd::app::save_side_files(fs::path("saves") / "BO5P-mod-1a2b3c4d.sav");
  CHECK(sides.size() == 2);
  CHECK(sides[0].filename() == "BO5P-mod-1a2b3c4d.gegner.txt");
  CHECK(sides[1].filename() == "BO5P-mod-1a2b3c4d.uebung.txt");
}

namespace {

// Moves a fetch on until it ends, at most 60 s.
bd::app::Fetch::State finish_fetch(bd::app::Fetch& fetch, std::vector<std::string>& said) {
  for (int i = 0; i < 6000; ++i) {
    fetch.poll([&](std::string_view line) { said.emplace_back(line); });
    if (fetch.state() == bd::app::Fetch::State::Done || fetch.state() == bd::app::Fetch::State::Failed) break;
    SDL_Delay(10);
  }
  return fetch.state();
}

}  // namespace

TEST(build_tools_keeps_python_fetched_once_for_the_next_builds) {
  TempDir dir;
  // A stand-in for Python's package, unpacked with the system's own tar as
  // the real one is, fetched from a file:// address with its curl.
  fs::create_directories(dir.path / "pack" / "tools");
  write(dir.path / "pack" / "tools" / "python.exe", "a stand-in Python");
  const fs::path archive = dir.path / "python.tar";
  const std::string make = "\"" + bd::app::system_program("tar") + "\" -c -f \"" + archive.string() + "\" -C \"" +
                           (dir.path / "pack").string() + "\" tools";
#if defined(_WIN32)
  // cmd.exe takes off one pair of quotes around the whole.
  CHECK(std::system(("\"" + make + "\"").c_str()) == 0);
#else
  CHECK(std::system(make.c_str()) == 0);
#endif
  const auto sha = bd::sha256_of_file(archive);
  CHECK(sha.has_value());
  bd::app::Download download{"Python 9.9.9", "file:///" + fs::absolute(archive).generic_string(), *sha, 1, "tools",
                             "tools/python.exe", "python-9.9.9"};
  if (download.url.starts_with("file:////")) download.url.erase(7, 1);  // An absolute path's own "/".
  const fs::path tools = dir.path / "tools";
  // One of a version pinned before, removed once the new one is kept.
  fs::create_directories(tools / "python-9.9.8" / "tools");
  write(tools / "zig-0.16.0", "not Python's");
  std::vector<std::string> said;
  {
    bd::app::Fetch fetch;
    std::string error;
    CHECK(fetch.start(download, error, tools));
    CHECK(!fetch.was_kept());
    CHECK(finish_fetch(fetch, said) == bd::app::Fetch::State::Done);
    CHECK(fetch.program() == tools / "python-9.9.9" / "tools/python.exe");
  }
  // Kept after the fetch is gone, the older version removed, nothing else.
  CHECK(read(tools / "python-9.9.9" / "tools" / "python.exe") == "a stand-in Python");
  CHECK(!fs::exists(tools / "python-9.9.9.partial"));
  CHECK(!fs::exists(tools / "python-9.9.8"));
  CHECK(fs::exists(tools / "zig-0.16.0"));
  // The next build downloads nothing: even with the archive gone.
  fs::remove(archive);
  {
    bd::app::Fetch fetch;
    std::string error;
    CHECK(fetch.start(download, error, tools));
    CHECK(fetch.was_kept());
    CHECK(fetch.state() == bd::app::Fetch::State::Done);
    CHECK(fs::equivalent(fetch.program(), tools / "python-9.9.9" / "tools" / "python.exe"));
  }
  CHECK(fs::exists(tools / "python-9.9.9" / "tools" / "python.exe"));
  // Another archive pinned (its SHA-256 not the mark's): fetched again, and
  // a download that fails keeps nothing half-done and leaves the kept one.
  download.sha256 = std::string(64, '0');
  {
    bd::app::Fetch fetch;
    std::string error;
    CHECK(fetch.start(download, error, tools));
    CHECK(!fetch.was_kept());
    CHECK(finish_fetch(fetch, said) == bd::app::Fetch::State::Failed);
  }
  CHECK(!fs::exists(tools / "python-9.9.9.partial"));
  CHECK(fs::exists(tools / "python-9.9.9" / "tools" / "python.exe"));
}

TEST(build_tools_finds_the_rom_the_town_builder_wrote_once_written_whole) {
  TempDir dir;
  const auto now = fs::file_time_type::clock::now();
  const auto started = now - std::chrono::minutes(10);
  write(dir.path / "old.nds", "x");
  fs::last_write_time(dir.path / "old.nds", now - std::chrono::hours(1));
  write(dir.path / "notes.txt", "x");
  CHECK(!bd::app::newest_rom_written({dir.path}, {}, started, now, std::chrono::seconds(2)));
  write(dir.path / "SilverDusk_EU.nds", "x");
  fs::last_write_time(dir.path / "SilverDusk_EU.nds", now - std::chrono::minutes(1));
  write(dir.path / "Newer.NDS", "x");
  fs::last_write_time(dir.path / "Newer.NDS", now);  // Still being written.
  const auto found = bd::app::newest_rom_written({dir.path}, {}, started, now, std::chrono::seconds(2));
  CHECK(found && *found == dir.path / "SilverDusk_EU.nds");
  const auto later = bd::app::newest_rom_written({dir.path}, {}, started, now + std::chrono::seconds(5),
                                                 std::chrono::seconds(2));
  CHECK(later && *later == dir.path / "Newer.NDS");
}

TEST(build_tools_takes_patches_on_european_and_american_roms_changed_or_not) {
  using bd::app::patch_base_problem;
  CHECK(patch_base_problem("BO5P", bd::app::kReleaseCode).empty());
  CHECK(patch_base_problem("BO5E", bd::app::kAmericanReleaseCode).empty());
  CHECK(patch_base_problem("BO5E", 0x12345678u).empty());  // A mod on a mod.
  CHECK(patch_base_problem("BO5J", bd::app::kReleaseCode).find("Japanese") != std::string::npos);
  CHECK(patch_base_problem("BO5P", 0xfecd612bu).empty());
  CHECK(!patch_base_problem("ABCD", bd::app::kReleaseCode).empty());
  CHECK(bd::app::patch_base_hint("BO5P", bd::app::kReleaseRomSize, bd::app::kReleaseRomCrc).empty());
  CHECK(bd::app::patch_base_hint("BO5E", bd::app::kReleaseRomSize, 0x12345678u).find("built from") != std::string::npos);
  const std::string trimmed = bd::app::patch_base_hint("BO5P", 200u << 20, 0x12345678u);
  CHECK(trimmed.find("12345678") != std::string::npos && trimmed.find("trimmed") != std::string::npos);
}

TEST(build_tools_knows_a_mod_kit_rom_by_its_footer) {
  TempDir dir;
  std::string rom(4096, 'x');
  write(dir.path / "plain.nds", rom);
  rom.replace(rom.size() - 32, 8, "SDFOOT01");
  write(dir.path / "town.nds", rom);
  write(dir.path / "tiny.nds", "SDFOOT01");
  CHECK(!bd::app::is_silver_dusk_rom(dir.path / "plain.nds"));
  CHECK(bd::app::is_silver_dusk_rom(dir.path / "town.nds"));
  CHECK(!bd::app::is_silver_dusk_rom(dir.path / "tiny.nds"));
  CHECK(!bd::app::is_silver_dusk_rom(dir.path / "none.nds"));
}

TEST(build_tools_keeps_the_games_chosen_the_last_first) {
  using bd::app::KnownGame;
  TempDir dir;
  const fs::path file = bd::app::known_games_file(dir.path);
  CHECK(bd::app::read_known_games(file).empty());
  const KnownGame original{dir.path / "Golden Sun.nds", "BO5P", bd::app::kReleaseCode, false};
  const KnownGame mod{dir.path / "Dennis' Stadt (2).nds", "BO5P", 0x12ab34cdu, true};
  std::vector<KnownGame> games = bd::app::with_known_game({}, original);
  games = bd::app::with_known_game(games, mod);
  CHECK(bd::app::write_known_games(file, games));
  // The original chosen again: first, and once.
  games = bd::app::with_known_game(bd::app::read_known_games(file), original);
  REQUIRE(games.size() == 2);
  CHECK(games[0].rom == original.rom && games[1].rom == mod.rom);
  CHECK(games[1].code_id == 0x12ab34cdu && games[1].mod && games[1].game_code == "BO5P");
  CHECK(!games[0].mod && games[0].code_id == bd::app::kReleaseCode);
  // Lines that cannot be read are left out; the rest are kept.
  write(file, "BO5P\tzz\t0\t/a.nds\nBO5P\t1\t0\nBO5\t1\t0\t/b.nds\r\nBO5E\t9bcb2552\t0\t/c d.nds\r\n");
  games = bd::app::read_known_games(file);
  REQUIRE(games.size() == 1);
  CHECK(games[0].rom == fs::path("/c d.nds") && games[0].code_id == bd::app::kAmericanReleaseCode);
  // At most kMostKnownGames.
  for (int i = 0; i < 20; ++i)
    games = bd::app::with_known_game(games, {dir.path / (std::to_string(i) + ".nds"), "BO5P", 1u, true});
  CHECK(games.size() == bd::app::kMostKnownGames);
  CHECK(games[0].rom == dir.path / "19.nds");
}

TEST(build_tools_removes_the_game_set_up_for_games_no_longer_known) {
  TempDir dir;
  const fs::path game = dir.path / "game";
  const std::string library = bd::runtime::GameLibrary::file_name();
  const std::string copy = library.substr(0, library.rfind('.')) + "-1a2b3c" + library.substr(library.rfind('.'));
  fs::create_directories(game / "12ab34cd");
  fs::create_directories(game / "0badc0de");
  fs::create_directories(game / "deadbeef");
  fs::create_directories(game / "notacode");
  write(game / library, "release");
  write(game / "build.log", "log");
  write(game / (library + ".new"), "half");
  write(game / copy, "an older version's copy");
  write(game / "12ab34cd" / library, "known mod");
  write(game / "12ab34cd" / (library + ".new"), "half");
  write(game / "0badc0de" / library, "mod changed since");
  write(game / "0badc0de" / "build.log", "log");
  write(game / "deadbeef" / library, "unknown, with a file of someone else's");
  write(game / "deadbeef" / "mine.txt", "kept");
  write(game / "notacode" / library, "not the builder's folder");
  const std::size_t removed = bd::app::remove_stale_game_files(game, {bd::app::kReleaseCode, 0x12ab34cdu});
  CHECK(removed == 5);
  CHECK(fs::exists(game / library) && fs::exists(game / "build.log"));
  CHECK(!fs::exists(game / (library + ".new")) && !fs::exists(game / copy));
  CHECK(fs::exists(game / "12ab34cd" / library) && !fs::exists(game / "12ab34cd" / (library + ".new")));
  CHECK(!fs::exists(game / "0badc0de"));
  CHECK(!fs::exists(game / "deadbeef" / library) && fs::exists(game / "deadbeef" / "mine.txt"));
  CHECK(fs::exists(game / "notacode" / library));
  CHECK(bd::app::remove_stale_game_files(game, {bd::app::kReleaseCode, 0x12ab34cdu}) == 0);
  CHECK(bd::app::remove_stale_game_files(dir.path / "none", {}) == 0);
}

// The launcher opens on the first start's page only when nothing was ever
// set up on this computer; a player who set up a game before gets the
// launcher, which sets the game up again itself (an update, a changed mod).
TEST(build_tools_opens_the_first_start_page_only_when_nothing_was_set_up_before) {
  using bd::app::LauncherFacts;
  using bd::app::LauncherOpening;
  using bd::app::launcher_opening;
  CHECK(launcher_opening(LauncherFacts{}) == LauncherOpening::FirstSetup);
  // Ready, or the developers' build: the launcher, with nothing to set up.
  CHECK(launcher_opening({false, true, true, true, true}) == LauncherOpening::Launcher);
  CHECK(launcher_opening({false, true, false, false, false}) == LauncherOpening::Launcher);
  CHECK(launcher_opening({true, false, false, false, false}) == LauncherOpening::Launcher);
  // Not ready, but anything of before: set up again in the launcher.
  CHECK(launcher_opening({false, false, true, false, false}) == LauncherOpening::SetUpInLauncher);
  CHECK(launcher_opening({false, false, false, true, false}) == LauncherOpening::SetUpInLauncher);
  CHECK(launcher_opening({false, false, false, false, true}) == LauncherOpening::SetUpInLauncher);
  CHECK(launcher_opening({false, false, true, true, true}) == LauncherOpening::SetUpInLauncher);
}

// Players only ever get the dressed launcher. Whatever this computer holds
// (a first start, no ROM chosen, a game library missing, of another game
// key or damaged, a mod built again with changed code, an update found),
// the launcher opens in one of the three ways, each of which is the dressed
// launcher: the Play page, the Play page with the setup's card, or the
// first start's cards. A new way must be looked at before it is added here
// and in tools/ci/check_dressed_launcher.py: never a plain page.
TEST(build_tools_always_opens_the_dressed_launcher) {
  using bd::app::LauncherFacts;
  using bd::app::LauncherOpening;
  using bd::app::SetupCause;
  static_assert(static_cast<int>(LauncherOpening::Launcher) == 0 &&
                    static_cast<int>(LauncherOpening::SetUpInLauncher) == 1 &&
                    static_cast<int>(LauncherOpening::FirstSetup) == 2,
                "a new way to open the launcher: it must open the dressed launcher (docs/DEVELOPMENT.md)");
  int first = 0, again = 0, ready = 0;
  for (int bits = 0; bits < 32; ++bits) {
    const LauncherFacts facts{(bits & 1) != 0, (bits & 2) != 0, (bits & 4) != 0, (bits & 8) != 0, (bits & 16) != 0};
    for (int why = 0; why < 16; ++why) {
      const bool other_key = (why & 1) != 0, broken = (why & 2) != 0, new_code = (why & 4) != 0, mod = (why & 8) != 0;
      for (const bool update_found : {false, true}) {
        (void)update_found;  // An update found only adds the updates' card; it never changes the opening.
        const LauncherOpening opening = bd::app::launcher_opening(facts);
        const SetupCause cause = bd::app::setup_cause(other_key, broken, new_code, mod);
        CHECK(opening == LauncherOpening::Launcher || opening == LauncherOpening::SetUpInLauncher ||
              opening == LauncherOpening::FirstSetup);
        CHECK(cause == SetupCause::NotYet || cause == SetupCause::NewVersion || cause == SetupCause::ChangedMod ||
              cause == SetupCause::Damaged);
        // The first start's cards only with nothing of before on this computer.
        CHECK((opening == LauncherOpening::FirstSetup) == (bits == 0));
        // Ready (or the developers' build): nothing to set up at all.
        CHECK((opening == LauncherOpening::Launcher) == (facts.built_in || facts.game_ready));
        first += opening == LauncherOpening::FirstSetup;
        again += opening == LauncherOpening::SetUpInLauncher;
        ready += opening == LauncherOpening::Launcher;
      }
    }
  }
  CHECK(first > 0 && again > 0 && ready > 0 && first + again + ready == 32 * 16 * 2);
}

TEST(build_tools_says_why_the_game_is_set_up_again) {
  using bd::app::SetupCause;
  using bd::app::setup_cause;
  CHECK(setup_cause(false, false, false, false) == SetupCause::NotYet);
  CHECK(setup_cause(true, false, false, false) == SetupCause::NewVersion);
  // An update and a changed mod at once: the update is what made it needed.
  CHECK(setup_cause(true, false, true, true) == SetupCause::NewVersion);
  CHECK(setup_cause(false, false, true, true) == SetupCause::ChangedMod);
  CHECK(setup_cause(false, true, false, false) == SetupCause::Damaged);
  CHECK(setup_cause(false, true, true, true) == SetupCause::ChangedMod);
  // Another code at the same path that is not a mod is a new game.
  CHECK(setup_cause(false, false, true, false) == SetupCause::NotYet);
}

TEST(build_tools_finds_a_game_set_up_before_in_the_user_data_folder) {
  TempDir dir;
  CHECK(!bd::app::any_game_library(dir.path));
  CHECK(!bd::app::any_game_library({}));
  fs::create_directories(dir.path / "game" / "fecd612b");
  write(dir.path / "game" / "fecd612b" / "build.log", "log");
  CHECK(!bd::app::any_game_library(dir.path));
  // A mod's, in the folder of its code (of any version: it is not opened).
  write(bd::app::game_library_build_path(dir.path, 0xfecd612bu), "old");
  CHECK(bd::app::any_game_library(dir.path));
  fs::remove(bd::app::game_library_build_path(dir.path, 0xfecd612bu));
  // The release's (the American one's is in a folder of its code too).
  fs::create_directories(bd::app::game_library_build_path(dir.path, bd::app::kAmericanReleaseCode).parent_path());
  write(bd::app::game_library_build_path(dir.path, bd::app::kAmericanReleaseCode), "old");
  CHECK(bd::app::any_game_library(dir.path));
  fs::remove(bd::app::game_library_build_path(dir.path, bd::app::kAmericanReleaseCode));
  write(bd::app::game_library_path(dir.path), "old");
  CHECK(bd::app::any_game_library(dir.path));
  // Deeper down it is not the builder's.
  fs::remove(bd::app::game_library_path(dir.path));
  fs::create_directories(dir.path / "game" / "a" / "b");
  write(dir.path / "game" / "a" / "b" / bd::runtime::GameLibrary::file_name(), "x");
  CHECK(!bd::app::any_game_library(dir.path));
}

// A new setup only for changed code: the code's id is over the main program
// and the overlays alone, so a ROM whose data (or header) changed keeps it,
// and its game library.
TEST(build_tools_needs_a_new_setup_only_when_the_code_changed) {
  bd::nds::Program program;
  program.arm9 = {1, 2, 3, 4};
  program.header = {9, 9};
  bd::nds::OverlayCode overlay;
  overlay.id = 3;
  overlay.load_address = 0x02100000u;
  overlay.image = {5, 6, 7};
  program.overlays.push_back(overlay);
  const std::uint32_t id = bd::app::program_code_id(program);
  bd::nds::Program data_changed = program;
  data_changed.header = {1, 2, 3};
  data_changed.overlays[0].bss_size = 64;
  CHECK(bd::app::program_code_id(data_changed) == id);
  CHECK(bd::app::game_library_build_path("user", bd::app::program_code_id(data_changed)) ==
        bd::app::game_library_build_path("user", id));
  bd::nds::Program code_changed = program;
  code_changed.overlays[0].image[1] = 0x60;
  CHECK(bd::app::program_code_id(code_changed) != id);
  bd::nds::Program main_changed = program;
  main_changed.arm9.push_back(0);
  CHECK(bd::app::program_code_id(main_changed) != id);
}

// The libraries of before the rename are renamed at the start and used as
// they are; one of the name of now is never replaced.
TEST(build_tools_renames_the_game_libraries_of_before) {
  TempDir dir;
  CHECK(bd::app::rename_old_game_libraries(dir.path) == 0);
  CHECK(bd::app::rename_old_game_libraries({}) == 0);
  const std::string old = bd::runtime::GameLibrary::old_file_name();
  const std::string now = bd::runtime::GameLibrary::file_name();
  CHECK(old != now && now.starts_with("silver-dawn-game."));
  fs::create_directories(dir.path / "game" / "9bcb2552");
  fs::create_directories(dir.path / "game" / "fecd612b");
  fs::create_directories(dir.path / "game" / "notacode");
  write(dir.path / "game" / old, "eu");
  write(dir.path / "game" / "9bcb2552" / old, "us");
  write(dir.path / "game" / "fecd612b" / old, "mod old");
  write(dir.path / "game" / "fecd612b" / now, "mod new");
  write(dir.path / "game" / "notacode" / old, "other");
  CHECK(bd::app::rename_old_game_libraries(dir.path) == 2);
  CHECK(read(dir.path / "game" / now) == "eu" && !fs::exists(dir.path / "game" / old));
  CHECK(read(bd::app::game_library_build_path(dir.path, bd::app::kAmericanReleaseCode)) == "us");
  CHECK(read(dir.path / "game" / "fecd612b" / now) == "mod new");
  CHECK(fs::exists(dir.path / "game" / "notacode" / old));
  // The old one beside one of the name of now goes with the stale files.
  const auto stale = bd::app::stale_game_files(dir.path / "game", {bd::app::kAmericanReleaseCode, 0xfecd612bu});
  CHECK(std::find(stale.begin(), stale.end(), dir.path / "game" / "fecd612b" / old) != stale.end());
  CHECK(std::find(stale.begin(), stale.end(), dir.path / "game" / "fecd612b" / now) == stale.end());
  CHECK(bd::app::rename_old_game_libraries(dir.path) == 0);
}

// A library carries the key it was built for: this program's, or an earlier
// release's key of the same files, is used; any other is built again.
TEST(build_tools_uses_the_games_built_for_earlier_keys_of_the_same_files) {
  using bd::runtime::game_key_accepted;
  CHECK(game_key_accepted("0123456789abcdef", "0123456789abcdef"));
  CHECK(!game_key_accepted("0123456789abcdef", "fedcba9876543210"));
  CHECK(!game_key_accepted("", "fedcba9876543210"));
  for (const bd::runtime::EarlierGameKey& earlier : bd::runtime::kEarlierGameKeys) {
    CHECK(game_key_accepted(earlier.key, earlier.same_as));
    // Once the translator changes, the key of now is another: built again.
    CHECK(!game_key_accepted(earlier.key, "0000000000000000"));
  }
  // pre.469's Windows and Linux libraries, with this program's files as they are.
  CHECK(game_key_accepted("ebe15eed27a9b101", "46ae8bbdb4b81faa"));
  CHECK(game_key_accepted("ac931b6412eecc5e", "46ae8bbdb4b81faa"));
}
