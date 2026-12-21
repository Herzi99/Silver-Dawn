// Mod packages of Silver Dusk: the manifest read, the patch chosen for the
// player's release, versions compared, update sources and the list of
// installed mods, and a package read from a zip and installed on a small
// made-up "ROM" (no game data).
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>

#include "app/mod_install.h"
#include "core/sha1.h"
#include "temp_dir.h"
#include "test.h"
#include "ui/mod_package.h"

using bd::ui::InstalledMod;
using bd::ui::ModManifest;
using bd::ui::ModUpdateSource;
using bd::ui::mod_version_newer;
using bd::ui::parse_mod_manifest;
using bd::ui::parse_mod_version;
using bd::ui::parse_update_source;

namespace {

std::string sha1(const std::vector<std::uint8_t>& data) { return bd::sha1_hex(bd::ByteSpan(data.data(), data.size())); }

// A manifest as Silver Dusk writes it, with both releases.
std::string manifest_json(const std::string& version = "1.2.0", const std::string& eu_sha1 = std::string(40, 'a')) {
  return R"({
  "format": "silverdusk-mod", "formatVersion": 1, "id": "probe-mod", "name": "Probe \"Mod\" \u00e9",
  "author": "Herzi99", "version": ")" + version + R"(",
  "description": {"de": "Eine Probe.", "en": "A test."},
  "update": "https://github.com/Owner/probe-mod",
  "patches": [
    {"release": "EU", "game": "BO5P", "file": "Probe_Mod_EU.xdelta", "size": 10, "sha1": ")" + eu_sha1 + R"(",
     "source": "0b60543279fcd04c437ee22906e10887475a48ea", "target": ")" + std::string(40, 'b') + R"("},
    {"release": "US", "game": "BO5E", "file": "Probe_Mod_US.xdelta", "size": 11, "sha1": ")" + std::string(40, 'c') + R"(",
     "source": "298541e857fff37c29f45c043e50d3ae7da00015", "target": ")" + std::string(40, 'd') + R"("}
  ],
  "built": "2026-12-21", "somethingNew": {"a": [1, 2.5, null, true]}
})";
}

// A VCDIFF patch with one window that ADDs all of `target` (the decoder
// takes it as Silver Dusk's own patches).
std::vector<std::uint8_t> add_patch(const std::vector<std::uint8_t>& target) {
  std::vector<std::uint8_t> p = {0xD6, 0xC3, 0xC4, 0x00, 0x00};
  const auto varint = [](std::vector<std::uint8_t>& out, std::uint64_t v) {
    std::uint8_t tmp[10];
    int n = 0;
    tmp[n++] = static_cast<std::uint8_t>(v & 0x7f);
    for (v >>= 7; v > 0; v >>= 7) tmp[n++] = static_cast<std::uint8_t>((v & 0x7f) | 0x80);
    while (n > 0) out.push_back(tmp[--n]);
  };
  std::vector<std::uint8_t> inst = {1};
  varint(inst, target.size());
  std::vector<std::uint8_t> body;
  varint(body, target.size());
  body.push_back(0);
  varint(body, target.size());
  varint(body, inst.size());
  varint(body, 0);
  body.insert(body.end(), target.begin(), target.end());
  body.insert(body.end(), inst.begin(), inst.end());
  p.push_back(0);  // No source window.
  varint(p, body.size());
  p.insert(p.end(), body.begin(), body.end());
  return p;
}

