// What building the game library from the player's ROM needs, found on this
// computer: the builder's files and Python. The compiler is the builder's to
// fetch (tools/gamebuilder/build_game.py); Python, where there is none (as on
// most Windows computers), is the launcher's (app/fetch.h).
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <chrono>
#include <optional>
#include <string>
#include <vector>

#include "core/bytes.h"
#include "nds/program.h"

namespace bd::app {

struct FoundTool {
  bool found = false;
  std::vector<std::string> command;  // How to run it: the program, perhaps with arguments first.
  std::string version;               // As it reports it.
  std::string problem;               // Why it cannot be used, when it cannot.
};

// The builder's files: tools/gamebuilder/build_game.py, the translator and
// the runtime's headers it compiles against. In a package, "builder" next
// to the program; when run from a build of the source tree, the source tree
// above it. Nothing if neither is there.
std::optional<std::filesystem::path> find_builder();
// Python 3.10 or later.
FoundTool find_python();

// Python to download for the build where there is none: CPython for 64-bit
// Windows, as the Python project publishes it on NuGet, pinned and checked
// by its SHA-256. Nothing on other systems, which have Python or a package
// of it.
struct Download {
  std::string what;    // For people: "Python 3.13.16".
  std::string url;
  std::string sha256;  // Lowercase hexadecimal.
  std::uint64_t size;  // Bytes, for showing.
  std::string member;  // The folder of the archive that is wanted.
  std::string program; // The program in that folder.
  std::string keep_as; // The folder it is kept in, in the tools folder: "python-3.13.16".
};
std::optional<Download> python_download();

// Where what the builds need is kept between them, downloaded once (Zig, and
// Python on Windows): tools/ in the user data directory. Empty without one.
std::filesystem::path tools_folder(const std::filesystem::path& user_data);

// Where the game library is kept: game/silver-dawn-game.dll (or .so) in the
// user data directory.
std::filesystem::path game_library_path(const std::filesystem::path& user_data);

// What a program's code is: CRC-32 over the main program and every overlay
// (number, load address and bytes). A patched game (Silver Dusk, say) that
// changes code has another one than the release; one that changes only data
// has the same.
std::uint32_t program_code_id(const nds::Program& program);

// program_code_id of the European release (BO5P), as Nintendo made it.
inline constexpr std::uint32_t kReleaseCode = 0xa7765a6au;
// The same for the American release (BO5E, version 0). Its game library and
// save stay those of a changed code (BO5E-9bcb2552.sav), as they always were.
inline constexpr std::uint32_t kAmericanReleaseCode = 0x9bcb2552u;

// The code of the European release, as Nintendo made it.
bool is_release_code(std::uint32_t code_id);

// For changed code, the folder of its own game library and the ending of its
// own save's name: game/<id>/ and BO5P-<id>.sav, so that a patched game and
// the release never share either. Empty for the release.
std::string code_variant(std::uint32_t code_id);

// The game library for this code: game/<id>/silver-dawn-game.dll when the
// code is changed and that file is there, else, for the European game, the
// usual one (whose overlays' translations the runtime checks against the code
// in memory, so it is still right, only less of it is native). The release's
// is that of the game's own release (release_library_path): a European mod
// borrows the European game's, an American mod the American game's.
std::filesystem::path game_library_path(const std::filesystem::path& user_data, std::uint32_t code_id,
                                        std::string_view game_code = "BO5P");

// The release of a game code, as Nintendo made it: kReleaseCode for the
// European game (BO5P), kAmericanReleaseCode for the American (BO5E); 0 for
// any other.
std::uint32_t release_code_of(std::string_view game_code);
// The release's game library for a game code: the one a mod of that release
// without a library of its own plays with (what it changed interpreted).
// game/silver-dawn-game.dll for the European game, game/9bcb2552/ for the
// American (whose code counts as changed, so its library has always been
// in a folder of its own). Empty for any other game.
std::filesystem::path release_library_path(const std::filesystem::path& user_data, std::string_view game_code);

// Where the builder puts the game library for this code: game/<id>/ for
// changed code, the usual place for the release.
std::filesystem::path game_library_build_path(const std::filesystem::path& user_data, std::uint32_t code_id);

// The name of the save for this game code and code: BO5P.sav for the release,
// BO5P-<id>.sav for changed code.
std::string save_file_name(std::string_view game_code, std::uint32_t code_id);

// A mod that changes only data (places, people, texts) keeps the release's
// code, so save_file_name alone would give it the original's save, which it
// would then overwrite. Such a mod has a save of its own instead:
// <game code>-mod-<id>.sav (BO5P-mod-1a2b3c4d.sav, BO5E-mod-...), with
// mod_save_id's id. A mod is a ROM Silver Dusk's mod kit wrote (its footer,
// is_silver_dusk_rom) or one whose game data is not the release's
// (rom_data_crc); the original, and a mod of changed code (its own
// BO5P-<code>.sav already), keep their names.

// CRC-32 of a ROM's game data: its bytes from 0x8000 (after the header and
// the secure area, which dumps keep encrypted or not) up to its used size
// (header 0x80), so that a trimmed copy of the release counts as it.
std::uint32_t rom_data_crc(ByteSpan rom);
inline constexpr std::uint32_t kReleaseDataCrc = 0x3f17a554u;          // BO5P, as Nintendo made it.
inline constexpr std::uint32_t kAmericanReleaseDataCrc = 0x892e5415u;  // BO5E, as Nintendo made it.
// Whether a ROM of the European or American game is a mod though its code
// may be the release's: Silver Dusk's footer at its end, or game data that is
// not the release's. False for other games.
bool is_data_mod(ByteSpan rom, std::string_view game_code);
// The id of a mod's own save: CRC-32 of the ROM's full path (in lower case
// on Windows), eight hexadecimal digits. The same while the mod stays where
// it is: Silver Dusk and the launcher's mod updates write a changed mod over
// its ROM, at the same path. (Silver Dusk's footer names no project id: the
// project it carries changes with every edit.)
std::string mod_save_id(const std::filesystem::path& rom);
// The save's name for a game: save_file_name, but <game code>-mod-<id>.sav for
// a mod with the release's code.
std::string game_save_file_name(std::string_view game_code, std::uint32_t code_id, bool mod,
                                const std::filesystem::path& rom);
// Whether the game has a save of its own apart from the one save_file_name
// names (a mod with the release's code).
bool has_mod_save(std::string_view game_code, std::uint32_t code_id, bool mod);
// The first time such a mod is played, it goes on from the save it shared
// with the original until now: a copy of that save (and of the files beside
// it, the enemies fought and the training ground's records), only where the
// mod has none of its own yet. The original's files are never changed,
// moved or removed. True when the save was copied; `error` says what failed.
bool take_over_shared_save(const std::filesystem::path& saves, std::string_view game_code, std::uint32_t code_id,
                           bool mod, const std::filesystem::path& rom, std::string& error);
// The files kept beside a save (main.cpp): what it fought, the training
// ground's records. For BO5P.sav: BO5P.gegner.txt, BO5P.uebung.txt.
std::vector<std::filesystem::path> save_side_files(const std::filesystem::path& save);

// The release's code (its main program and overlays, as program_from_rom
// gives them), kept in the user data folder when the release is played, so
// that a mod without a game library of its own can run with the release's:
// what the mod changed is interpreted, the rest runs translated
// (nds::Console::set_code_reference). Made from the player's own ROM; it
// stays on their computer.
std::filesystem::path release_code_path(const std::filesystem::path& user_data, std::string_view game_code = "BO5P");
bool save_program_code(const std::filesystem::path& path, const nds::Program& program);
std::optional<nds::Program> load_program_code(const std::filesystem::path& path);

// The European ROM as Nintendo made it, untrimmed: the base every Silver Dusk
// patch (.xdelta) is made against. CRC-32 and size of the whole file.
inline constexpr std::uint32_t kReleaseRomCrc = 0xc92c3e10u;
inline constexpr std::uint64_t kReleaseRomSize = 268435456u;

// Why a ROM of this game code and code cannot take a patch, or empty when it
// can: Silver Dusk makes a patch from a European or American ROM, unchanged
// or itself changed before (a mod on a mod), so the Japanese one (whose code
// lies at other addresses) takes none. That the ROM is the very one the
// patch was made from, the patch checks itself (its checksum).
std::string patch_base_problem(std::string_view game_code, std::uint32_t code_id);

// For a patch that failed: that it fits only the ROM it was built from, with
// this ROM's CRC-32; empty for the unchanged European ROM (the patch itself
// is at fault then).
std::string patch_base_hint(std::string_view game_code, std::uint64_t size, std::uint32_t file_crc);

// A patch (.xdelta) applied to a ROM: the patched ROM is written next to the
// ROM, named after the patch, never over another file of that name with
// other contents ("<patch> (2).nds" then). The path written, or false with
// `error` saying why not.
bool write_patched_rom(const std::filesystem::path& rom, const std::filesystem::path& patch,
                       std::filesystem::path& written, std::string& error);
// The same with the patched bytes already made (the patch applied to `rom`
// elsewhere): written next to `rom`, named after `patch`, as above.
bool write_patched_rom_bytes(const std::filesystem::path& rom, const std::filesystem::path& patch,
                             const std::vector<std::uint8_t>& patched, std::filesystem::path& written,
                             std::string& error);

// The save `from` copied to `to` when `to` does not exist yet (the save of a
// mod changed again, taken over); `from` is kept. False when nothing was
// copied, with `error` set if copying failed.
bool take_over_save_file(const std::filesystem::path& from, const std::filesystem::path& to, std::string& error);

// The newest .nds file written in `folders` after `since` and unchanged for
// `settle` (written whole), other than `except`: the ROM the town builder
// wrote.
std::optional<std::filesystem::path> newest_rom_written(const std::vector<std::filesystem::path>& folders,
                                                        const std::filesystem::path& except,
                                                        std::filesystem::file_time_type since,
                                                        std::filesystem::file_time_type now,
                                                        std::chrono::seconds settle,
                                                        std::filesystem::file_time_type* when = nullptr);

// Whether a ROM was written by Silver Dusk's mod kit: it ends in the kit's
// footer (its sdmark.go, "SDFOOT01" 32 bytes before the end).
bool is_silver_dusk_rom(const std::filesystem::path& rom);

// A game the launcher has had chosen: the original or a mod, each with its
// own save (save_file_name). The launcher's Mods page lists them, kept in
// games.txt in the user data folder, a line each: the game code, the code
// (program_code_id, in hexadecimal), 1 for a mod or 0, and the ROM's path,
// separated by tabs. Read from there, so that the list needs no ROM read.
struct KnownGame {
  std::filesystem::path rom;
  std::string game_code;  // BO5P
  std::uint32_t code_id = 0;
  bool mod = false;
};
inline constexpr std::size_t kMostKnownGames = 16;
std::filesystem::path known_games_file(const std::filesystem::path& user_data);
// The list in the file; lines that cannot be read are left out.
std::vector<KnownGame> read_known_games(const std::filesystem::path& file);
// `game` first in the list (the one chosen last), each ROM once, at most
// kMostKnownGames.
std::vector<KnownGame> with_known_game(std::vector<KnownGame> games, const KnownGame& game);
bool write_known_games(const std::filesystem::path& file, const std::vector<KnownGame>& games);
// The code the list knew `game`'s ROM by, when the ROM has changed since (a
// mod built again in Silver Dusk, after an update or by the player): its
// save is that code's. Nothing when it is new or the same.
std::optional<std::uint32_t> code_before(const std::vector<KnownGame>& games, const KnownGame& game);

// Before an update: a copy of each save (saves/*.sav, their .backup and the
// files beside them, .gegner.txt and .uebung.txt) in
// saves/update-from-<version>/, named after the version updated from (this
// one, BD_VERSION), where none is there yet; no save is overwritten. Only the
// last kMostUpdateBackups of those folders are kept (with the ones of before,
// before-v<version>/, named after the version updated to): the oldest go.
// Returns how many were copied; `error` says what failed.
inline constexpr std::size_t kMostUpdateBackups = 10;
std::size_t back_up_saves(const std::filesystem::path& user_data, const std::string& version, std::string& error);
// The folder's name for a version: update-from-0.1.0-pre.469.
std::string update_backup_folder_name(const std::string& version);
// Whether a folder in saves/ is an update's backup (never a mod update's,
// before-<id>-<version>/).
bool is_update_backup_folder(std::string_view name);
// Removes the update backups in `saves` but the newest `keep`; returns how
// many were removed.
std::size_t prune_update_backups(const std::filesystem::path& saves, std::size_t keep);

// The game libraries built before they were named silver-dawn-game:
// game/bright-dawn-game.dll (.so), and the same in the folders of changed
// codes and of the American release (game/<id>/), renamed to the name of now
// where there is none of that name yet. Returns how many were renamed.
std::size_t rename_old_game_libraries(const std::filesystem::path& user_data);

// What the game folder (game/ in the user data folder) holds that is no
// longer needed: in the folders of changed codes (game/<id>/) not in `keep`,
// the game set up, its build log and a half-written library ("*.new"), and
// the folder when nothing else is in it; anywhere, a half-written library;
// and copies of the library of older versions (silver-dawn-game-*.dll, and
// bright-dawn-game-*.dll of before the rename); a library of the old name
// beside one of the name of now.
// Only what the builder writes is listed: nothing else, never a save.
std::vector<std::filesystem::path> stale_game_files(const std::filesystem::path& game_folder,
                                                    const std::vector<std::uint32_t>& keep);
// Removes them; returns how many were removed.
std::size_t remove_stale_game_files(const std::filesystem::path& game_folder, const std::vector<std::uint32_t>& keep);

// How the launcher opens when the game of the chosen ROM is not set up for
// this program (its game library is missing, of another game key, or
// damaged, and a mod cannot borrow the release's). A player who has set up
// a game before (a game is known, a ROM is remembered, or a game library of
// before is in the user data folder) never sees the first start's page
// again: the game is set up again in the launcher itself, on the Play page,
// with a card that shows how it goes (an update that changed the builder's
// files, a mod built again with changed code). Only the very first start,
// with nothing of before, opens on the first start's page.
enum class LauncherOpening { Launcher, SetUpInLauncher, FirstSetup };
struct LauncherFacts {
  bool built_in = false;        // The developers' build, with the game linked in: never a setup.
  bool game_ready = false;      // The chosen game's library can be used, or the release's for a mod.
  bool known_games = false;     // games.txt lists a game.
  bool rom_remembered = false;  // The settings name a ROM chosen before.
  bool library_kept = false;    // A game library of before is in the user data folder (any_game_library).
};
LauncherOpening launcher_opening(const LauncherFacts& facts);

// Why the game is set up (again), for the words on the launcher's card.
//   NewVersion  the game library of before is of another game key: an update
//               changed the builder's files (never for a change of the
//               program alone; CMakeLists.txt, BD_GAME_KEY);
//   ChangedMod  the chosen mod's ROM, at the same path, has other code than
//               when it was chosen last (code_before): built again by Silver
//               Dusk with changed code (a change of its data only keeps its
//               code, program_code_id, and needs no setup);
//   Damaged     a game library is there, but cannot be used;
//   NotYet      none was set up for this game before.
enum class SetupCause { NotYet, NewVersion, ChangedMod, Damaged };
SetupCause setup_cause(bool other_version, bool damaged, bool code_changed, bool mod);

// Whether the game folder (game/ in the user data folder) holds a game
// library of any version or code: a game was set up on this computer before.
bool any_game_library(const std::filesystem::path& user_data);

// A path as UTF-8 text, for showing and for passing to programs.
std::string utf8(const std::filesystem::path& path);
std::filesystem::path from_utf8(const std::string& text);

}  // namespace bd::app
