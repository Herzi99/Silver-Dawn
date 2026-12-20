#include "app/update_check.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/log.h"
#include "core/version.h"

namespace bd::app {
namespace {

// Long enough for a slow connection; the list is some tens of kilobytes.
constexpr const char* kTimeoutSeconds = "20";

}  // namespace

void UpdateCheck::start() {
  if (state_ == State::Checking) return;
  error_.clear();
  result_ = {};
  comparing_ = false;
  if (!ask(std::string(ui::kReleasesApi))) return;
  log::info("update", "asking GitHub for the releases");
  state_ = State::Checking;
}

bool UpdateCheck::ask(const std::string& url) {
  answer_.clear();
  child_ = std::make_unique<ChildProcess>();
  // GitHub's API asks for a User-Agent; this one names the program only.
  const std::vector<std::string> args = {system_program("curl"),
                                         "--location",
                                         "--fail",
                                         "--silent",
                                         "--max-time",
                                         kTimeoutSeconds,
                                         "--header",
                                         "Accept: application/vnd.github+json",
                                         "--user-agent",
                                         "Silver-Dawn-launcher",
                                         url};
  std::string error;
  if (!child_->start(args, false, error)) {
    child_.reset();
    fail("curl could not be started (" + args[0] + "): " + error);
    return false;
  }
  return true;
}

void UpdateCheck::fail(const std::string& why) {
  error_ = why;
  state_ = State::Failed;
  log::warning("update", "the check for a newer version failed: " + why);
}

void UpdateCheck::poll() {
  if (child_ == nullptr) return;
  child_->poll([this](std::string_view line) {
    answer_.append(line);
    answer_ += '\n';
  });
  if (!child_->ended()) return;
  const int code = child_->exit_code();
  child_.reset();
  const bool answered = !ChildProcess::kExitCodeKnown || code == 0;
  if (comparing_) {
    compared(answered);
    return;
  }
  if (!answered) {
    fail("no answer from GitHub (curl exit status " + std::to_string(code) + ")");
    return;
  }
  listed();
}

void UpdateCheck::listed() {
  result_ = ui::compare_releases(BD_VERSION, answer_);
  switch (result_.kind) {
    case ui::UpdateResult::Unreadable: fail("GitHub's answer could not be read"); return;
    case ui::UpdateResult::NoRelease: log::info("update", "no release is out yet"); break;
    case ui::UpdateResult::UpToDate: log::info("update", "up to date (newest: " + result_.latest.tag + ")"); break;
    case ui::UpdateResult::Newer: log::info("update", result_.latest.tag + " is out: " + result_.latest.page); break;
    case ui::UpdateResult::NotRelease: {
      log::info("update", "a build from the source tree; the newest release is " + result_.latest.tag);
      // Whether that release is newer than this build: by their commits.
      if (const std::optional<std::string> commit = ui::build_commit(BD_VERSION)) {
        comparing_ = true;
        if (ask(ui::compare_api(*commit, result_.latest.tag))) {
          log::info("update", "asking GitHub how " + result_.latest.tag + " stands to the commit " + *commit);
          return;
        }
        // It could not be asked: not known, and the check is done.
        comparing_ = false;
        error_.clear();
      }
      break;
    }
  }
  state_ = State::Done;
}

void UpdateCheck::compared(bool answered) {
  comparing_ = false;
  result_.standing = answered ? ui::read_standing(answer_) : ui::UpdateResult::Standing::Unknown;
  using Standing = ui::UpdateResult::Standing;
  log::info("update", result_.standing == Standing::ReleaseNewer ? result_.latest.tag + " is newer than this test build"
                      : result_.standing == Standing::BuildNewer ? "this test build is newer than " + result_.latest.tag
                      : result_.standing == Standing::Same       ? "this test build is " + result_.latest.tag + "'s commit"
                                                                 : "how " + result_.latest.tag + " stands to this test build is not known");
  state_ = State::Done;
}

}  // namespace bd::app