// A zip of stored files.
std::vector<std::uint8_t> stored_zip(const std::vector<std::pair<std::string, std::vector<std::uint8_t>>>& files) {
  std::vector<std::uint8_t> zip, dir;
  const auto u16 = [](std::vector<std::uint8_t>& o, std::uint32_t v) {
    o.push_back(v & 0xff);
    o.push_back((v >> 8) & 0xff);
  };
  const auto u32 = [&](std::vector<std::uint8_t>& o, std::uint32_t v) {
    u16(o, v & 0xffff);
    u16(o, v >> 16);
  };
  for (const auto& [name, data] : files) {
    const std::uint32_t local = static_cast<std::uint32_t>(zip.size());
    u32(zip, 0x04034b50u);
    u16(zip, 10), u16(zip, 0), u16(zip, 0), u16(zip, 0), u16(zip, 0);
    u32(zip, 0), u32(zip, static_cast<std::uint32_t>(data.size())), u32(zip, static_cast<std::uint32_t>(data.size()));
    u16(zip, static_cast<std::uint32_t>(name.size())), u16(zip, 0);
    zip.insert(zip.end(), name.begin(), name.end());
    zip.insert(zip.end(), data.begin(), data.end());
    u32(dir, 0x02014b50u);
    u16(dir, 20), u16(dir, 10), u16(dir, 0), u16(dir, 0), u16(dir, 0), u16(dir, 0);
    u32(dir, 0), u32(dir, static_cast<std::uint32_t>(data.size())), u32(dir, static_cast<std::uint32_t>(data.size()));
    u16(dir, static_cast<std::uint32_t>(name.size())), u16(dir, 0), u16(dir, 0), u16(dir, 0), u16(dir, 0);
    u32(dir, 0), u32(dir, local);
    dir.insert(dir.end(), name.begin(), name.end());
  }
  const std::uint32_t at = static_cast<std::uint32_t>(zip.size());
  zip.insert(zip.end(), dir.begin(), dir.end());
  u32(zip, 0x06054b50u);
  u16(zip, 0), u16(zip, 0), u16(zip, static_cast<std::uint32_t>(files.size())), u16(zip, static_cast<std::uint32_t>(files.size()));
  u32(zip, static_cast<std::uint32_t>(dir.size())), u32(zip, at), u16(zip, 0);
  return zip;
}

void write(const std::filesystem::path& path, const std::vector<std::uint8_t>& data) {
  std::ofstream out(path, std::ios::binary);
  out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
}

}  // namespace

TEST(mod_package_reads_a_manifest_as_silver_dusk_writes_it) {
  std::string error;
  const auto m = parse_mod_manifest(manifest_json(), &error);
  REQUIRE(m.has_value());
  CHECK(m->id == "probe-mod");
  CHECK(m->name == "Probe \"Mod\" \xc3\xa9");
  CHECK(m->version == "1.2.0");
  CHECK(m->author == "Herzi99");
  CHECK(m->patches.size() == 2);
  CHECK(bd::ui::description_in(*m, "de") == "Eine Probe.");
  CHECK(bd::ui::description_in(*m, "fr") == "A test.");  // English where there is none.
  CHECK(bd::ui::releases_text(*m) == "EU, US");
  // Not a manifest this program can use.
  CHECK(!parse_mod_manifest("{}", &error));
  CHECK(!parse_mod_manifest(R"({"format": "other"})", &error));
  std::string newer = manifest_json();
  newer.replace(newer.find("\"formatVersion\": 1"), 18, "\"formatVersion\": 2");
  CHECK(!parse_mod_manifest(newer, &error));
  CHECK(!parse_mod_manifest(manifest_json("1.2"), &error));
  std::string folder = manifest_json();
  folder.replace(folder.find("Probe_Mod_EU.xdelta"), 19, "../Probe_Mod_EU.xd");
  CHECK(!parse_mod_manifest(folder, &error));
  std::string http = manifest_json();
  http.replace(http.find("https://github.com/Owner/probe-mod"), 34, "http://example.org/x.sdmod.json");
  CHECK(!parse_mod_manifest(http, &error));
  std::string twice = manifest_json();
  twice.replace(twice.find("\"US\", \"game\": \"BO5E\""), 20, "\"EU\", \"game\": \"BO5P\"");
  CHECK(!parse_mod_manifest(twice, &error));
  CHECK(!parse_mod_manifest(manifest_json() + "x", &error));
}

