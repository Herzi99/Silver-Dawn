// Backups of the game's save: the last few versions of each save file, each
// with the date and time it was taken, so that a save gone wrong (written
// over by mistake, a bad mod, a run that ended badly) can be taken back.
//
// Each save file (the original game's and every mod's: each has its own,
// app::save_file_name) has a folder of its own beside it:
//   saves/backups/<the save's name without .sav>/<name> 2026-12-27 19-13-33.sav
// The keeper (save_keeper.h) takes one each time it is about to replace the
// file: the save as it was before the game saved again. One that holds the
// same as the newest backup is not taken twice. Only the newest kSaveBackups
// are kept; older ones are removed when a new one is taken.
//
// Restoring one first takes a backup of the save as it is (so a restore can
// itself be undone), then puts the chosen one in the save's place. It is
// only done while no game runs: the keeper would otherwise write its own
// copy of the chip over it. A game that runs marks its save as in use
// (save_in_use), for a second copy of the program.
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "core/result.h"

namespace bd::nds {

// How many backups are kept of each save.
inline constexpr std::size_t kSaveBackups = 10;

// A moment, as a backup's name gives it (local time).
struct BackupTime {
  int year = 0, month = 0, day = 0, hour = 0, minute = 0, second = 0;
  auto operator<=>(const BackupTime&) const = default;
};

// The time now, local.
BackupTime backup_time_now();

struct SaveBackup {
  std::filesystem::path file;
  BackupTime time;
};

// Where the backups of `save` are kept.
std::filesystem::path save_backup_folder(const std::filesystem::path& save);

// The file name of a backup of `save` taken at `time` ("BO5P 2026-12-27
// 19-13-33.sav"), and the time read back from one (false: not a backup's
// name). A second one in the same second gets " (2)" and so on after it.
std::string save_backup_name(const std::filesystem::path& save, const BackupTime& time);
bool read_backup_time(const std::string& file_name, BackupTime& time);

// The backups of `save`, the newest first.
std::vector<SaveBackup> list_save_backups(const std::filesystem::path& save);

// Takes a backup of the file `save` as it is now, unless there is no such
// file or the newest backup already holds the same. Then removes all but the
// newest `keep`. `taken`, if given, is set to whether one was taken.
Status take_save_backup(const std::filesystem::path& save, const BackupTime& time, std::size_t keep = kSaveBackups,
                        bool* taken = nullptr);

// Puts `backup` in the place of `save`, after a backup of `save` as it is.
// The chosen one is read first, so the rotation cannot remove it.
Status restore_save_backup(const std::filesystem::path& save, const std::filesystem::path& backup,
                           const BackupTime& time, std::size_t keep = kSaveBackups);

// A running game's mark on its save: made when the game starts and renewed
// while it runs (mark_save_in_use), removed when it ends. save_in_use is
// true while there is one renewed within the last kInUseSeconds.
inline constexpr int kInUseSeconds = 60;
std::filesystem::path save_in_use_mark(const std::filesystem::path& save);
void mark_save_in_use(const std::filesystem::path& save);
void unmark_save_in_use(const std::filesystem::path& save);
bool save_in_use(const std::filesystem::path& save);

}  // namespace bd::nds
