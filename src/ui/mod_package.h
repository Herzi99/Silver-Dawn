// Mod packages of Silver Dusk: what a package's manifest says, which of its
// patches fits the player's ROM, how versions compare, where a mod looks for
// a newer version, and the list of mods installed here. All of it without
// files or the network, so that it can be tested (the launcher reads and
// downloads, app/mod_install.h and app/mod_update.h).
//
// A package is a .sdmod (a zip of mod.json and the patches), or a folder or
// zip with <Mod>.sdmod.json (or mod.json) and the patches beside it. Its
// manifest (Silver Dusk's modpaket.go writes it):
//
//   {"format": "silverdusk-mod", "formatVersion": 1, "id": "probe-mod",
//    "name": "Probe Mod", "author": "...", "version": "1.2.0",
//    "description": {"de": "...", "en": "..."}, "kind": "story" (optional),
//    "update": "https://github.com/<owner>/<repo>" | "https://.../<Mod>.sdmod.json",
//    "patches": [{"release": "EU", "game": "BO5P", "file": "Probe_Mod_EU.xdelta",
//                 "size": 123, "sha1": "<the patch file>",
//                 "source": "<the clean ROM>", "target": "<the patched ROM>",
//                 "url": "https://..." (optional)}, ...]}
//
// One patch per release: EU for the European ROM (BO5P), US for the
// American one (BO5E). The player's release is that of their ROM; a mod
// installed for one release is updated with that release's patch.
#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "ui/update_check.h"

