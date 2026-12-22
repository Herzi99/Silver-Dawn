// Finding the ROM a patch was made from (app/patch_rom_search.h), with small
// made-up "ROMs": a DS header with Dark Dawn's game code and a few bytes.

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "app/patch_rom_search.h"
#include "app/vcdiff.h"
#include "core/sha1.h"
#include "temp_dir.h"
#include "test.h"

namespace {

namespace fs = std::filesystem;
using Bytes = std::vector<std::uint8_t>;

// A ROM of `game` whose bytes after the header are `seed`, counted on.
Bytes fake_rom(const char* game, std::uint8_t seed, std::size_t size = 0x400) {
  Bytes rom(size);
  for (std::size_t i = 0; i < size; ++i) rom[i] = static_cast<std::uint8_t>(seed + i * 7);
  for (int i = 0; i < 4; ++i) rom[0x0C + i] = static_cast<std::uint8_t>(game[i]);
  return rom;
}

void put(const fs::path& path, const Bytes& bytes) {
  std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()),
                                              static_cast<std::streamsize>(bytes.size()));
}

void varint(Bytes& out, std::uint64_t v) {
  Bytes digits{static_cast<std::uint8_t>(v & 0x7F)};
  while ((v >>= 7) != 0) digits.insert(digits.begin(), static_cast<std::uint8_t>(0x80 | (v & 0x7F)));
  out.insert(out.end(), digits.begin(), digits.end());
}

std::uint32_t adler(const Bytes& b) {
  std::uint32_t a = 1, s = 0;
  for (std::uint8_t c : b) {
    a = (a + c) % 65521u;
    s = (s + a) % 65521u;
  }
  return (s << 16) | a;
}

// A patch as Silver Dusk writes them (one window, xdelta3's Adler-32):
// the whole source copied, then `extra` added.
Bytes make_patch(const Bytes& source, const Bytes& extra) {
  Bytes target = source;
  target.insert(target.end(), extra.begin(), extra.end());
  Bytes inst, addr;
  inst.push_back(19);  // COPY, size given, mode 0
  varint(inst, source.size());
  varint(addr, 0);
  inst.push_back(1);  // ADD, size given
  varint(inst, extra.size());
  Bytes body;
  varint(body, target.size());
  body.push_back(0);
  varint(body, extra.size());
  varint(body, inst.size());
  varint(body, addr.size());
  const std::uint32_t sum = adler(target);
  for (int i = 3; i >= 0; --i) body.push_back(static_cast<std::uint8_t>(sum >> (i * 8)));
  body.insert(body.end(), extra.begin(), extra.end());
  body.insert(body.end(), inst.begin(), inst.end());
  body.insert(body.end(), addr.begin(), addr.end());
  Bytes patch{0xD6, 0xC3, 0xC4, 0x00, 0x00, 0x05};
  varint(patch, source.size());
  varint(patch, 0);
  varint(patch, body.size());
  patch.insert(patch.end(), body.begin(), body.end());
  return patch;
}

std::string sha1_text(const Bytes& b) { return bd::sha1_hex(bd::ByteSpan(b.data(), b.size())); }

}  // namespace

TEST(patch_rom_search_knows_dark_dawn_roms_by_their_header) {
  bd_test::TempDir dir;
  put(dir.path() / "eu.nds", fake_rom("BO5P", 1));
  put(dir.path() / "us.nds", fake_rom("BO5E", 2));
  put(dir.path() / "jp.nds", fake_rom("BO5J", 3));
  put(dir.path() / "other.nds", fake_rom("AMCE", 4));
  put(dir.path() / "tiny.nds", Bytes(0x20, 0));
  CHECK(bd::app::dark_dawn_rom_code(dir.path() / "eu.nds") == "BO5P");
  CHECK(bd::app::dark_dawn_rom_code(dir.path() / "us.nds") == "BO5E");
  CHECK(bd::app::dark_dawn_rom_code(dir.path() / "jp.nds").empty());
  CHECK(bd::app::dark_dawn_rom_code(dir.path() / "other.nds").empty());
  CHECK(bd::app::dark_dawn_rom_code(dir.path() / "tiny.nds").empty());
  CHECK(bd::app::dark_dawn_rom_code(dir.path() / "missing.nds").empty());
}

TEST(patch_rom_search_lists_the_known_roms_first_then_the_folders) {
  bd_test::TempDir dir, other;
  put(dir.path() / "b_mod.nds", fake_rom("BO5P", 5));
  put(dir.path() / "a_clean.nds", fake_rom("BO5P", 1));
  put(dir.path() / "notes.txt", fake_rom("BO5P", 1));  // Not a .nds.
  put(dir.path() / "c_other.nds", fake_rom("AMCE", 1));
  put(other.path() / "us.NDS", fake_rom("BO5E", 2));
  const auto list = bd::app::patch_rom_candidates({dir.path() / "b_mod.nds", dir.path() / "gone.nds"},
                                                  {dir.path(), other.path(), dir.path()}, {});
  CHECK(list.size() == 3);
  if (list.size() == 3) {
    CHECK(list[0] == dir.path() / "b_mod.nds");  // Known first, not again from its folder.
    CHECK(list[1] == dir.path() / "a_clean.nds");
    CHECK(list[2] == other.path() / "us.NDS");
  }
  // The ROM already tried is left out.
  const auto without = bd::app::patch_rom_candidates({}, {dir.path()}, dir.path() / "b_mod.nds");
  CHECK(without.size() == 1 && without[0] == dir.path() / "a_clean.nds");
}

