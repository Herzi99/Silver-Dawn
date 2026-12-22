// Updating Silver Dawn in place: the newest release's package for this
// system, downloaded from GitHub, checked, unpacked next to the program and
// put in the program's place; then the new program is started and this one
// ends. Saves, settings and the game set up are in the user data folder and
// are not touched.
//
// A running program cannot be overwritten on Windows, but it can be renamed:
// each file the package replaces is renamed to "<name>.old" first, and the
// new one moved in (both in the program's folder, so nothing is copied).
// What goes wrong on the way puts the files of before back. The .old files
// are listed in update-old.txt; the new program, once it has started,
// removes them (finish_update), so that the old program is there until the
// new one has run. Files of older packages that the new one has elsewhere
// or not at all (bright-dawn.exe, Silver Dusk beside the program) are put
// aside the same way, so that one program is left.
//
//   update.download/          in the program's folder, while it goes on
//     <package>               the archive, as downloaded
//     unpacked/               what is in it
#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "app/child_process.h"
#include "ui/update_check.h"

namespace bd::app {

// The program's file name in a package: silver-dawn(.exe), or before it was
// called so, bright-dawn(.exe).
inline constexpr const char* kProgramNames[] = {
#if defined(_WIN32)
    "silver-dawn.exe", "bright-dawn.exe"
#else
    "silver-dawn", "bright-dawn"
#endif
};
// The system's name in the packages' names.
inline constexpr const char* kPackageSystem =
#if defined(_WIN32)
    "windows";
#else
    "linux";
#endif

// Files of older packages that the new one may no longer have where they
// were: put aside when it does not.
inline constexpr const char* kRetiredFiles[] = {"bright-dawn.exe", "bright-dawn", "SilverDusk.exe",
                                                "SilverDusk_Baukasten.html", "silverdusk", "licenses/xBR.txt"};

// The folder of an unpacked package that holds the program (the package's
// own folder, or the one unpacked into); nothing if there is none within
// two levels.
std::optional<std::filesystem::path> package_root(const std::filesystem::path& unpacked);

// The package's files at `root` put in the place of those in `install`
// (moved, each replaced one renamed to .old), and the retired files put
// aside. A package without the program under its name of now
// (kProgramNames[0]) is refused, nothing touched. On success `program` is the new program; on failure, the files are
// as they were and `error` says why.
bool install_package(const std::filesystem::path& root, const std::filesystem::path& install,
                     std::filesystem::path& program, std::string& error);

// After an update, in the new program: the .old files of update-old.txt
// removed (those that cannot be yet stay listed, for the next start), and
// what is left of a download. Returns how many were removed.
std::size_t finish_update(const std::filesystem::path& install);

// The download, check and unpacking of a release's package, while the
// launcher goes on drawing (curl and tar, as the music pack is downloaded).
class SelfUpdate {
 public:
  enum class State { Idle, Downloading, Unpacking, Ready, Failed };

  SelfUpdate() = default;
  SelfUpdate(const SelfUpdate&) = delete;
  SelfUpdate& operator=(const SelfUpdate&) = delete;
  ~SelfUpdate();

  // Starts with the package of `release` for this system, into the folder
  // of `program` (this program). False, with error(), if it cannot.
  bool start(const ui::Release& release, const std::filesystem::path& program);
  void poll();
  // Ends it, and removes what was downloaded.
  void stop();
  // Once Ready: puts the new files in place and starts the new program. The
  // launcher then ends this one. False, with error(), if it could not.
  bool install_and_start();

  State state() const { return state_; }
  bool busy() const { return state_ == State::Downloading || state_ == State::Unpacking; }
  const std::string& error() const { return error_; }
  const std::string& tag() const { return tag_; }
  // How far the download is, 0 to 1 (0 while the size is not known).
  float fraction() const;

 private:
  void fail(const std::string& why);
  void download(const std::string& url, const std::filesystem::path& file);
  void downloaded();
  void clean_up();

  std::unique_ptr<ChildProcess> child_;
  State state_ = State::Idle;
  std::string error_, tag_;
  std::filesystem::path install_, work_, file_, sums_file_, unpacked_;
  ui::ReleaseAsset package_;
  std::string sha256_;
  // The list of checksums is downloaded first, when the release has one
  // and GitHub gives no digest of the package.
  bool sums_first_ = false;
  std::string sums_url_;
};

}  // namespace bd::app