namespace bd::ui {

inline constexpr std::string_view kModFormat = "silverdusk-mod";
inline constexpr int kModFormatVersion = 1;

// SHA-1 of the clean dumps the patches are made from.
inline constexpr std::string_view kCleanEuropeSha1 = "0b60543279fcd04c437ee22906e10887475a48ea";
inline constexpr std::string_view kCleanAmericaSha1 = "298541e857fff37c29f45c043e50d3ae7da00015";

struct ModPatch {
  std::string release;  // "EU" or "US".
  std::string game;     // "BO5P" or "BO5E".
  std::string file;     // Its file name in the package (no folder).
  std::string url;      // Where to download it from, if the manifest says (https).
  std::uint64_t size = 0;
  std::string sha1;     // Of the patch file.
  std::string source;   // Of the ROM it applies to.
  std::string target;   // Of the patched ROM.
};

struct ModManifest {
  std::string id, name, author, version, update, kind;
  std::map<std::string, std::string> description;  // By language ("de", "en", ...).
  std::vector<ModPatch> patches;
};

// The manifest in `json`; nothing, with `error` saying why, when it is not
// one this program can use (another format, no name, a version that is not
// semver, a patch without its checksums, a file name with a folder, a URL
// that is not https).
std::optional<ModManifest> parse_mod_manifest(std::string_view json, std::string* error = nullptr);

// The release of a game code: "EU" for BO5P, "US" for BO5E, else empty.
std::string release_of_game(std::string_view game_code);
// The release of a clean ROM by its SHA-1; empty for any other.
std::string release_of_clean_sha1(std::string_view sha1);
// The manifest's patch for a release; null when it has none.
const ModPatch* patch_for_release(const ModManifest& manifest, std::string_view release);
// The releases it has, "EU, US".
std::string releases_text(const ModManifest& manifest);
// The description in `language`, else English, else any; empty if none.
std::string description_in(const ModManifest& manifest, std::string_view language);

// A version as semver has it: "1.2.0", "1.3.0-beta.2" (a "v" in front is
// allowed, as tags have it).
struct ModVersion {
  int major = 0, minor = 0, patch = 0;
  std::vector<std::string> pre;  // The pre-release's parts; empty for a release.
};
std::optional<ModVersion> parse_mod_version(std::string_view text);
// Whether `a` is newer than `b`, by semver's order (a release after its
// pre-releases; numeric parts by number, before words).
bool mod_version_newer(const ModVersion& a, const ModVersion& b);
// The same for texts; false when either is not a version.
bool mod_version_newer(std::string_view a, std::string_view b);

// Where a mod looks for a newer version.
struct ModUpdateSource {
  enum Kind { None, GitHub, Manifest } kind = None;
  std::string owner, repo;  // GitHub.
  std::string url;          // Manifest: the .sdmod.json.
};
// From the manifest's "update": "https://github.com/<owner>/<repo>[/...]",
// "github:<owner>/<repo>", or the https address of a .sdmod.json. `local`
// (for tests only) lets http://127.0.0.1 and http://localhost through.
ModUpdateSource parse_update_source(std::string_view text, bool local = false);
// GitHub's API for the newest release of the source's repository.
std::string github_latest_api(const ModUpdateSource& source);
// Whether `url` may be downloaded from: https (or, with `local`, http on
// this computer only).
bool allowed_url(std::string_view url, bool local = false);
// A file beside the manifest at `manifest_url`: its folder and `file`.
std::string url_beside(std::string_view manifest_url, std::string_view file);

// A release's manifest asset (<Mod>.sdmod.json); null if it has none.
const ReleaseAsset* manifest_asset(const Release& release);
// The newest release in the answer of releases/latest (one object), read
// as parse_releases reads a list.
std::optional<Release> parse_latest_release(std::string_view json);

// Where the patch of `patch` is downloaded from: its own url; for a
// GitHub release the asset of its name; else beside the manifest. Empty
// when there is none.
std::string patch_download_url(const ModPatch& patch, const std::string& manifest_url, const Release* release);

// A mod installed here: which, which version, for which release, and the
// ROM it made (next to the player's clean ROM). Kept in mods.txt in the user
// data folder, a line each, fields separated by tabs: id, version, release,
// update source, name, ROM path, and the kind ("story" for a story patch;
// empty, and left out by lists of before, for any other mod). Read from
// there, so that the update check needs no ROM read.
struct InstalledMod {
  std::string id, version, release, update, name;
  std::filesystem::path rom;
  std::string kind;
};
std::filesystem::path installed_mods_file(const std::filesystem::path& user_data);
std::vector<InstalledMod> read_installed_mods(const std::filesystem::path& file);
std::vector<InstalledMod> parse_installed_mods(std::string_view text);
std::string installed_mods_text(const std::vector<InstalledMod>& mods);
bool write_installed_mods(const std::filesystem::path& file, const std::vector<InstalledMod>& mods);
// `mod` in the list, in place of the one of the same id and release.
std::vector<InstalledMod> with_installed_mod(std::vector<InstalledMod> mods, const InstalledMod& mod);

// What the update check found for one installed mod.
struct ModUpdateFound {
  InstalledMod installed;
  ModManifest manifest;     // The newer version's.
  std::string patch_url;    // The patch for the installed release.
  std::string patch_sha256; // GitHub's digest of it, if it gives one.
};
// Whether `manifest` (fetched from the installed mod's source) is a newer
// version of it with a patch for its release; the update then, else
// nothing, with `why` saying so for the log.
std::optional<ModUpdateFound> mod_update_from(const InstalledMod& installed, const ModManifest& manifest,
                                              const std::string& manifest_url, const Release* release,
                                              std::string* why = nullptr);

// A story patch (kind "story") goes on from the player's save of the
// original game: a copy of it becomes the patch's own save. Whether `save`
// (a save file of the game, its blocks as the game writes them) can be that
// save: empty when it can, else why not. Refused are a file with no saved
// game, and saves that show a mod of Silver Dusk was played with them: a
// story flag set that only Silver Dusk's mods use (0x1000-0x13ff and
// 0x1c00-0x1dff, which the game never sets), or the party standing in one
// of the areas Silver Dusk builds its own towns in (448-463, but 458, the
// battles' area). Which game a save belongs to the launcher knows by its
// name (one save a program code: BO5P.sav is the European game's).
std::string original_save_problem(const std::vector<std::uint8_t>& save);
// The story flags of the newest saved game in a save file, and its area;
// false if it holds none.
bool newest_save_flags(const std::vector<std::uint8_t>& save, std::vector<std::uint8_t>& flags, int& area);
inline constexpr std::size_t kSaveBlock = 0x4000;
inline constexpr std::size_t kSaveFlagsAt = 0x20 + 0xB08;  // 8192 flags, a bit each (in memory EU 0x0207BD0C).
inline constexpr std::size_t kSaveAreaAt = 0x2C20;

}  // namespace bd::ui
