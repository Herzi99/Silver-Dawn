// What is new in this version, shown once after an update: the launcher
// opens a page of its own with the changes since the version the player had
// before (all of them, when versions were skipped), for that run only, and
// keeps the list under Help & Info.
//
// The changes are built into the program (no network needed): made at build
// time by tools/release/whats_new.py from the same commits and
// `Release-Note:` trailers as the pre-releases' descriptions, one section a
// pre-release, and one for the build itself. Those are in English, as the
// release notes are; notes written for players, in up to five languages
// (docs/whats_new), are shown in their place where there are some. Which sections a player is shown, and whether at all,
// is decided here, so that it can be tested.
#pragma once

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace bd::ui {

// The groups of the list.
enum class ChangeKind { New, Better, Fixed };

struct Change {
  ChangeKind kind;
  const char* text;
};

// A pre-release's changes as written for players, in one language
// (docs/whats_new/<tag>.<lang>.md or next.<lang>.md).
struct CuratedNotes {
  const char* language;  // "de", "en", "fr", "it", "es".
  const Change* changes;
  std::size_t count;
};

// The changes of one pre-release.
struct NotesSection {
  int number;       // The pre-release's run number; kThisBuild for a test build's own.
  const char* tag;  // "v0.1.0-pre.71"; empty for a test build's own.
  const Change* changes;  // From the commits, in English.
  std::size_t count;
  const CuratedNotes* curated = nullptr;
  std::size_t curated_count = 0;

  // What is shown of it for `languages` (most wanted first): the curated
  // notes in the first of them that has some, else the English ones, else
  // the entries from the commits. `language`: the language of what is
  // returned.
  std::span<const Change> list(std::span<const std::string> languages, std::string* language = nullptr) const;
  // The entries from the commits.
  std::span<const Change> list() const { return {changes, count}; }
  bool empty() const;
};
inline constexpr int kThisBuild = 0x7FFFFFFF;

// The sections built into the program, newest first (generated, see above).
std::span<const NotesSection> embedded_release_notes();

// What to show at this start.
struct WhatsNewPlan {
  bool show = false;
  // The sections to list, newest first.
  std::vector<const NotesSection*> sections;
  // The changes of those sections in their groups, each change once, as
  // NotesSection::list gives them for `languages`.
  std::vector<Change> changes(ChangeKind kind, std::span<const std::string> languages = {}) const;
  // Whether some of them are shown only in English for `languages`.
  bool some_in_english(std::span<const std::string> languages) const;
};

// The languages the notes are wanted in, most wanted first: the program's
// language ("de", "en", "it", "fr", "es"); when that is English as the computer is set,
// first the computer's own (the notes have French and Spanish too).
std::vector<std::string> notes_languages(std::string_view program, std::span<const std::string> computer,
                                         bool automatic);

// `seen`: the version the player had before (the setting
// updates.seen_version: BD_VERSION as the last run had it), empty if no run
// wrote one; `settings_existed`: whether the settings file was there before
// this run (a player of a version from before this list, when `seen` is
// empty); `current`: BD_VERSION.
//
// - The same version as before: nothing.
// - A first start (no settings yet): nothing; there is nothing to compare.
// - A version of before this list: this version's changes.
// - An older version than before (gone back): nothing.
// - Else the changes of every pre-release after the one the player had; when
//   that is not a release (a test build) or not known, this version's.
WhatsNewPlan plan_whats_new(std::string_view seen, bool settings_existed, std::string_view current,
                            std::span<const NotesSection> notes);

// "0.1.0-pre.70 (5b7da44)": "v0.1.0-pre.70"; a test build's as it is.
std::string shown_version(std::string_view version);

}  // namespace bd::ui
