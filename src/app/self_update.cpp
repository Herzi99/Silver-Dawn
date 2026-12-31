#include "app/self_update.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <fstream>
#include <iterator>
#include <system_error>

#include "app/build_tools.h"
#include "core/log.h"
#include "core/sha256.h"

namespace bd::app {
namespace {

namespace fs = std::filesystem;

constexpr const char* kOldList = "update-old.txt";
constexpr const char* kWork = "update.download";

bool is_program(const fs::path& folder) {
  std::error_code ec;
  for (const char* name : kProgramNames)
    if (fs::is_regular_file(folder / name, ec)) return true;
  return false;
}

// `path` with ".old" after its name, or ".old2" and so on where one is
// there already and cannot be removed (still in use).
fs::path old_name(const fs::path& path) {
  std::error_code ec;
  for (int i = 1; i < 100; ++i) {
    fs::path old = path;
    old += i == 1 ? ".old" : ".old" + std::to_string(i);
    if (!fs::exists(old, ec)) return old;
    fs::remove(old, ec);
    if (!fs::exists(old, ec)) return old;
  }
  return {};
}

std::vector<std::string> read_lines(const fs::path& file) {
  std::vector<std::string> lines;
  std::ifstream in(file, std::ios::binary);
  std::string line;
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (!line.empty()) lines.push_back(line);
  }
  return lines;
}

bool write_lines(const fs::path& file, const std::vector<std::string>& lines) {
  std::error_code ec;
  if (lines.empty()) {
    fs::remove(file, ec);
    return !ec;
  }
  std::ofstream out(file, std::ios::binary | std::ios::trunc);
  for (const std::string& line : lines) out << line << '\n';
  return static_cast<bool>(out);
}

}  // namespace

std::optional<fs::path> package_root(const fs::path& unpacked) {
  if (is_program(unpacked)) return unpacked;
  std::error_code ec;
  for (fs::directory_iterator it(unpacked, ec), end; !ec && it != end; it.increment(ec)) {
    std::error_code ec2;
    if (it->is_directory(ec2) && is_program(it->path())) return it->path();
  }
  return std::nullopt;
}

bool install_package(const fs::path& root, const fs::path& install, fs::path& program, std::string& error) {
  error.clear();
  std::error_code ec;
  // The package's files, by their place in it.
  std::vector<fs::path> files;
  for (fs::recursive_directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec)) {
    std::error_code ec2;
    if (it->is_regular_file(ec2)) files.push_back(fs::relative(it->path(), root, ec2));
  }
  if (ec || files.empty()) {
    error = "the package could not be read" + (ec ? ": " + ec.message() : std::string());
    return false;
  }
  // Only a package with the program under its name of now: one of the time
  // before (bright-dawn) would start an older program beside this one.
  if (std::find(files.begin(), files.end(), fs::path(kProgramNames[0])) == files.end()) {
    error = std::string("the package has no ") + kProgramNames[0] + ": it is older than this program";
    return false;
  }
  // What was done, to be undone if a later step fails: a file put aside
  // (its .old name), a new file put in place.
  struct Step {
    fs::path target, old;
    bool placed = false;
  };
  std::vector<Step> done;
  const auto undo = [&] {
    for (auto it = done.rbegin(); it != done.rend(); ++it) {
      std::error_code e;
      if (it->placed) fs::remove(it->target, e);
      if (!it->old.empty()) fs::rename(it->old, it->target, e);
    }
  };
  const auto put_aside = [&](const fs::path& target, Step& step) {
    std::error_code e;
    if (!fs::exists(target, e)) return true;
    step.old = old_name(target);
    if (step.old.empty()) {
      error = "no name to put " + utf8(target) + " aside under";
      return false;
    }
    fs::rename(target, step.old, e);
    if (e) {
      error = "cannot put " + utf8(target) + " aside: " + e.message();
      step.old.clear();
      return false;
    }
    return true;
  };
  for (const fs::path& rel : files) {
    Step step;
    step.target = install / rel;
    fs::create_directories(step.target.parent_path(), ec);
    if (!put_aside(step.target, step)) {
      undo();
      return false;
    }
    fs::rename(root / rel, step.target, ec);
    if (ec) {
      error = "cannot put " + utf8(step.target) + " in place: " + ec.message();
      done.push_back(step);
      undo();
      return false;
    }
    step.placed = true;
    done.push_back(step);
  }
  // Files of older packages that this one does not have there.
  for (const char* name : kRetiredFiles) {
    if (fs::exists(root / name, ec) || std::find(files.begin(), files.end(), fs::path(name)) != files.end()) continue;
    Step step;
    step.target = install / name;
    if (!fs::is_regular_file(step.target, ec)) continue;
    if (!put_aside(step.target, step)) {
      undo();
      return false;
    }
    done.push_back(step);
  }
  program.clear();
  for (const char* name : kProgramNames) {
    if (fs::is_regular_file(install / name, ec) &&
        std::find(files.begin(), files.end(), fs::path(name)) != files.end()) {
      program = install / name;
      break;
    }
  }
  if (program.empty()) {
    error = "the package has no program";
    undo();
    return false;
  }
  // The .old files, for the new program to remove once it has started.
  std::vector<std::string> list = read_lines(install / kOldList);
  for (const Step& step : done)
    if (!step.old.empty()) list.push_back(utf8(fs::relative(step.old, install, ec)));
  if (!write_lines(install / kOldList, list)) log::warning("update", "the list of old files could not be written");
  return true;
}

