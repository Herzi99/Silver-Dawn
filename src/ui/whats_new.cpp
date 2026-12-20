#include "ui/whats_new.h"

#include <cstring>
#include <optional>

#include "ui/update_check.h"

namespace bd::ui {
namespace {

// A section's version; nothing for a test build's own, which is newer than
// every release.
std::optional<ReleaseVersion> section_version(const NotesSection& s) {
  if (s.number == kThisBuild || s.tag == nullptr) return std::nullopt;
  return parse_release_version(s.tag);
}

}  // namespace

std::span<const Change> NotesSection::list(std::span<const std::string> languages, std::string* language) const {
  const auto curated_in = [&](std::string_view wanted) -> const CuratedNotes* {
    for (std::size_t i = 0; i < curated_count; ++i)
      if (curated[i].count > 0 && wanted == curated[i].language) return &curated[i];
    return nullptr;
  };
  const CuratedNotes* found = nullptr;
  for (const std::string& wanted : languages)
    if (found == nullptr) found = curated_in(wanted);
  if (found == nullptr) found = curated_in("en");
  if (language != nullptr) *language = found != nullptr ? found->language : "en";
  if (found != nullptr) return {found->changes, found->count};
  return list();
}

bool NotesSection::empty() const {
  if (count > 0) return false;
  for (std::size_t i = 0; i < curated_count; ++i)
    if (curated[i].count > 0) return false;
  return true;
}

std::vector<Change> WhatsNewPlan::changes(ChangeKind kind, std::span<const std::string> languages) const {
  std::vector<Change> out;
  for (const NotesSection* s : sections) {
    for (const Change& c : s->list(languages)) {
      if (c.kind != kind || c.text == nullptr) continue;
      bool listed = false;
      for (const Change& o : out) listed = listed || std::strcmp(o.text, c.text) == 0;
      if (!listed) out.push_back(c);
    }
  }
  return out;
}

bool WhatsNewPlan::some_in_english(std::span<const std::string> languages) const {
  for (const NotesSection* s : sections) {
    std::string language;
    s->list(languages, &language);
    if (language == "en") return true;
  }
  return false;
}

std::vector<std::string> notes_languages(std::string_view program, std::span<const std::string> computer,
                                         bool automatic) {
  std::vector<std::string> out;
  // Shown in English as the computer is set: its first language the notes
  // have and the program not (French, Spanish) comes first.
  if (program == "en" && automatic) {
    for (const std::string& lang : computer) {
      if (lang == "en") break;
      if (lang == "fr" || lang == "es") {
        out.push_back(lang);
        break;
      }
    }
  }
  out.emplace_back(program);
  return out;
}

WhatsNewPlan plan_whats_new(std::string_view seen, bool settings_existed, std::string_view current,
                            std::span<const NotesSection> notes) {
  WhatsNewPlan plan;
  if (seen == current || notes.empty()) return plan;
  if (seen.empty() && !settings_existed) return plan;
  const std::optional<ReleaseVersion> before = parse_release_version(seen);
  const std::optional<ReleaseVersion> now = parse_release_version(current);
  if (before && now && newer(*before, *now)) return plan;  // Gone back to an older version.
  // This version's own section: the newest one built in, if it is this
  // version's (a test build's, or the release's).
  const NotesSection& newest = notes.front();
  const std::optional<ReleaseVersion> newest_version = section_version(newest);
  const bool newest_is_this = !newest_version || (now && *newest_version == *now);
  if (before) {
    for (const NotesSection& s : notes) {
      const std::optional<ReleaseVersion> v = section_version(s);
      if (now && v && newer(*v, *now)) continue;  // Never later than this version.
      if (!v || newer(*v, *before)) plan.sections.push_back(&s);
    }
  } else if (newest_is_this) {
    plan.sections.push_back(&newest);
  }
  plan.show = false;
  for (const NotesSection* s : plan.sections) plan.show = plan.show || !s->empty();
  if (!plan.show) plan.sections.clear();
  return plan;
}

std::string shown_version(std::string_view version) {
  if (const std::optional<ReleaseVersion> v = parse_release_version(version)) return version_text(*v);
  const std::size_t space = version.find(' ');
  return std::string(version.substr(0, space));
}

}  // namespace bd::ui