TEST(mod_package_chooses_the_patch_of_the_players_release) {
  const auto m = parse_mod_manifest(manifest_json());
  REQUIRE(m.has_value());
  CHECK(bd::ui::release_of_game("BO5P") == "EU");
  CHECK(bd::ui::release_of_game("BO5E") == "US");
  CHECK(bd::ui::release_of_game("BO5J").empty());
  CHECK(bd::ui::release_of_clean_sha1("298541e857fff37c29f45c043e50d3ae7da00015") == "US");
  CHECK(bd::ui::release_of_clean_sha1(std::string(40, '0')).empty());
  const bd::ui::ModPatch* eu = bd::ui::patch_for_release(*m, "EU");
  const bd::ui::ModPatch* us = bd::ui::patch_for_release(*m, "US");
  REQUIRE(eu != nullptr && us != nullptr);
  CHECK(eu->file == "Probe_Mod_EU.xdelta" && eu->game == "BO5P");
  CHECK(us->file == "Probe_Mod_US.xdelta" && us->game == "BO5E");
  // A mod made for one release only: none for the other.
  ModManifest only_eu = *m;
  only_eu.patches.pop_back();
  CHECK(bd::ui::patch_for_release(only_eu, "US") == nullptr);
  CHECK(bd::ui::releases_text(only_eu) == "EU");
}

TEST(mod_package_compares_versions_as_semver_does) {
  CHECK(mod_version_newer("1.2.1", "1.2.0"));
  CHECK(mod_version_newer("1.10.0", "1.9.9"));
  CHECK(mod_version_newer("2.0.0", "1.99.99"));
  CHECK(!mod_version_newer("1.2.0", "1.2.0"));
  CHECK(!mod_version_newer("1.2.0", "1.2.1"));
  CHECK(mod_version_newer("1.0.0", "1.0.0-beta.2"));  // A release after its pre-releases.
  CHECK(mod_version_newer("1.0.0-beta.11", "1.0.0-beta.2"));
  CHECK(mod_version_newer("1.0.0-beta", "1.0.0-alpha.9"));
  CHECK(mod_version_newer("1.0.0-alpha.beta", "1.0.0-alpha.1"));  // Words after numbers.
  CHECK(mod_version_newer("1.0.0-alpha.1", "1.0.0-alpha"));
  CHECK(mod_version_newer("v1.3.0", "1.2.0"));
  CHECK(!mod_version_newer("1.3", "1.2.0"));
  CHECK(!parse_mod_version("01.0.0"));
  CHECK(!parse_mod_version("1.0.0-"));
  CHECK(!parse_mod_version("1.0.0 beta"));
  CHECK(parse_mod_version("1.0.0+build.5").has_value());
}

TEST(mod_package_reads_update_sources) {
  ModUpdateSource g = parse_update_source("https://github.com/Owner/probe-mod/releases");
  CHECK(g.kind == ModUpdateSource::GitHub && g.owner == "Owner" && g.repo == "probe-mod");
  CHECK(bd::ui::github_latest_api(g) == "https://api.github.com/repos/Owner/probe-mod/releases/latest");
  CHECK(parse_update_source("github:a/b").kind == ModUpdateSource::GitHub);
  CHECK(parse_update_source("https://github.com/a/b.git").repo == "b");
  ModUpdateSource m = parse_update_source("https://example.org/mods/Probe.sdmod.json");
  CHECK(m.kind == ModUpdateSource::Manifest && m.url == "https://example.org/mods/Probe.sdmod.json");
  CHECK(bd::ui::url_beside(m.url, "Probe_US.xdelta") == "https://example.org/mods/Probe_US.xdelta");
  // Only https; http on this computer for tests only.
  CHECK(parse_update_source("http://example.org/x.sdmod.json").kind == ModUpdateSource::None);
  CHECK(parse_update_source("http://127.0.0.1:8000/x.sdmod.json").kind == ModUpdateSource::None);
  CHECK(parse_update_source("http://127.0.0.1:8000/x.sdmod.json", true).kind == ModUpdateSource::Manifest);
  CHECK(parse_update_source("http://example.org/x.sdmod.json", true).kind == ModUpdateSource::None);
  CHECK(parse_update_source("https://example.org/x.zip").kind == ModUpdateSource::None);
  CHECK(parse_update_source("https://github.com/a").kind == ModUpdateSource::None);
  CHECK(parse_update_source("file:///x.sdmod.json").kind == ModUpdateSource::None);
  CHECK(!bd::ui::allowed_url("https://user@example.org/x"));
}

