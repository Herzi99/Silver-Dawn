// Updating in place, in a folder of made-up files: the package's files put
// in the program's place, the old ones put aside and removed by the new
// program, and everything as it was when a step fails.
#include <filesystem>
#include <fstream>
#include <string>

#include "app/self_update.h"
#include "temp_dir.h"
#include "test.h"

namespace {

namespace fs = std::filesystem;

void write(const fs::path& p, const std::string& text) {
  fs::create_directories(p.parent_path());
  std::ofstream(p, std::ios::binary) << text;
}

std::string read(const fs::path& p) {
  std::ifstream in(p, std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

const std::string kProgram = bd::app::kProgramNames[0];  // silver-dawn(.exe)
const std::string kOldProgram = bd::app::kProgramNames[1];  // bright-dawn(.exe)

}  // namespace

TEST(self_update_finds_the_program_in_the_package) {
  bd_test::TempDir dir;
  CHECK(!bd::app::package_root(dir.path()));
  write(dir.path() / "Silver Dawn" / kProgram, "new");
  REQUIRE(bd::app::package_root(dir.path()).has_value());
  CHECK(*bd::app::package_root(dir.path()) == dir.path() / "Silver Dawn");
  bd_test::TempDir flat;
  write(flat.path() / kOldProgram, "old package");
  CHECK(bd::app::package_root(flat.path()) == flat.path());
}

TEST(self_update_puts_the_new_files_in_place_and_the_old_aside) {
  bd_test::TempDir dir;
  const fs::path install = dir.path() / "install", package = dir.path() / "update.download" / "Silver Dawn";
  // An install of before: the old name, Silver Dusk beside it, a licence,
  // and the player's own file, which no package has.
  write(install / kOldProgram, "old program");
  write(install / "SilverDusk.exe", "old mod kit");
  write(install / "licenses" / "SDL3.txt", "old licence");
  write(install / "notes.txt", "mine");
  write(package / kProgram, "new program");
  write(package / "Silver Dusk" / "SilverDusk.exe", "new mod kit");
  write(package / "licenses" / "SDL3.txt", "new licence");
  write(package / "README.txt", "readme");
  fs::path program;
  std::string error;
  REQUIRE(bd::app::install_package(package, install, program, error));
  CHECK(error.empty());
  CHECK(program == install / kProgram);
  CHECK(read(install / kProgram) == "new program");
  CHECK(read(install / "Silver Dusk" / "SilverDusk.exe") == "new mod kit");
  CHECK(read(install / "licenses" / "SDL3.txt") == "new licence");
  CHECK(read(install / "notes.txt") == "mine");
  // The replaced and the retired files are there until the new program has
  // started: one program is left after it.
  CHECK(!fs::exists(install / kOldProgram) && read(install / (kOldProgram + ".old")) == "old program");
  CHECK(!fs::exists(install / "SilverDusk.exe") && fs::exists(install / "SilverDusk.exe.old"));
  CHECK(read(install / "licenses" / "SDL3.txt.old") == "old licence");
  CHECK(bd::app::finish_update(install) == 3);
  CHECK(!fs::exists(install / (kOldProgram + ".old")) && !fs::exists(install / "SilverDusk.exe.old") &&
        !fs::exists(install / "licenses" / "SDL3.txt.old"));
  CHECK(!fs::exists(install / "update-old.txt"));
  CHECK(read(install / kProgram) == "new program" && read(install / "notes.txt") == "mine");
  // Nothing more to do the next time.
  CHECK(bd::app::finish_update(install) == 0);
}

TEST(self_update_updates_the_same_name_again) {
  bd_test::TempDir dir;
  const fs::path install = dir.path() / "install", package = dir.path() / "p";
  write(install / kProgram, "1");
  write(install / (kProgram + ".old"), "left from an update before");
  write(package / kProgram, "2");
  fs::path program;
  std::string error;
  REQUIRE(bd::app::install_package(package, install, program, error));
  CHECK(read(install / kProgram) == "2" && read(install / (kProgram + ".old")) == "1");
  CHECK(bd::app::finish_update(install) == 1);
  CHECK(!fs::exists(install / (kProgram + ".old")));
}

TEST(self_update_puts_everything_back_when_it_fails) {
  bd_test::TempDir dir;
  const fs::path install = dir.path() / "install", package = dir.path() / "p";
  write(install / kProgram, "old");
  write(install / "licenses" / "a.txt", "old a");
  // A package without a program is not put in place.
  write(package / "licenses" / "a.txt", "new a");
  fs::path program;
  std::string error;
  CHECK(!bd::app::install_package(package, install, program, error));
  CHECK(!error.empty());
  CHECK(read(install / kProgram) == "old" && read(install / "licenses" / "a.txt") == "old a");
  CHECK(!fs::exists(install / "licenses" / "a.txt.old"));
  // Only .old files listed are removed, never others.
  write(install / "update-old.txt", "../outside.old\n" + kProgram + "\nlicenses/a.txt\n");
  bd::app::finish_update(install);
  CHECK(read(install / kProgram) == "old" && read(install / "licenses" / "a.txt") == "old a");
}

TEST(self_update_refuses_a_package_of_before_the_rename) {
  bd_test::TempDir dir;
  const fs::path install = dir.path() / "install", package = dir.path() / "p";
  write(install / kProgram, "this one");
  write(install / "Silver Dusk" / "SilverDusk.exe", "the mod kit of now");
  // An older release's package: the old program's name, an older mod kit.
  write(package / kOldProgram, "older program");
  write(package / "SilverDusk.exe", "older mod kit");
  fs::path program;
  std::string error;
  CHECK(!bd::app::install_package(package, install, program, error));
  CHECK(!error.empty());
  CHECK(read(install / kProgram) == "this one" && read(install / "Silver Dusk" / "SilverDusk.exe") == "the mod kit of now");
  CHECK(!fs::exists(install / kOldProgram) && !fs::exists(install / "SilverDusk.exe"));
  CHECK(!fs::exists(install / "update-old.txt"));
}
