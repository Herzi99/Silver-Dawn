// Installing a mod package of Silver Dusk (ui/mod_package.h): the package
// read (a .sdmod or .zip, a folder, or a manifest with the patches beside
// it), the patch for the player's release chosen, checked and applied to the
// player's clean ROM, and the mod's ROM written next to it. The clean ROM is
// only read.
#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "ui/mod_package.h"

namespace bd::app {

// What the launcher takes as a mod package: a .sdmod, a .zip, a
// .sdmod.json, or a folder holding a .sdmod.json or mod.json.
bool is_mod_package(const std::filesystem::path& path);

struct ModPackage {
  ui::ModManifest manifest;
  std::map<std::string, std::vector<std::uint8_t>> files;  // The patches there are, by file name.
};

// The files of a zip (stored or deflated), by name; false with `error` if it
// is not one this can read.
bool read_zip(const std::vector<std::uint8_t>& zip, std::map<std::string, std::vector<std::uint8_t>>& files,
              std::string& error);

// The package at `path`; false with `error` saying why not.
bool read_mod_package(const std::filesystem::path& path, ModPackage& package, std::string& error);

// The SHA-1 of a file, in hexadecimal; nothing if it cannot be read.
std::optional<std::string> sha1_of_file(const std::filesystem::path& path);

// Where the mod's ROM is written: next to the clean ROM, named after the
// patch ("Probe_Mod_EU.nds"). The same place for every version of the mod,
// so that its save goes on with it.
std::filesystem::path mod_rom_path(const std::filesystem::path& clean_rom, const ui::ModPatch& patch);

// `patch` (the bytes of patch.file) applied to the clean ROM at `clean_rom`
// and written to `out`: the patch checked against its SHA-1, the ROM
// against the patch's source, the result against its target; written to a
// new file first and put in place of `out` only when whole. False with
// `error` saying why, nothing written then.
bool install_mod_patch(const std::filesystem::path& clean_rom, const ui::ModPatch& patch,
                       const std::vector<std::uint8_t>& patch_bytes, const std::filesystem::path& out,
                       std::string& error);

// Before a mod is updated: a copy of its save (saves/<name>, and its
// .backup) in saves/before-<id>-<version>/, where none is there yet. How
// many files were copied; `error` says what failed.
std::size_t back_up_mod_save(const std::filesystem::path& user_data, const std::string& save_name,
                             const std::string& id, const std::string& version, std::string& error);

}  // namespace bd::app
