#include "nds/save_backups.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <iterator>
#include <system_error>

namespace bd::nds {
namespace fs = std::filesystem;
namespace {

std::string text(const fs::path& path) {
  const std::u8string u8 = path.u8string();
  return std::string(u8.begin(), u8.end());
}

fs::path from_text(const std::string& name) { return fs::path(std::u8string(name.begin(), name.end())); }

std::string stem_of(const fs::path& save) { return text(save.stem()); }

bool read_file(const fs::path& file, std::vector<char>& bytes) {
  std::ifstream in(file, std::ios::binary);
  if (!in) return false;
  bytes.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  return !in.bad();
}

// `bytes` to `to` by way of a new file that then takes its place, so a
// failure on the way leaves the old one whole.
Status write_file(const fs::path& to, const std::vector<char>& bytes) {
  std::error_code ec;
  fs::create_directories(to.parent_path(), ec);
  fs::path temporary = to;
  temporary += ".new";
  {
    std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    out.flush();
    if (!out) {
      out.close();
      fs::remove(temporary, ec);
      return Error{ErrorCode::Io, "cannot write " + text(temporary)};
    }
  }
  fs::rename(temporary, to, ec);
  if (ec) {
    const std::string why = ec.message();
    fs::remove(temporary, ec);
    return Error{ErrorCode::Io, "cannot replace " + text(to) + ": " + why};
  }
  return {};
}

bool digits(const std::string& s, std::size_t at, std::size_t n, int& value) {
  if (at + n > s.size()) return false;
  value = 0;
  for (std::size_t i = at; i < at + n; ++i) {
    if (s[i] < '0' || s[i] > '9') return false;
    value = value * 10 + (s[i] - '0');
  }
  return true;
}

}  // namespace

BackupTime backup_time_now() {
  const std::time_t now = std::time(nullptr);
  std::tm local{};
#ifdef _WIN32
  localtime_s(&local, &now);
#else
  localtime_r(&now, &local);
#endif
  return {local.tm_year + 1900, local.tm_mon + 1, local.tm_mday, local.tm_hour, local.tm_min, local.tm_sec};
}

fs::path save_backup_folder(const fs::path& save) { return save.parent_path() / "backups" / save.stem(); }

std::string save_backup_name(const fs::path& save, const BackupTime& t) {
  char when[32];
  std::snprintf(when, sizeof when, "%04d-%02d-%02d %02d-%02d-%02d", t.year, t.month, t.day, t.hour, t.minute, t.second);
  return stem_of(save) + " " + when + ".sav";
}

bool read_backup_time(const std::string& name, BackupTime& t) {
  // "<stem> YYYY-MM-DD HH-MM-SS.sav", or with " (n)" before ".sav".
  if (!name.ends_with(".sav")) return false;
  std::string base = name.substr(0, name.size() - 4);
  if (base.ends_with(")")) {
    const std::size_t open = base.rfind(" (");
    if (open == std::string::npos) return false;
    base.resize(open);
  }
  constexpr std::size_t kLength = 19;  // "YYYY-MM-DD HH-MM-SS"
  if (base.size() < kLength + 1 || base[base.size() - kLength - 1] != ' ') return false;
  const std::string s = base.substr(base.size() - kLength);
  if (s[4] != '-' || s[7] != '-' || s[10] != ' ' || s[13] != '-' || s[16] != '-') return false;
  BackupTime r;
  if (!digits(s, 0, 4, r.year) || !digits(s, 5, 2, r.month) || !digits(s, 8, 2, r.day) || !digits(s, 11, 2, r.hour) ||
      !digits(s, 14, 2, r.minute) || !digits(s, 17, 2, r.second))
    return false;
  if (r.month < 1 || r.month > 12 || r.day < 1 || r.day > 31 || r.hour > 23 || r.minute > 59 || r.second > 60) return false;
  t = r;
  return true;
}

std::vector<SaveBackup> list_save_backups(const fs::path& save) {
  std::vector<SaveBackup> found;
  std::error_code ec;
  const std::string prefix = stem_of(save) + " ";
  for (fs::directory_iterator it(save_backup_folder(save), ec), end; !ec && it != end; it.increment(ec)) {
    std::error_code e;
    if (!it->is_regular_file(e)) continue;
    const std::string name = text(it->path().filename());
    BackupTime time;
    if (!name.starts_with(prefix) || !read_backup_time(name, time)) continue;
    found.push_back({it->path(), time});
  }
  // The newest first; within one second, the later name (" (2)") first.
  std::sort(found.begin(), found.end(), [](const SaveBackup& a, const SaveBackup& b) {
    if (a.time != b.time) return a.time > b.time;
    const std::string an = text(a.file.filename()), bn = text(b.file.filename());
    if (an.size() != bn.size()) return an.size() > bn.size();
    return an > bn;
  });
  return found;
}

Status take_save_backup(const fs::path& save, const BackupTime& time, std::size_t keep, bool* taken) {
  if (taken != nullptr) *taken = false;
  std::error_code ec;
  if (!fs::is_regular_file(save, ec)) return {};
  std::vector<char> bytes;
  if (!read_file(save, bytes)) return Error{ErrorCode::Io, "cannot read the save file " + text(save) + " for a backup"};
  std::vector<SaveBackup> backups = list_save_backups(save);
  bool same = false;
  if (!backups.empty()) {
    std::vector<char> newest;
    same = read_file(backups.front().file, newest) && newest == bytes;
  }
  if (!same) {
    const fs::path folder = save_backup_folder(save);
    const std::string first = save_backup_name(save, time);
    std::string name = first;
    for (int n = 2; fs::exists(folder / from_text(name), ec); ++n)
      name = first.substr(0, first.size() - 4) + " (" + std::to_string(n) + ").sav";
    if (Status status = write_file(folder / from_text(name), bytes); !status) return status;
    if (taken != nullptr) *taken = true;
    backups = list_save_backups(save);
  }
  for (std::size_t i = keep; i < backups.size(); ++i) fs::remove(backups[i].file, ec);
  return {};
}

Status restore_save_backup(const fs::path& save, const fs::path& backup, const BackupTime& time, std::size_t keep) {
  std::vector<char> bytes;
  if (!read_file(backup, bytes) || bytes.empty())
    return Error{ErrorCode::Io, "cannot read the backup " + text(backup)};
  if (save_in_use(save)) return Error{ErrorCode::Io, "the game is running with this save"};
  if (Status status = take_save_backup(save, time, keep); !status) return status;
  return write_file(save, bytes);
}

fs::path save_in_use_mark(const fs::path& save) {
  fs::path mark = save;
  mark += ".in-use";
  return mark;
}

void mark_save_in_use(const fs::path& save) {
  const fs::path mark = save_in_use_mark(save);
  std::error_code ec;
  fs::create_directories(mark.parent_path(), ec);
  if (!fs::exists(mark, ec)) {
    std::ofstream out(mark, std::ios::binary);
    out << "The game is running with this save.\n";
  }
  fs::last_write_time(mark, fs::file_time_type::clock::now(), ec);
}

void unmark_save_in_use(const fs::path& save) {
  std::error_code ec;
  fs::remove(save_in_use_mark(save), ec);
}

bool save_in_use(const fs::path& save) {
  std::error_code ec;
  const fs::file_time_type when = fs::last_write_time(save_in_use_mark(save), ec);
  if (ec) return false;
  const auto age = fs::file_time_type::clock::now() - when;
  return age < std::chrono::seconds(kInUseSeconds) && age > -std::chrono::seconds(kInUseSeconds);
}

}  // namespace bd::nds
