#include "app/fetch.h"

#include <SDL3/SDL.h>

#include <cstdlib>
#include <fstream>
#include <system_error>

#include "core/log.h"
#include "core/sha256.h"

namespace bd::app {

Fetch::~Fetch() {
  stop();
  remove();
}

namespace {

// The mark of a kept download: the SHA-256 of the archive it was unpacked from.
constexpr const char* kMark = ".silver-dawn-sha256";

std::string read_mark(const std::filesystem::path& folder) {
  std::ifstream in(folder / kMark, std::ios::binary);
  std::string text;
  std::getline(in, text);
  while (!text.empty() && (text.back() == '\r' || text.back() == ' ')) text.pop_back();
  return text;
}

}  // namespace

bool Fetch::start(const Download& download, std::string& error, const std::filesystem::path& tools) {
  download_ = download;
  error_.clear();
  kept_.clear();
  was_kept_ = false;
  std::error_code ec;
  if (!tools.empty() && !download.keep_as.empty()) {
    kept_ = tools / download.keep_as;
    if (read_mark(kept_) == download.sha256 && std::filesystem::is_regular_file(kept_ / download.program, ec)) {
      was_kept_ = true;
      state_ = State::Done;
      log::info("fetch", download.what + ": kept from an earlier build, nothing downloaded: " + utf8(kept_));
      return true;
    }
    // Unpacked beside it under another name first, and renamed when whole:
    // a fetch stopped halfway never leaves a folder that looks kept.
    folder_ = tools / (download.keep_as + ".partial");
    std::filesystem::remove_all(folder_, ec);
    if (!std::filesystem::create_directories(folder_, ec) || ec) {
      error = "cannot make the folder " + utf8(folder_) + (ec ? ": " + ec.message() : std::string());
      folder_.clear();
      kept_.clear();
      return false;
    }
    return start_download(error);
  }
  const std::filesystem::path base = std::filesystem::temp_directory_path(ec);
  if (ec) {
    error = "no temporary folder: " + ec.message();
    return false;
  }
  for (int n = 0;; ++n) {
    folder_ = base / ("silver-dawn-fetch-" + std::to_string(SDL_GetTicksNS()) + "-" + std::to_string(n));
    if (std::filesystem::create_directory(folder_, ec)) break;
    if (n > 100) {
      error = "cannot make a temporary folder in " + utf8(base);
      folder_.clear();
      return false;
    }
  }
  return start_download(error);
}

bool Fetch::start_download(std::string& error) {
  const Download& download = download_;
  file_ = folder_ / "download";
  child_ = std::make_unique<ChildProcess>();
  const std::vector<std::string> args = {system_program("curl"), "--location", "--fail", "--silent", "--show-error",
                                         "--retry", "2", "--output", utf8(file_), download.url};
  log::info("fetch", download.what + ": " + download.url + " into " + utf8(folder_));
  if (!child_->start(args, false, error)) {
    error = "the download could not be started (" + args[0] + "): " + error;
    child_.reset();
    return false;
  }
  state_ = State::Downloading;
  return true;
}

void Fetch::fail(const std::string& why) {
  error_ = why;
  state_ = State::Failed;
  log::warning("fetch", download_.what + ": " + why);
  child_.reset();
}

void Fetch::poll(const std::function<void(std::string_view)>& line) {
  if (child_ == nullptr) return;
  child_->poll(line);
  if (!child_->ended()) return;
  const int code = child_->exit_code();
  child_.reset();
  if (state_ == State::Downloading) {
    if (ChildProcess::kExitCodeKnown && code != 0) {
      fail("the download failed (curl exit status " + std::to_string(code) + ")");
      return;
    }
    const auto sha = sha256_of_file(file_);
    if (!sha) {
      fail("the download failed: nothing was received");
      return;
    }
    if (*sha != download_.sha256) {
      fail("the download is not what was expected (SHA-256 " + *sha + "); try again");
      return;
    }
    line(download_.what + ": downloaded, and its SHA-256 is the one expected");
    child_ = std::make_unique<ChildProcess>();
    const std::vector<std::string> args = {system_program("tar"), "-x", "-f", utf8(file_), "-C", utf8(folder_)};
    std::string error;
    if (!child_->start(args, false, error)) {
      fail("it could not be unpacked (" + args[0] + "): " + error);
      return;
    }
    state_ = State::Unpacking;
    return;
  }
  if (state_ == State::Unpacking) {
    std::error_code ec;
    if ((ChildProcess::kExitCodeKnown && code != 0) || !std::filesystem::is_regular_file(folder_ / download_.program, ec)) {
      fail("it could not be unpacked (tar exit status " + std::to_string(code) + ")");
      return;
    }
    std::filesystem::remove(file_, ec);
    if (!kept_.empty()) {
      if (!keep()) return;
      line(download_.what + ": ready, and kept for the next builds");
      log::info("fetch", download_.what + ": ready: " + utf8(program()));
      state_ = State::Done;
      return;
    }
    line(download_.what + ": ready, for this build only");
    log::info("fetch", download_.what + ": ready: " + utf8(program()));
    state_ = State::Done;
  }
}

bool Fetch::keep() {
  std::error_code ec;
  {
    std::ofstream mark(folder_ / kMark, std::ios::binary | std::ios::trunc);
    mark << download_.sha256 << '\n';
    if (!mark) {
      fail("it could not be kept in " + utf8(folder_));
      return false;
    }
  }
  std::filesystem::remove_all(kept_, ec);
  std::filesystem::rename(folder_, kept_, ec);
  if (ec) {
    fail("it could not be kept in " + utf8(kept_) + ": " + ec.message());
    return false;
  }
  folder_.clear();
  // The versions pinned before are no longer used: the folders of the same
  // name before the version's ("python-").
  const std::string name = utf8(kept_.filename());
  const std::size_t dash = name.find('-');
  if (dash != std::string::npos) {
    const std::string prefix = name.substr(0, dash + 1);
    for (std::filesystem::directory_iterator it(kept_.parent_path(), ec), end; !ec && it != end; it.increment(ec)) {
      std::error_code e;
      const std::string other = utf8(it->path().filename());
      if (other == name || !other.starts_with(prefix) || !it->is_directory(e)) continue;
      std::filesystem::remove_all(it->path(), e);
      log::info("fetch", "an older version removed: " + utf8(it->path()));
    }
  }
  return true;
}

void Fetch::stop() {
  if (child_ != nullptr) {
    child_->kill();
    for (int i = 0; i < 200 && !child_->ended(); ++i) {
      child_->poll([](std::string_view) {});
      SDL_Delay(10);
    }
    child_.reset();
  }
  if (state_ == State::Downloading || state_ == State::Unpacking) {
    state_ = State::Failed;
    error_ = "stopped";
  }
}

void Fetch::remove() {
  if (folder_.empty()) return;
  std::error_code ec;
  // On Windows a file can stay in use for a moment after its program ended.
  for (int i = 0; i < 20; ++i) {
    std::filesystem::remove_all(folder_, ec);
    if (!std::filesystem::exists(folder_, ec)) break;
    SDL_Delay(100);
  }
  if (std::filesystem::exists(folder_, ec)) log::warning("fetch", "could not remove " + utf8(folder_));
  else log::info("fetch", "removed " + utf8(folder_));
  folder_.clear();
}

}  // namespace bd::app
