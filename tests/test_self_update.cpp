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

TEST(self_update_puts_a_new_appimage_in_place_under_the_same_name) {
  bd_test::TempDir dir;
  // The player's own name for it, as a shortcut (Steam's) names it.
  const fs::path appimage = dir.path() / "Silver Dawn.AppImage";
  const fs::path downloaded = dir.path() / bd::app::kAppImageWork / "silver-dawn-linux-x86_64.AppImage";
  write(appimage, "old AppImage");
  write(downloaded, "new AppImage");
  std::string error;
  REQUIRE(bd::app::install_appimage(downloaded, appimage, error));
  CHECK(error.empty());
  CHECK(read(appimage) == "new AppImage");
  CHECK(!fs::exists(downloaded));
#if !defined(_WIN32)
  // A program to be started.
  CHECK((fs::status(appimage).permissions() & fs::perms::owner_exec) != fs::perms::none);
  CHECK((fs::status(appimage).permissions() & fs::perms::others_write) == fs::perms::none);
#endif
  // The one before is kept until the new one has started, which removes it
  // and what is left of the download.
  fs::path old = appimage;
  old += ".old";
  CHECK(read(old) == "old AppImage");
  CHECK(bd::app::finish_appimage_update(appimage));
  CHECK(!fs::exists(old) && !fs::exists(dir.path() / bd::app::kAppImageWork));
  CHECK(read(appimage) == "new AppImage");
  CHECK(!bd::app::finish_appimage_update(appimage));
}

TEST(self_update_leaves_the_appimage_as_it_was_when_it_fails) {
  bd_test::TempDir dir;
  const fs::path appimage = dir.path() / "silver-dawn-linux-x86_64.AppImage";
  write(appimage, "this one");
  std::string error;
  // Nothing downloaded.
  CHECK(!bd::app::install_appimage(dir.path() / "missing.AppImage", appimage, error));
  CHECK(!error.empty());
  CHECK(read(appimage) == "this one");
  fs::path old = appimage;
  old += ".old";
  CHECK(!fs::exists(old));
}

TEST(self_update_takes_the_appimage_for_an_appimage) {
  bd::ui::Release release;
  release.assets = {{"silver-dawn-linux-x86_64.tar.gz", "tar", 1, ""},
                    {"silver-dawn-windows-x86_64.zip", "zip", 2, ""},
                    {"silver-dawn-linux-x86_64.AppImage", "appimage", 3, ""}};
  REQUIRE(bd::app::update_asset(release, true) != nullptr);
  CHECK(bd::app::update_asset(release, true)->url == "appimage");
  REQUIRE(bd::app::update_asset(release, false) != nullptr);
  CHECK(bd::app::update_asset(release, false)->url == (bd::app::kPackageSystem == std::string("windows") ? "zip" : "tar"));
  // A release of before the AppImage: none for it (its page is offered),
  // never the archive in its place.
  release.assets.pop_back();
  CHECK(bd::app::update_asset(release, true) == nullptr);
}
