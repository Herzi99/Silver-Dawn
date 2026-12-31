// Whether a newer Silver Dawn is out: the releases on GitHub, as its API
// lists them, against this program's version. The launcher fetches the list
// (app/update_check.h); what is read from it, and how versions compare, is
// here, so that it can be tested without the network.
//
// Versions are as the release tags have them: "v0.1.0-pre.218" for a
// pre-release (the release job's run number), "v0.1.0" for a release. A
// release is newer than every pre-release of its version. A program built
// from the source tree ("0.1.0-dev") is no release: it is never told that a
// release is newer.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace bd::ui {

// The releases: on GitHub, and as its API lists them (newest first, the
// pre-releases too, which "latest" leaves out).
inline constexpr std::string_view kReleasesPage = "https://github.com/Herzi99/Silver-Dawn/releases";
inline constexpr std::string_view kReleasesApi = "https://api.github.com/repos/Herzi99/Silver-Dawn/releases?per_page=10";

struct ReleaseVersion {
  int major = 0, minor = 0, patch = 0;
  int pre = -1;  // The pre-release's number; -1 for a release.

  friend bool operator==(const ReleaseVersion&, const ReleaseVersion&) = default;
};

// "v0.1.0-pre.218", "0.1.0-pre.218 (abc1234)", "v0.1.0": the version; for
// anything else (a build from the source tree, "0.1.0-dev"), nothing.
std::optional<ReleaseVersion> parse_release_version(std::string_view text);
// Whether `a` is newer than `b`.
bool newer(const ReleaseVersion& a, const ReleaseVersion& b);
std::string version_text(const ReleaseVersion& v);  // As a tag has it: "v0.1.0-pre.218".

// A file published with a release: a package, or SHA256SUMS.txt.
struct ReleaseAsset {
  std::string name;    // "silver-dawn-windows-x86_64.zip".
  std::string url;     // Where it is downloaded from (browser_download_url).
  std::uint64_t size = 0;
  std::string sha256;  // As GitHub gives it ("digest": "sha256:..."), lowercase; empty if not.
};

struct Release {
  std::string tag;   // "v0.1.0-pre.218".
  std::string page;  // Its page on GitHub.
  std::string notes;  // Its release notes, as written (Markdown); empty if none.
  bool draft = false;
  std::vector<ReleaseAsset> assets;
};

// The releases in the API's answer (a JSON array of objects), in its order.
// Nothing if it is not such an array.
std::optional<std::vector<Release>> parse_releases(std::string_view json);

struct UpdateResult {
  enum Kind {
    Unreadable,  // The answer is not a list of releases.
    NoRelease,   // No release with a version.
    UpToDate,    // None newer than this program.
    Newer,       // `latest` is newer than this program.
    NotRelease,  // This program is no release (a build from the source tree): `latest` is the newest.
  } kind = Unreadable;
  Release latest;  // The newest release, with a version, not a draft.
  // For a NotRelease: how the newest release's commit stands to the one
  // this test build was made from (GitHub's compare of the two), if known.
  enum class Standing { Unknown, ReleaseNewer, BuildNewer, Same } standing = Standing::Unknown;
};

// The commit a test build was made from: the id in brackets after its
// version ("0.1.0-dev (63e5b9e)"); nothing when it has none.
std::optional<std::string> build_commit(std::string_view version);
// GitHub's compare of the build's commit (base) with a release's tag (head).
std::string compare_api(std::string_view commit, std::string_view tag);
// How the release (head) stands to the build (base), by the "status" of the
// compare's answer: "ahead" (the release is the build's commit and more),
// "behind", "identical"; "diverged" or anything else is not known.
UpdateResult::Standing read_standing(std::string_view compare_json);
// Whether the release's package may be put in place of this program: never
// one older than it or the same, never a package of the time before Silver
// Dawn was called so (bright-dawn-*), and for a test build only a release
// made after its commit.
bool may_install(std::string_view current_version, const Release& release, std::string_view package_name,
                 UpdateResult::Standing standing);
UpdateResult compare_releases(std::string_view current_version, std::string_view json);

// The package of a release for this system ("windows" or "linux"): its
// silver-dawn-<system>-x86_64 archive, or for a release made before the
// program was called Silver Dawn, its bright-dawn one. Null if it has none.
const ReleaseAsset* package_for(const Release& release, std::string_view system);
// The AppImage of a release (Linux, the program in one file):
// silver-dawn-linux-x86_64.AppImage. Null if it has none (a release made
// before there was one).
inline constexpr std::string_view kAppImageName = "silver-dawn-linux-x86_64.AppImage";
const ReleaseAsset* appimage_for(const Release& release);
// The asset of a release by its name; null if it has none.
const ReleaseAsset* asset_named(const Release& release, std::string_view name);
// The SHA-256 of `name` in a list as sha256sum writes it (SHA256SUMS.txt:
// "<hex>  <name>" a line, "*" before the name in binary mode), lowercase;
// nothing if it is not listed.
std::optional<std::string> sha256_listed(std::string_view sums, std::string_view name);

// The start of release notes, for the launcher's popup: at most `lines`
// lines of at most `line_length` characters (UTF-8 kept whole), without
// Markdown's heading marks, emphasis and empty lines; "..." at the end when
// something is left out.
std::string notes_start(std::string_view notes, std::size_t lines, std::size_t line_length);

// Whether the player turned `latest` down with "Skip this version":
// `skipped` (the setting, a tag) is that version or a newer one. A newer
// release than the one skipped is offered again.
bool skipped(const Release& latest, std::string_view skipped);

// The rule for the launcher's popup about a newer version: shown once per
// start of the program, when the check has found a newer release that is
// not skipped, and only while the first page is shown (it waits until the
// player is back there). Kept for the whole run, as the launcher is made
// again each time the game ends.
class UpdateOffer {
 public:
  // Whether the popup is to open now. True at most once.
  bool due(const UpdateResult* found, std::string_view skipped_tag, bool on_first_page);
  bool offered() const { return offered_; }

 private:
  bool offered_ = false;
};

}  // namespace bd::ui
