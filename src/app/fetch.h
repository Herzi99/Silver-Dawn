// Fetching what a build needs but the computer lacks (Python, on Windows):
// downloaded into a temporary folder of its own, its SHA-256 checked, and
// unpacked there, while the launcher goes on drawing. The folder is removed
// with the Fetch, or by remove().
//
// Or kept (start with a tools folder, "tools" in the user data folder):
// unpacked once into <tools>/<download.folder>/ (python-3.13.16) with a mark
// holding the archive's SHA-256, and used again without a download while the
// mark is that of the pinned archive; when one is unpacked there, the folders
// of the other versions (python-*) are removed. Only a half-unpacked one goes
// with the Fetch.
//
// The system's own programs do the work: curl to download and tar to
// unpack, both part of Windows 10 (from 1803) and 11, taken from System32
// so that no other program of the same name is used.
#pragma once

#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <string_view>

#include "app/build_tools.h"
#include "app/child_process.h"

namespace bd::app {

class Fetch {
 public:
  enum class State { Idle, Downloading, Unpacking, Done, Failed };

  Fetch() = default;
  Fetch(const Fetch&) = delete;
  Fetch& operator=(const Fetch&) = delete;
  ~Fetch();

  // Starts fetching into a new temporary folder; with `tools`, into that
  // folder to be kept, or, when it is kept there already, nothing to fetch
  // (Done at once).
  bool start(const Download& download, std::string& error, const std::filesystem::path& tools = {});
  // Moves it on; what the programs print goes to `line`.
  void poll(const std::function<void(std::string_view)>& line);
  // Ends it where it is: the state becomes Failed.
  void stop();
  // Removes the folder and what is in it.
  void remove();

  State state() const { return state_; }
  const std::string& error() const { return error_; }
  // The program fetched, once Done.
  std::filesystem::path program() const { return (kept_.empty() ? folder_ : kept_) / download_.program; }
  // Whether it was there already, kept from an earlier build: nothing was downloaded.
  bool was_kept() const { return was_kept_; }
  const std::filesystem::path& folder() const { return folder_; }

 private:
  void fail(const std::string& why);
  bool start_download(std::string& error);
  // Moves what was unpacked to where it is kept, with its mark.
  bool keep();

  Download download_;
  std::filesystem::path folder_;
  std::filesystem::path file_;
  std::filesystem::path kept_;  // Where it is kept, when it is.
  bool was_kept_ = false;
  std::unique_ptr<ChildProcess> child_;
  State state_ = State::Idle;
  std::string error_;
};

}  // namespace bd::app
