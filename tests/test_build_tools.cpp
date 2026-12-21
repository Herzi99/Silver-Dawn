#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "app/build_tools.h"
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
  write(saves / "notes.txt", "not a save");
  std::string error;
  CHECK(bd::app::back_up_saves(dir.path, "v0.1.1-pre.71", error) == 3);
  CHECK(error.empty());
  const fs::path into = saves / "before-v0.1.1-pre.71";
  CHECK(read(into / "BO5P.sav") == "the original");
  CHECK(read(into / "BO5P-11111111.sav") == "a mod");
  CHECK(!fs::exists(into / "notes.txt"));
  // Again: what is there already is kept as it was.
  write(saves / "BO5P.sav", "played on");
  CHECK(bd::app::back_up_saves(dir.path, "v0.1.1-pre.71", error) == 0);
  CHECK(read(into / "BO5P.sav") == "the original");
  CHECK(read(saves / "BO5P.sav") == "played on");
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
