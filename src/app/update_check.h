// The launcher's check for a newer Silver Dawn: the list of releases asked
// of GitHub's API by the system's curl (as app/fetch.h downloads), while
// the launcher goes on drawing, and read by ui/update_check.h. For a test
// build, then, GitHub's compare of its commit with the newest release's
// tag: whether that release is newer than the build. Nothing is sent but
// the requests themselves; nothing is downloaded but the answers.
#pragma once

#include <memory>
#include <string>

#include "app/child_process.h"
#include "ui/update_check.h"

namespace bd::app {

class UpdateCheck {
 public:
  enum class State { Idle, Checking, Done, Failed };

  UpdateCheck() = default;
  UpdateCheck(const UpdateCheck&) = delete;
  UpdateCheck& operator=(const UpdateCheck&) = delete;

  // Starts asking; a check under way goes on.
  void start();
  // Moves it on, without waiting.
  void poll();

  State state() const { return state_; }
  // Once Done.
  const ui::UpdateResult& result() const { return result_; }
  // Once Failed: why, for people.
  const std::string& error() const { return error_; }

 private:
  void fail(const std::string& why);
  // curl asking for `url`; false, with the check failed, if it cannot start.
  bool ask(const std::string& url);
  // The answer to the list, then to the compare.
  void listed();
  void compared(bool answered);

  std::unique_ptr<ChildProcess> child_;
  std::string answer_;
  bool comparing_ = false;  // The compare is being asked for, after the list.
  State state_ = State::Idle;
  ui::UpdateResult result_;
  std::string error_;
};

}  // namespace bd::app