TEST(mod_package_finds_an_update_on_a_github_release) {
  const auto newer = parse_mod_manifest(manifest_json("1.3.0"));
  REQUIRE(newer.has_value());
  const auto release = bd::ui::parse_latest_release(R"({"tag_name": "v1.3.0", "html_url": "https://github.com/Owner/probe-mod/releases/tag/v1.3.0",
    "draft": false, "assets": [
      {"name": "Probe_Mod.sdmod.json", "browser_download_url": "https://github.com/Owner/probe-mod/releases/download/v1.3.0/Probe_Mod.sdmod.json"},
      {"name": "Probe_Mod_US.xdelta", "browser_download_url": "https://github.com/Owner/probe-mod/releases/download/v1.3.0/Probe_Mod_US.xdelta",
       "digest": "sha256:ABCDEF"}]})");
  REQUIRE(release.has_value());
  REQUIRE(bd::ui::manifest_asset(*release) != nullptr);
  const InstalledMod us{"probe-mod", "1.2.0", "US", "https://github.com/Owner/probe-mod", "Probe Mod", "/roms/Probe_Mod_US.nds", ""};
  std::string why;
  const auto found = bd::ui::mod_update_from(us, *newer, bd::ui::manifest_asset(*release)->url, &*release, &why);
  REQUIRE(found.has_value());
  CHECK(found->patch_url == "https://github.com/Owner/probe-mod/releases/download/v1.3.0/Probe_Mod_US.xdelta");
  CHECK(found->patch_sha256 == "abcdef");
  // The same release's patch: the EU one is not published there.
  InstalledMod eu = us;
  eu.release = "EU";
  CHECK(!bd::ui::mod_update_from(eu, *newer, bd::ui::manifest_asset(*release)->url, &*release, &why));
  // Up to date, or another mod.
  InstalledMod same = us;
  same.version = "1.3.0";
  CHECK(!bd::ui::mod_update_from(same, *newer, "", &*release, &why));
  InstalledMod other = us;
  other.id = "other";
  CHECK(!bd::ui::mod_update_from(other, *newer, "", &*release, &why));
  // A direct manifest: the patch beside it.
  const auto direct = bd::ui::mod_update_from(eu, *newer, "https://example.org/m/Probe_Mod.sdmod.json", nullptr, &why);
  REQUIRE(direct.has_value());
  CHECK(direct->patch_url == "https://example.org/m/Probe_Mod_EU.xdelta");
}

TEST(mod_package_keeps_the_installed_mods_and_their_release) {
  std::vector<InstalledMod> mods;
  mods = bd::ui::with_installed_mod(mods, {"a", "1.0.0", "EU", "github:o/a", "A\tmod", "/r/A_EU.nds", ""});
  mods = bd::ui::with_installed_mod(mods, {"b", "0.1.0-beta.1", "US", "", "B", "/r/B_US.nds", ""});
  mods = bd::ui::with_installed_mod(mods, {"a", "1.1.0", "EU", "github:o/a", "A", "/r/A_EU.nds", ""});
  REQUIRE(mods.size() == 2);
  CHECK(mods[0].id == "a" && mods[0].version == "1.1.0");
  const std::vector<InstalledMod> back = bd::ui::parse_installed_mods(bd::ui::installed_mods_text(mods) + "broken line\n");
  REQUIRE(back.size() == 2);
  CHECK(back[1].id == "b" && back[1].release == "US" && back[1].version == "0.1.0-beta.1" && back[1].update.empty());
  CHECK(back[0].rom == std::filesystem::path("/r/A_EU.nds"));
}