std::size_t finish_update(const fs::path& install) {
  std::size_t removed = 0;
  std::error_code ec;
  fs::remove_all(install / kWork, ec);
  const fs::path list_file = install / kOldList;
  if (!fs::exists(list_file, ec)) return 0;
  std::vector<std::string> left;
  for (const std::string& line : read_lines(list_file)) {
    const fs::path rel = from_utf8(line);
    // Only .old files in the program's folder, as install_package lists them.
    const std::string name = utf8(rel.filename());
    if (rel.is_absolute() || line.find("..") != std::string::npos || name.find(".old") == std::string::npos) continue;
    const fs::path file = install / rel;
    if (!fs::exists(file, ec)) continue;
    // On Windows the program before may still be ending for a moment.
    bool gone = false;
    for (int i = 0; i < 20 && !gone; ++i) {
      std::error_code e;
      fs::remove(file, e);
      gone = !fs::exists(file, e);
      if (!gone) SDL_Delay(100);
    }
    if (gone) ++removed;
    else left.push_back(line);
  }
  write_lines(list_file, left);
  if (removed > 0) log::info("update", "removed " + std::to_string(removed) + " files of the version before");
  if (!left.empty()) log::warning("update", std::to_string(left.size()) + " files of the version before are still in use");
  return removed;
}

const ui::ReleaseAsset* update_asset(const ui::Release& release, bool appimage) {
  return appimage ? ui::appimage_for(release) : ui::package_for(release, kPackageSystem);
}

bool install_appimage(const fs::path& downloaded, const fs::path& appimage, std::string& error) {
  error.clear();
  std::error_code ec;
  if (!fs::is_regular_file(downloaded, ec)) {
    error = "the new AppImage is not there";
    return false;
  }
  // A program for everyone to start, only its owner to change (on a drive
  // that keeps no such rights, as one formatted for Windows, the drive's own
  // must let it be started).
  fs::permissions(downloaded,
                  fs::perms::owner_all | fs::perms::group_read | fs::perms::group_exec | fs::perms::others_read |
                      fs::perms::others_exec,
                  fs::perm_options::replace, ec);
  const fs::file_status status = fs::status(downloaded, ec);
  if (ec || (status.permissions() & fs::perms::owner_exec) == fs::perms::none) {
    error = "the new AppImage cannot be made a program here" + (ec ? ": " + ec.message() : std::string());
    return false;
  }
  fs::path old = appimage;
  old += ".old";
  fs::remove(old, ec);
  if (fs::exists(old, ec)) {
    error = "cannot remove " + utf8(old);
    return false;
  }
  fs::rename(appimage, old, ec);
  if (ec) {
    error = "cannot put " + utf8(appimage) + " aside: " + ec.message();
    return false;
  }
  fs::rename(downloaded, appimage, ec);
  if (ec) {
    error = "cannot put the new AppImage in place of " + utf8(appimage) + ": " + ec.message();
    std::error_code back;
    fs::rename(old, appimage, back);
    return false;
  }
  return true;
}

