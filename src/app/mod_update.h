// The update check of installed mods (ui/mod_package.h), and the download
// of a newer version's patch, as the launcher's own update check and update
// work (app/update_check.h, app/self_update.h): the system's curl, while
// the launcher goes on drawing. The check asks each installed mod's source
// for its newest manifest (GitHub's API for the newest release of a
// repository, then its .sdmod.json asset; or the manifest's own address);
// nothing is downloaded but those answers. A patch is downloaded only when
// the player clicks, over https only, and checked before it is used.
#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "app/child_process.h"
#include "ui/mod_package.h"

namespace bd::app {

class ModUpdateCheck {
 public:
  enum class State { Idle, Checking, Done };

  ModUpdateCheck() = default;
  ModUpdateCheck(const ModUpdateCheck&) = delete;
  ModUpdateCheck& operator=(const ModUpdateCheck&) = delete;

  // Starts asking about the mods that have an update source; a check under
  // way goes on. `local` (tests only): http on this computer is allowed.
  void start(const std::vector<ui::InstalledMod>& mods, bool local = false);
  void poll();

  State state() const { return state_; }
  // Once Done: the mods with a newer version.
  const std::vector<ui::ModUpdateFound>& found() const { return found_; }
  // How many mods were asked about, and why those that failed did.
  std::size_t asked() const { return asked_; }
  const std::vector<std::string>& problems() const { return problems_; }
  // The update found for a mod, if any.
  const ui::ModUpdateFound* found_for(const std::string& id, const std::string& release) const;
  // Takes a mod out of what was found (once it is updated).
  void forget(const std::string& id, const std::string& release);

 private:
  void next();
  bool ask(const std::string& url, bool github_api);
  void answered(bool ok);

  std::vector<ui::InstalledMod> queue_;
  std::size_t at_ = 0;
  // For the mod being asked about: the step (0 the API or the manifest, 1 the
  // manifest of the GitHub release), the release, the manifest's address.
  int step_ = 0;
  ui::Release release_;
  bool has_release_ = false;
  std::string manifest_url_;
  bool local_ = false;
  std::unique_ptr<ChildProcess> child_;
  std::string answer_;
  State state_ = State::Idle;
  std::vector<ui::ModUpdateFound> found_;
  std::vector<std::string> problems_;
  std::size_t asked_ = 0;
};

// One file downloaded into `file` (curl, https only unless `local`).
class ModDownload {
 public:
  enum class State { Idle, Downloading, Done, Failed };

  ModDownload() = default;
  ModDownload(const ModDownload&) = delete;
  ModDownload& operator=(const ModDownload&) = delete;
  ~ModDownload();

  bool start(const std::string& url, const std::filesystem::path& file, bool local = false);
  void poll();
  void stop();
  State state() const { return state_; }
  bool busy() const { return state_ == State::Downloading; }
  const std::string& error() const { return error_; }
  const std::filesystem::path& file() const { return file_; }

 private:
  std::unique_ptr<ChildProcess> child_;
  std::filesystem::path file_;
  State state_ = State::Idle;
  std::string error_, printed_;
};

// curl's arguments for a download: --fail, at most `seconds`, and only
// https (and, with `local`, http) even after a redirection.
std::vector<std::string> curl_arguments(const std::string& url, bool local, const char* seconds);

}  // namespace bd::app