TEST(mod_package_is_installed_from_a_zip_for_the_roms_release) {
  bd_test::TempDir dir;
  // A made-up "ROM" stands for the clean one: the manifest names it by its
  // own SHA-1 (the launcher checks the real ones).
  const std::vector<std::uint8_t> rom(4096, 0x5a);
  std::vector<std::uint8_t> modded(4096, 0x5a);
  modded[100] = 1;
  const std::vector<std::uint8_t> patch = add_patch(modded);
  std::string json = manifest_json("1.0.0", sha1(patch));
  json.replace(json.find("0b60543279fcd04c437ee22906e10887475a48ea"), 40, sha1(rom));
  json.replace(json.find(std::string(40, 'b')), 40, sha1(modded));
  const auto zip = stored_zip({{"mod.json", std::vector<std::uint8_t>(json.begin(), json.end())}, {"Probe_Mod_EU.xdelta", patch}});
  write(dir.path() / "Probe_Mod.sdmod", zip);
  write(dir.path() / "clean.nds", rom);
  CHECK(bd::app::is_mod_package(dir.path() / "Probe_Mod.sdmod"));
  bd::app::ModPackage package;
  std::string error;
  REQUIRE(bd::app::read_mod_package(dir.path() / "Probe_Mod.sdmod", package, error));
  CHECK(package.files.size() == 1);  // The US patch is not in it.
  const bd::ui::ModPatch* eu = bd::ui::patch_for_release(package.manifest, "EU");
  REQUIRE(eu != nullptr);
  const std::filesystem::path out = bd::app::mod_rom_path(dir.path() / "clean.nds", *eu);
  CHECK(out.filename() == "Probe_Mod_EU.nds");
  REQUIRE(bd::app::install_mod_patch(dir.path() / "clean.nds", *eu, package.files.at(eu->file), out, error));
  CHECK(bd::app::sha1_of_file(out).value_or("") == sha1(modded));
  // A changed patch, or another ROM: refused, nothing written.
  std::vector<std::uint8_t> bad = package.files.at(eu->file);
  bad.back() ^= 1;
  CHECK(!bd::app::install_mod_patch(dir.path() / "clean.nds", *eu, bad, dir.path() / "x.nds", error));
  write(dir.path() / "other.nds", std::vector<std::uint8_t>(4096, 1));
  CHECK(!bd::app::install_mod_patch(dir.path() / "other.nds", *eu, package.files.at(eu->file), dir.path() / "y.nds", error));
  CHECK(!std::filesystem::exists(dir.path() / "x.nds") && !std::filesystem::exists(dir.path() / "y.nds"));
  // The same package as a folder with the manifest beside the patch.
  std::filesystem::create_directories(dir.path() / "folder");
  write(dir.path() / "folder" / "Probe_Mod.sdmod.json", std::vector<std::uint8_t>(json.begin(), json.end()));
  write(dir.path() / "folder" / "Probe_Mod_EU.xdelta", patch);
  CHECK(bd::app::is_mod_package(dir.path() / "folder"));
  bd::app::ModPackage from_folder;
  REQUIRE(bd::app::read_mod_package(dir.path() / "folder", from_folder, error));
  CHECK(from_folder.files.count("Probe_Mod_EU.xdelta") == 1);
  // A save backed up before an update, once.
  std::filesystem::create_directories(dir.path() / "saves");
  write(dir.path() / "saves" / "BO5P-12345678.sav", std::vector<std::uint8_t>(16, 7));
  CHECK(bd::app::back_up_mod_save(dir.path(), "BO5P-12345678.sav", "probe-mod", "1.0.0", error) == 1);
  CHECK(std::filesystem::exists(dir.path() / "saves" / "before-probe-mod-1.0.0" / "BO5P-12345678.sav"));
  CHECK(bd::app::back_up_mod_save(dir.path(), "BO5P-12345678.sav", "probe-mod", "1.0.0", error) == 0);
}