bool finish_appimage_update(const fs::path& appimage) {
  std::error_code ec;
  fs::remove_all(appimage.parent_path() / kAppImageWork, ec);
  fs::path old = appimage;
  old += ".old";
  if (!fs::is_regular_file(old, ec)) return false;
  const bool removed = fs::remove(old, ec);
  if (removed) log::info("update", "removed the AppImage of the version before: " + utf8(old));
  else log::warning("update", "the AppImage of the version before could not be removed: " + utf8(old));
  return removed;
}

SelfUpdate::~SelfUpdate() {
  if (busy()) stop();
}

float SelfUpdate::fraction() const {
  if (state_ != State::Downloading || package_.size == 0 || sums_first_) return 0.0f;
  std::error_code ec;
  const auto size = fs::file_size(file_, ec);
  return ec ? 0.0f : std::min(1.0f, static_cast<float>(size) / static_cast<float>(package_.size));
}

bool SelfUpdate::start(const ui::Release& release, const fs::path& program, const std::optional<fs::path>& appimage) {
  if (busy()) return true;
  error_.clear();
  tag_ = release.tag;
  appimage_ = appimage;
  const ui::ReleaseAsset* package = update_asset(release, appimage.has_value());
  if (package == nullptr || package->url.empty()) {
    fail("the release " + release.tag + (appimage ? " has no AppImage" : " has no package for this system"));
    return false;
  }
  if (program.empty() && !appimage) {
    fail("this program's folder is not known");
    return false;
  }
  package_ = *package;
  // An AppImage's program is in its read-only image: the AppImage itself is
  // replaced, from its own folder.
  install_ = appimage ? appimage->parent_path() : program.parent_path();
  work_ = install_ / (appimage ? kAppImageWork : kWork);
  file_ = work_ / package_.name;
  sums_file_ = work_ / "SHA256SUMS.txt";
  unpacked_ = work_ / "unpacked";
  sha256_ = package_.sha256;
  const ui::ReleaseAsset* sums = ui::asset_named(release, "SHA256SUMS.txt");
  sums_first_ = sha256_.empty() && sums != nullptr && !sums->url.empty();
  sums_url_ = sums_first_ ? sums->url : std::string();
  std::error_code ec;
  fs::remove_all(work_, ec);
  fs::create_directories(work_, ec);
  if (!fs::is_directory(work_, ec)) {
    fail("cannot make " + utf8(work_) + (appimage ? ": the AppImage's folder" : ": the program's folder") +
         " cannot be written; download the new version from its page instead");
    return false;
  }
  log::info("update", "updating to " + tag_ + ": " + package_.url);
  state_ = State::Downloading;
  download(sums_first_ ? sums_url_ : package_.url, sums_first_ ? sums_file_ : file_);
  return state_ != State::Failed;
}

void SelfUpdate::download(const std::string& url, const fs::path& file) {
  child_ = std::make_unique<ChildProcess>();
  const std::vector<std::string> args = {system_program("curl"), "--location", "--fail", "--silent", "--show-error",
                                         "--retry", "2", "--output", utf8(file), url};
  std::string error;
  if (!child_->start(args, false, error)) fail("the download could not be started (" + args[0] + "): " + error);
}

void SelfUpdate::fail(const std::string& why) {
  error_ = why;
  state_ = State::Failed;
  log::warning("update", "the update: " + why);
  child_.reset();
  clean_up();
}

void SelfUpdate::clean_up() {
  if (work_.empty()) return;
  std::error_code ec;
  for (int i = 0; i < 20; ++i) {
    fs::remove_all(work_, ec);
    if (!fs::exists(work_, ec)) break;
    SDL_Delay(50);
  }
}

void SelfUpdate::stop() {
  if (child_ != nullptr) {
    child_->kill();
    for (int i = 0; i < 200 && !child_->ended(); ++i) {
      child_->poll([](std::string_view) {});
      SDL_Delay(10);
    }
    child_.reset();
  }
  if (busy()) {
    state_ = State::Failed;
    error_ = "stopped";
    log::info("update", "the update was stopped");
  }
  clean_up();
}

