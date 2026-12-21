#include "app/mod_update.h"

#include <system_error>

#include "core/log.h"

namespace bd::app {
namespace {

// The answers are small; a patch is a few megabytes.
constexpr const char* kAskSeconds = "20";
constexpr const char* kDownloadSeconds = "600";

std::string utf8_path(const std::filesystem::path& path) {
  const std::u8string s = path.u8string();
  return std::string(s.begin(), s.end());
}

}  // namespace

std::vector<std::string> curl_arguments(const std::string& url, bool local, const char* seconds) {
  // GitHub's API asks for a User-Agent; this one names the program only.
  return {system_program("curl"),
          "--location",
          "--fail",
          "--silent",
          "--show-error",
          "--max-time",
          seconds,
          "--proto",
          local ? "=https,http" : "=https",
          "--proto-redir",
          local ? "=https,http" : "=https",
          "--header",
          "Accept: application/vnd.github+json",
          "--user-agent",
          "Silver-Dawn-launcher",
          url};
}

void ModUpdateCheck::start(const std::vector<ui::InstalledMod>& mods, bool local) {
  if (state_ == State::Checking) return;
  queue_.clear();
  for (const ui::InstalledMod& m : mods)
    if (!m.update.empty()) queue_.push_back(m);
  found_.clear();
  problems_.clear();
  asked_ = 0;
  at_ = 0;
  local_ = local;
  state_ = State::Checking;
  if (!queue_.empty()) log::info("update", "asking about " + std::to_string(queue_.size()) + " mods with an update source");
  next();
}

void ModUpdateCheck::next() {
  while (at_ < queue_.size()) {
    const ui::InstalledMod& mod = queue_[at_];
    const ui::ModUpdateSource source = ui::parse_update_source(mod.update, local_);
    step_ = 0;
    has_release_ = false;
    manifest_url_.clear();
    ++asked_;
    if (source.kind == ui::ModUpdateSource::GitHub) {
      if (ask(ui::github_latest_api(source), true)) return;
    } else if (source.kind == ui::ModUpdateSource::Manifest) {
      manifest_url_ = source.url;
      if (ask(source.url, false)) return;
    } else {
      problems_.push_back(mod.name + ": its update source cannot be used (" + mod.update + ")");
    }
    ++at_;
  }
  state_ = State::Done;
  log::info("update", "mods: " + std::to_string(found_.size()) + " with a newer version");
}

bool ModUpdateCheck::ask(const std::string& url, bool) {
  answer_.clear();
  child_ = std::make_unique<ChildProcess>();
  std::string error;
  if (!child_->start(curl_arguments(url, local_, kAskSeconds), false, error)) {
    child_.reset();
    problems_.push_back(queue_[at_].name + ": curl could not be started: " + error);
    return false;
  }
  return true;
}

void ModUpdateCheck::poll() {
  if (child_ == nullptr) return;
  child_->poll([this](std::string_view line) {
    answer_.append(line);
    answer_ += '\n';
  });
  if (!child_->ended()) return;
  const int code = child_->exit_code();
  child_.reset();
  answered(!ChildProcess::kExitCodeKnown || code == 0);
}

void ModUpdateCheck::answered(bool ok) {
  const ui::InstalledMod& mod = queue_[at_];
  const auto done_with_this = [this] {
    ++at_;
    next();
  };
  if (!ok) {
    problems_.push_back(mod.name + ": no answer from its update source");
    log::warning("update", problems_.back());
    done_with_this();
    return;
  }
  if (step_ == 0 && manifest_url_.empty()) {
    // GitHub: the newest release, then its manifest asset.
    const std::optional<ui::Release> release = ui::parse_latest_release(answer_);
    const ui::ReleaseAsset* asset = release ? ui::manifest_asset(*release) : nullptr;
    if (asset == nullptr || !ui::allowed_url(asset->url)) {
      problems_.push_back(mod.name + ": its newest release on GitHub has no .sdmod.json");
      log::warning("update", problems_.back());
      done_with_this();
      return;
    }
    release_ = *release;
    has_release_ = true;
    manifest_url_ = asset->url;
    step_ = 1;
    if (!ask(asset->url, false)) done_with_this();
    return;
  }
  std::string why;
  const std::optional<ui::ModManifest> manifest = ui::parse_mod_manifest(answer_, &why);
  if (!manifest) {
    problems_.push_back(mod.name + ": its manifest cannot be used: " + why);
    log::warning("update", problems_.back());
    done_with_this();
    return;
  }
  if (std::optional<ui::ModUpdateFound> found =
          ui::mod_update_from(mod, *manifest, manifest_url_, has_release_ ? &release_ : nullptr, &why)) {
    log::info("update", "mod " + mod.name + ": " + mod.version + " -> " + manifest->version + " (" + found->patch_url + ")");
    found_.push_back(std::move(*found));
  } else {
    log::info("update", "mod " + mod.name + ": " + why);
  }
  done_with_this();
}

const ui::ModUpdateFound* ModUpdateCheck::found_for(const std::string& id, const std::string& release) const {
  for (const ui::ModUpdateFound& f : found_)
    if (f.installed.id == id && f.installed.release == release) return &f;
  return nullptr;
}

void ModUpdateCheck::forget(const std::string& id, const std::string& release) {
  std::erase_if(found_, [&](const ui::ModUpdateFound& f) { return f.installed.id == id && f.installed.release == release; });
}

ModDownload::~ModDownload() { stop(); }

bool ModDownload::start(const std::string& url, const std::filesystem::path& file, bool local) {
  if (busy()) return false;
  error_.clear();
  printed_.clear();
  file_ = file;
  if (!ui::allowed_url(url, local)) {
    error_ = "the address is not https";
    state_ = State::Failed;
    return false;
  }
  std::error_code ec;
  std::filesystem::create_directories(file.parent_path(), ec);
  std::filesystem::remove(file, ec);
  std::vector<std::string> args = curl_arguments(url, local, kDownloadSeconds);
  args.insert(args.end() - 1, {"--output", utf8_path(file)});
  child_ = std::make_unique<ChildProcess>();
  if (!child_->start(args, false, error_)) {
    child_.reset();
    state_ = State::Failed;
    return false;
  }
  log::info("update", "downloading " + url);
  state_ = State::Downloading;
  return true;
}

void ModDownload::poll() {
  if (child_ == nullptr) return;
  child_->poll([this](std::string_view line) {
    if (printed_.empty()) printed_ = std::string(line);
  });
  if (!child_->ended()) return;
  const int code = child_->exit_code();
  child_.reset();
  std::error_code ec;
  if ((ChildProcess::kExitCodeKnown && code != 0) || !std::filesystem::is_regular_file(file_, ec)) {
    error_ = "the download failed" + (printed_.empty() ? std::string() : " (" + printed_ + ")");
    state_ = State::Failed;
    return;
  }
  state_ = State::Done;
}

void ModDownload::stop() {
  if (child_ != nullptr) {
    child_->kill();
    child_.reset();
  }
  if (state_ == State::Downloading) {
    state_ = State::Failed;
    error_ = "stopped";
  }
}

}  // namespace bd::app