TEST(sha1_gives_the_standards_digests) {
  const std::string abc = "abc";
  CHECK(bd::sha1_hex(bd::ByteSpan(reinterpret_cast<const std::uint8_t*>(abc.data()), abc.size())) ==
        "a9993e364706816aba3e25717850c26c9cd0d89d");
  CHECK(bd::sha1_hex(bd::ByteSpan()) == "da39a3ee5e6b4b0d3255bfef95601890afd80709");
}

namespace {

// A save file as the game writes it, made up: two copies of one saved game,
// with `flags` set and the party in `area`.
std::vector<std::uint8_t> made_save(std::initializer_list<std::uint32_t> flags, int area) {
  std::vector<std::uint8_t> save(16 * bd::ui::kSaveBlock, 0xff);
  for (std::size_t block : {std::size_t{0}, std::size_t{1}}) {
    std::uint8_t* b = save.data() + block * bd::ui::kSaveBlock;
    std::fill(b, b + bd::ui::kSaveBlock, 0);
    std::memcpy(b, "TLMCDDSG", 8);
    b[0x14] = 5;
    for (std::uint32_t n : flags) b[bd::ui::kSaveFlagsAt + n / 8] |= static_cast<std::uint8_t>(1u << (n % 8));
    b[bd::ui::kSaveAreaAt] = static_cast<std::uint8_t>(area & 0xff);
    b[bd::ui::kSaveAreaAt + 1] = static_cast<std::uint8_t>(area >> 8);
  }
  return save;
}

}  // namespace

TEST(mod_package_takes_only_a_save_of_the_original_game_for_a_story_patch) {
  // The game's own flags (up to 0xfff), the party in Tinker's shop: fine.
  CHECK(bd::ui::original_save_problem(made_save({0x10, 0x711, 0xffe}, 23)).empty());
  CHECK(bd::ui::original_save_problem(made_save({}, 458)).empty());  // The battles' area.
  // A flag only Silver Dusk's mods set, or a mod's own town: refused.
  CHECK(!bd::ui::original_save_problem(made_save({0x1000}, 23)).empty());
  CHECK(!bd::ui::original_save_problem(made_save({0x1df9}, 23)).empty());
  CHECK(bd::ui::original_save_problem(made_save({0x1400, 0x1e00}, 23)).empty());  // The game's own, as saves show.
  CHECK(!bd::ui::original_save_problem(made_save({}, 463)).empty());
  CHECK(!bd::ui::original_save_problem(std::vector<std::uint8_t>(16 * bd::ui::kSaveBlock, 0xff)).empty());
  CHECK(!bd::ui::original_save_problem({}).empty());
}

TEST(mod_package_keeps_a_story_patchs_kind) {
  std::vector<InstalledMod> mods = {{"s", "1.0.0", "US", "", "Story", "/r/S_US.nds", "story"},
                                    {"t", "1.0.0", "EU", "", "Town", "/r/T_EU.nds", ""}};
  const std::vector<InstalledMod> back = bd::ui::parse_installed_mods(bd::ui::installed_mods_text(mods));
  REQUIRE(back.size() == 2);
  CHECK(back[0].kind == "story" && back[1].kind.empty());
  std::string json = manifest_json();
  json.replace(json.find("\"author\""), 8, "\"kind\": \"story\", \"author\"");
  const auto m = parse_mod_manifest(json);
  REQUIRE(m.has_value());
  CHECK(m->kind == "story");
}