void SelfUpdate::poll() {
  if (child_ == nullptr) return;
  std::string printed;
  child_->poll([&](std::string_view line) {
    log::info("update", std::string(line));
    if (printed.empty()) printed = std::string(line);
  });
  if (!child_->ended()) return;
  const int code = child_->exit_code();
  child_.reset();
  if (ChildProcess::kExitCodeKnown && code != 0) {
    fail(std::string(state_ == State::Unpacking ? "it could not be unpacked" : "the download failed") + " (exit status " +
         std::to_string(code) + (printed.empty() ? "" : ": " + printed) + ")");
    return;
  }
  if (state_ == State::Downloading) {
    downloaded();
    return;
  }
  if (state_ == State::Unpacking) {
    if (!package_root(unpacked_)) {
      fail("the package holds no program");
      return;
    }
    log::info("update", tag_ + " is downloaded, checked and unpacked");
    state_ = State::Ready;
  }
}

void SelfUpdate::downloaded() {
  std::error_code ec;
  if (sums_first_) {
    // The list of checksums: the package's, then the package itself.
    sums_first_ = false;
    std::ifstream in(sums_file_, std::ios::binary);
    const std::string sums((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    const std::optional<std::string> listed = ui::sha256_listed(sums, package_.name);
    if (!listed) {
      fail("the release's list of checksums does not list " + package_.name);
      return;
    }
    sha256_ = *listed;
    download(package_.url, file_);
    return;
  }
  const auto size = fs::file_size(file_, ec);
  if (ec || size == 0 || (package_.size != 0 && size != package_.size)) {
    fail("the download is incomplete (" + std::to_string(ec ? 0 : size) + " of " + std::to_string(package_.size) +
         " bytes); try again");
    return;
  }
  if (!sha256_.empty()) {
    const std::optional<std::string> sha = sha256_of_file(file_);
    if (!sha || *sha != sha256_) {
      fail("the download is not what the release published (SHA-256 " + sha.value_or("?") + "); try again");
      return;
    }
  } else {
    log::warning("update", "the release gives no checksum of its package: only its size is checked");
  }
  if (appimage_) {
    // An AppImage is put in place as it is: nothing to unpack.
    log::info("update", tag_ + " is downloaded and checked: " + package_.name);
    state_ = State::Ready;
    return;
  }
  fs::create_directories(unpacked_, ec);
  // tar reads both packages: the ZIP archive on Windows (its own tar,
  // bsdtar), the gzipped tar elsewhere; neither writes outside the folder.
  const std::vector<std::string> args = {system_program("tar"), "-x", "-f", utf8(file_), "-C", utf8(unpacked_)};
  child_ = std::make_unique<ChildProcess>();
  std::string error;
  if (!child_->start(args, false, error)) {
    fail("it could not be unpacked (" + args[0] + "): " + error);
    return;
  }
  state_ = State::Unpacking;
}

bool SelfUpdate::install_and_start() {
  if (state_ != State::Ready) return false;
  if (appimage_) {
    std::string error;
    if (!install_appimage(file_, *appimage_, error)) {
      fail(error);
      return false;
    }
    log::info("update", "Silver Dawn " + tag_ + " is in place: starting " + utf8(*appimage_));
    if (!start_detached({utf8(*appimage_)}, error)) {
      fail("the new version is in place, but could not be started: " + error + "; start it yourself");
      return false;
    }
    clean_up();
    return true;
  }
  const std::optional<fs::path> root = package_root(unpacked_);
  fs::path program;
  std::string error;
  if (!root || !install_package(*root, install_, program, error)) {
    fail(root ? error : "the package holds no program");
    return false;
  }
  log::info("update", "Silver Dawn " + tag_ + " is in place: starting " + utf8(program));
  if (!start_detached({utf8(program)}, error)) {
    fail("the new version is in place, but could not be started: " + error + "; start it yourself");
    return false;
  }
  clean_up();
  return true;
}

}  // namespace bd::app
