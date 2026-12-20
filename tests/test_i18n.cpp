// The program's texts in three languages: the German and Italian tables, and
// that every setting and control the settings book shows has a text in both.
#include <cstdio>
#include <set>
#include <regex>
#include <string>

#include "core/i18n.h"
#include "test.h"
#include "ui/game_settings.h"

namespace {

using bd::i18n::Language;

struct EnglishAfter {
  ~EnglishAfter() { bd::i18n::set_language(Language::English); }
};

bool has_german(const std::string& english) {
  // A text with no word (a number, 2x, 16:9) is the same in every language.
  if (!std::regex_search(english, std::regex("[A-Za-z]{2}"))) return true;
  bool german = false, italian = false;
  for (const auto& [e, g] : bd::i18n::german_table()) german = german || english == e;
  for (const auto& [e, i] : bd::i18n::italian_table()) italian = italian || english == e;
  if (!german) std::printf("  no German for: \"%s\"\n", english.c_str());
  if (!italian) std::printf("  no Italian for: \"%s\"\n", english.c_str());
  return german && italian;
}

}  // namespace

TEST(i18n_english_is_the_text_itself) {
  EnglishAfter after;
  bd::i18n::set_language(Language::English);
  CHECK(std::string(bd::i18n::tr("Play")) == "Play");
  CHECK(bd::i18n::trf("You have {0}.", {"0.9"}) == "You have 0.9.");
}

TEST(i18n_german_is_looked_up_and_keeps_an_id) {
  EnglishAfter after;
  bd::i18n::set_language(Language::German);
  CHECK(std::string(bd::i18n::tr("Play")) == "Spielen");
  CHECK(std::string(bd::i18n::tr("Stop##music")) == "Stopp##music");
  CHECK(std::string(bd::i18n::tr("a text no table has")) == "a text no table has");
  CHECK(bd::i18n::trf("You have {0}.", {"0.9"}) == "Du hast 0.9.");
  // The log stays English.
  CHECK(bd::i18n::fill("You have {0}.", {"0.9"}) == "You have 0.9.");
}

TEST(i18n_italian_is_looked_up_and_keeps_an_id) {
  EnglishAfter after;
  bd::i18n::set_language(Language::Italian);
  CHECK(std::string(bd::i18n::tr("Play")) == "Gioca");
  CHECK(std::string(bd::i18n::tr("Stop##music")) == "Interrompi##music");
  CHECK(bd::i18n::trf("You have {0}.", {"0.9"}) == "Hai 0.9.");
  // German and Italian do not mix.
  bd::i18n::set_language(Language::German);
  CHECK(std::string(bd::i18n::tr("Stop##music")) == "Stopp##music");
}

TEST(i18n_every_german_text_has_the_places_of_its_english) {
  const std::regex mark(R"(\{\d\}|%[-+ #0]*\d*(?:\.\d+)?[a-zA-Z]+)");
  for (const auto& table : {&bd::i18n::german_table(), &bd::i18n::italian_table()})
  for (const auto& [english, german] : *table) {
    std::multiset<std::string> a, b;
    const std::string e(english), g(german);
    for (auto it = std::sregex_iterator(e.begin(), e.end(), mark); it != std::sregex_iterator(); ++it) a.insert(it->str());
    for (auto it = std::sregex_iterator(g.begin(), g.end(), mark); it != std::sregex_iterator(); ++it) b.insert(it->str());
    if (a != b) std::printf("  other places in: \"%s\"\n", english);
    CHECK(a == b);
  }
}

TEST(i18n_no_english_text_is_in_the_table_twice) {
  std::set<std::string> seen;
  for (const auto& [english, german] : bd::i18n::german_table()) {
    if (!seen.insert(english).second) std::printf("  twice: \"%s\"\n", english);
    CHECK(seen.count(english) == 1);
  }
}

TEST(i18n_every_setting_shown_has_german) {
  for (const auto& def : bd::ui::game_setting_definitions()) {
    if (def.chapter.empty()) continue;
    CHECK(has_german(def.chapter));
    CHECK(has_german(def.label));
    CHECK(has_german(def.help));
    if (!def.note.empty()) CHECK(has_german(def.note));
    if (!def.group.empty()) CHECK(has_german(def.group));
    for (const auto& choice : def.choices) CHECK(has_german(choice.label));
  }
}

TEST(i18n_launcher_switches_have_german) {
  // The settings the launcher shows on pages of its own, not in a chapter.
  for (const auto& def : bd::ui::game_setting_definitions()) {
    if (!def.chapter.empty() || !(def.key.starts_with("debug.") || def.key == bd::ui::key::kCheckUpdates)) continue;
    CHECK(has_german(def.label));
    CHECK(has_german(def.help));
    for (const auto& choice : def.choices) CHECK(has_german(choice.label));
  }
}

TEST(i18n_the_system_language_is_read_from_locales) {
  using bd::i18n::language_of_locales;
  CHECK(language_of_locales("de_DE.UTF-8") == Language::German);
  CHECK(language_of_locales("de_AT") == Language::German);
  CHECK(language_of_locales("it_IT.UTF-8") == Language::Italian);
  CHECK(language_of_locales("it-CH") == Language::Italian);
  CHECK(language_of_locales("en_GB.UTF-8") == Language::English);
  // The first of a list that has texts.
  CHECK(language_of_locales("fr_FR:it:en") == Language::Italian);
  CHECK(language_of_locales("en_US:de") == Language::English);
  CHECK(!language_of_locales("fr_FR.UTF-8").has_value());
  CHECK(!language_of_locales("C.UTF-8").has_value());
  CHECK(!language_of_locales("").has_value());
  // A three-letter code is not taken for its first two letters.
  CHECK(!language_of_locales("ita").has_value());
}

TEST(i18n_every_control_has_german) {
  for (const auto& control : bd::ui::controls()) {
    if (control.label.size() <= 1) continue;  // A, B, X, Y, L, R: the console's own names.
    CHECK(has_german(control.label));
  }
}
