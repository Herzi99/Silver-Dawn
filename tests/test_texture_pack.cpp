// Texture packs (app/texture_pack.h): pictures found by their names, read
// when first asked for, used only at whole times the texture's size.
#include <filesystem>
#include <vector>

#include "app/texture_pack.h"
#include "gfx/png_file.h"
#include "test.h"
#include "temp_dir.h"

using bd::app::TexturePack;

TEST(texture_pack_finds_a_picture_by_the_texture_it_replaces) {
  bd_test::TempDir dir;
  const std::vector<std::uint32_t> big(16 * 8, 0xFF0000FFu);  // 4 times 4 by 2.
  const std::uint64_t hash = 0x0123456789ABCDEFull;
  std::filesystem::create_directories(dir.path() / "pack");
  REQUIRE(bd::gfx::write_png(dir.path() / "pack" / TexturePack::file_name(hash, 4, 2), 16, 8, big.data()).ok());
  // Wrong sizes, and a name that is not one.
  REQUIRE(bd::gfx::write_png(dir.path() / TexturePack::file_name(hash + 1, 4, 2), 12, 6, big.data()).ok());
  REQUIRE(bd::gfx::write_png(dir.path() / "notes.png", 16, 8, big.data()).ok());
  TexturePack pack;
  pack.scan(dir.path());
  CHECK(pack.size() == 2);
  const auto found = pack.find(hash, 4, 2);
  CHECK(found.scale == 4 && found.pixels != nullptr && found.pixels->size() == 16 * 8);
  CHECK(found.pixels != nullptr && (*found.pixels)[0] == 0xFF0000FFu);
  CHECK(pack.find(hash, 8, 2).pixels == nullptr);      // Another texture's size.
  CHECK(pack.find(hash + 1, 4, 2).pixels == nullptr);  // 3 times: not used.
  CHECK(pack.find(7, 4, 2).pixels == nullptr);
}