TEST(patch_rom_search_finds_the_rom_a_patch_fits_next_to_a_patched_one) {
  // The player's set-up ROM is a mod's; the patch was made from the clean
  // ROM beside it.
  bd_test::TempDir dir;
  const Bytes clean = fake_rom("BO5P", 1), modded = fake_rom("BO5P", 9);
  put(dir.path() / "Dark Dawn.nds", clean);
  put(dir.path() / "SilverDusk_EU.nds", modded);
  const Bytes patch = make_patch(clean, {'m', 'o', 'd'});
  Bytes out;
  std::string error;
  CHECK(!bd::app::apply_vcdiff(modded, patch, out, error));
  const auto candidates = bd::app::patch_rom_candidates({}, {dir.path()}, dir.path() / "SilverDusk_EU.nds");
  const auto found = bd::app::rom_for_vcdiff(candidates, patch, out);
  CHECK(found && *found == dir.path() / "Dark Dawn.nds");
  Bytes wanted = clean;
  wanted.insert(wanted.end(), {'m', 'o', 'd'});
  CHECK(out == wanted);
  // A patch that fits none: nothing.
  const Bytes stranger = make_patch(fake_rom("BO5P", 42), {'x'});
  CHECK(!bd::app::rom_for_vcdiff(candidates, stranger, out));
  CHECK(out.empty());
}

TEST(patch_rom_search_finds_a_rom_by_its_sha1_of_its_release_only) {
  bd_test::TempDir dir;
  const Bytes eu = fake_rom("BO5P", 1), us = fake_rom("BO5E", 2);
  put(dir.path() / "eu.nds", eu);
  put(dir.path() / "us.nds", us);
  put(dir.path() / "mod.nds", fake_rom("BO5P", 3));
  const auto candidates = bd::app::patch_rom_candidates({}, {dir.path()}, {});
  bd::app::RomHashes hashes;
  const auto found = bd::app::rom_with_sha1(candidates, sha1_text(us), "BO5E", hashes);
  CHECK(found && *found == dir.path() / "us.nds");
  CHECK(hashes.reads() == 1);  // The European ROMs are not read: their header says.
  CHECK(!bd::app::rom_with_sha1(candidates, sha1_text(us), "BO5P", hashes));
  // Again: the hashes are kept while the files stay the same.
  const int reads = hashes.reads();
  CHECK(bd::app::rom_with_sha1(candidates, sha1_text(eu), "", hashes) == dir.path() / "eu.nds");
  CHECK(bd::app::rom_with_sha1(candidates, sha1_text(eu), "", hashes) == dir.path() / "eu.nds");
  CHECK(hashes.reads() == reads);  // Both European ROMs were read for the search before.
  CHECK(!bd::app::rom_with_sha1(candidates, "", "", hashes));
}

TEST(patch_rom_search_reads_the_release_a_patch_name_names) {
  CHECK(bd::app::release_named_by("SilverDusk_EU.xdelta") == "EU");
  CHECK(bd::app::release_named_by("Probe Mod (US).xdelta") == "US");
  CHECK(bd::app::release_named_by("probe-mod-us.xdelta") == "US");
  CHECK(bd::app::release_named_by("Venus.xdelta").empty());
  CHECK(bd::app::release_named_by("Campus.xdelta").empty());
  CHECK(bd::app::release_named_by("EU.xdelta").empty());
}

TEST(patch_rom_search_keeps_which_rom_a_mod_was_made_from) {
  bd_test::TempDir dir;
  const fs::path file = bd::app::rom_sources_file(dir.path());
  bd::app::RomSources sources;
  sources = bd::app::with_rom_source(sources, "C:/ROMs/mod.nds", "C:/ROMs/Dark Dawn Rom Leer.nds");
  sources = bd::app::with_rom_source(sources, "C:/ROMs/other.nds", "C:/ROMs/us.nds");
  sources = bd::app::with_rom_source(sources, "C:/ROMs/mod.nds", "C:/ROMs/clean.nds");
  CHECK(sources.size() == 2);
  CHECK(bd::app::write_rom_sources(file, sources));
  const bd::app::RomSources back = bd::app::read_rom_sources(file);
  CHECK(back == sources);
  CHECK(bd::app::source_of(back, "C:/ROMs/mod.nds") == fs::path("C:/ROMs/clean.nds"));
  CHECK(!bd::app::source_of(back, "C:/ROMs/clean.nds"));
  for (int i = 0; i < 100; ++i) sources = bd::app::with_rom_source(sources, std::to_string(i) + ".nds", "s.nds");
  CHECK(sources.size() == bd::app::kMostRomSources);
}
