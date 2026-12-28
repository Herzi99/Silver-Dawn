// The dated backups of the save: names, rotation, restoring, the in-use mark.
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "nds/save_backups.h"
#include "nds/save_keeper.h"
#include "nds/save_memory.h"
#include "temp_dir.h"
#include "test.h"

using bd::nds::BackupTime;
using bd::nds::SaveBackup;

namespace {

void write(const std::filesystem::path& file, const std::string& content) {
  std::filesystem::create_directories(file.parent_path());
  std::ofstream out(file, std::ios::binary | std::ios::trunc);
  out << content;
}

std::string read(const std::filesystem::path& file) {
  std::ifstream in(file, std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

BackupTime at(int minute, int second = 0) { return {2026, 12, 27, 19, minute, second}; }

}  // namespace

TEST(save_backup_names_carry_the_date_and_time) {
  const std::filesystem::path save = std::filesystem::path("saves") / "BO5P-1A2B.sav";
  CHECK(bd::nds::save_backup_name(save, {2026, 1, 2, 3, 4, 5}) == "BO5P-1A2B 2026-01-02 03-04-05.sav");
  CHECK(bd::nds::save_backup_folder(save) == std::filesystem::path("saves") / "backups" / "BO5P-1A2B");
  BackupTime time;
  CHECK(bd::nds::read_backup_time("BO5P-1A2B 2026-01-02 03-04-05.sav", time));
  CHECK((time == BackupTime{2026, 1, 2, 3, 4, 5}));
  CHECK(bd::nds::read_backup_time("BO5E 2026-12-31 23-59-59 (2).sav", time));
  CHECK((time == BackupTime{2026, 12, 31, 23, 59, 59}));
  CHECK(!bd::nds::read_backup_time("BO5E.sav", time));
  CHECK(!bd::nds::read_backup_time("BO5E 2026-13-01 00-00-00.sav", time));
  CHECK(!bd::nds::read_backup_time("BO5E 2026-12-01 00-00-00.sav.new", time));
}

TEST(save_backups_keep_the_newest_ten_and_skip_the_same_twice) {
  bd_test::TempDir dir;
  const std::filesystem::path save = dir.path() / "saves" / "BO5P.sav";
  bool taken = true;
  CHECK(bd::nds::take_save_backup(save, at(0), bd::nds::kSaveBackups, &taken));
  CHECK(!taken);  // No save yet: nothing to keep.
  for (int i = 0; i < 14; ++i) {
    write(save, "save " + std::to_string(i));
    CHECK(bd::nds::take_save_backup(save, at(i), bd::nds::kSaveBackups, &taken));
    CHECK(taken);
  }
  CHECK(bd::nds::take_save_backup(save, at(30), bd::nds::kSaveBackups, &taken));
  CHECK(!taken);  // The same as the newest.
  std::vector<SaveBackup> backups = bd::nds::list_save_backups(save);
  REQUIRE(backups.size() == 10);
  CHECK(backups.front().time == at(13) && read(backups.front().file) == "save 13");
  CHECK(backups.back().time == at(4) && read(backups.back().file) == "save 4");

  // Another game's save keeps its own backups.
  const std::filesystem::path mod = dir.path() / "saves" / "BO5P-77.sav";
  write(mod, "mod");
  CHECK(bd::nds::take_save_backup(mod, at(5)));
  CHECK(bd::nds::list_save_backups(mod).size() == 1);
  CHECK(bd::nds::list_save_backups(save).size() == 10);

  // Two in one second.
  write(save, "save 14");
  CHECK(bd::nds::take_save_backup(save, at(13), bd::nds::kSaveBackups, &taken));
  CHECK(taken);
  backups = bd::nds::list_save_backups(save);
  REQUIRE(backups.size() == 10);
  CHECK(read(backups.front().file) == "save 14");
  CHECK(backups.front().file.filename() == "BO5P 2026-12-27 19-13-00 (2).sav");
}

TEST(save_backup_restore_keeps_the_save_it_replaces) {
  bd_test::TempDir dir;
  const std::filesystem::path save = dir.path() / "saves" / "BO5E.sav";
  for (int i = 0; i < 10; ++i) {
    write(save, "save " + std::to_string(i));
    REQUIRE(bd::nds::take_save_backup(save, at(i)));
  }
  write(save, "now");
  // The oldest is chosen: the backup of the save as it is must not remove it
  // before it is read.
  const SaveBackup oldest = bd::nds::list_save_backups(save).back();
  REQUIRE(read(oldest.file) == "save 0");
  CHECK(bd::nds::restore_save_backup(save, oldest.file, at(40)));
  CHECK(read(save) == "save 0");
  const std::vector<SaveBackup> backups = bd::nds::list_save_backups(save);
  REQUIRE(backups.size() == 10);
  CHECK(read(backups.front().file) == "now");
  CHECK(!std::filesystem::exists(oldest.file));  // Rotated out, but restored.
  // A missing backup changes nothing.
  CHECK(!bd::nds::restore_save_backup(save, dir.path() / "none.sav", at(41)));
  CHECK(read(save) == "save 0");
}

TEST(save_backup_restore_is_refused_while_the_game_runs) {
  bd_test::TempDir dir;
  const std::filesystem::path save = dir.path() / "saves" / "BO5P.sav";
  write(save, "one");
  REQUIRE(bd::nds::take_save_backup(save, at(1)));
  write(save, "two");
  const SaveBackup backup = bd::nds::list_save_backups(save).front();
  CHECK(!bd::nds::save_in_use(save));
  bd::nds::mark_save_in_use(save);
  CHECK(bd::nds::save_in_use(save));
  CHECK(!bd::nds::restore_save_backup(save, backup.file, at(2)));
  CHECK(read(save) == "two");
  // A mark left by a run that ended badly counts no longer once it is old.
  std::filesystem::last_write_time(bd::nds::save_in_use_mark(save),
                                   std::filesystem::file_time_type::clock::now() - std::chrono::minutes(5));
  CHECK(!bd::nds::save_in_use(save));
  bd::nds::unmark_save_in_use(save);
  CHECK(bd::nds::restore_save_backup(save, backup.file, at(3)));
  CHECK(read(save) == "one");
}

TEST(save_keeper_keeps_a_backup_before_each_write) {
  bd_test::TempDir dir;
  const std::filesystem::path path = dir.path() / "saves" / "BO5P.sav";
  {
    bd::nds::SaveMemory save;
    bd::nds::SaveKeeper keeper(save, path);
    REQUIRE(keeper.load());
    CHECK(bd::nds::save_in_use(path));
    std::uint8_t value = 1;
    save.page_write(0, &value, 1);
    CHECK(keeper.flush());
    CHECK(bd::nds::list_save_backups(path).empty());  // There was no save before.
    value = 2;
    save.page_write(0, &value, 1);
    CHECK(keeper.flush());
    const std::vector<SaveBackup> backups = bd::nds::list_save_backups(path);
    REQUIRE(backups.size() == 1);
    CHECK(static_cast<std::uint8_t>(read(backups.front().file)[0]) == 1);
  }
  CHECK(!bd::nds::save_in_use(path));  // The run is over.
}

// A mod that changes only data has a save of its own, <game code>-mod-<id>.sav
// (app::game_save_file_name): its backups are its own too, in a folder of
// their own beside the original's, for the European and the American game.
TEST(save_backups_of_a_mod_are_its_own_in_both_releases) {
  bd_test::TempDir dir;
  for (const std::string code : {"BO5P", "BO5E"}) {
    const std::filesystem::path original = dir.path() / "saves" / (code + ".sav");
    const std::filesystem::path mod = dir.path() / "saves" / (code + "-mod-1a2b3c4d.sav");
    CHECK(bd::nds::save_backup_folder(mod) == dir.path() / "saves" / "backups" / (code + "-mod-1a2b3c4d"));
    write(original, "original");
    write(mod, "mod");
    CHECK(bd::nds::take_save_backup(original, at(1), 10));
    CHECK(bd::nds::take_save_backup(mod, at(2), 10));
    write(mod, "mod, later");
    CHECK(bd::nds::take_save_backup(mod, at(3), 10));
    const std::vector<SaveBackup> mods = bd::nds::list_save_backups(mod);
    const std::vector<SaveBackup> originals = bd::nds::list_save_backups(original);
    CHECK(mods.size() == 2 && originals.size() == 1);
    if (mods.size() == 2) {
      CHECK((mods[0].time == at(3)));
      CHECK(read(mods[0].file) == "mod, later" && read(mods[1].file) == "mod");
    }
    if (originals.size() == 1) CHECK(read(originals[0].file) == "original");
  }
}
