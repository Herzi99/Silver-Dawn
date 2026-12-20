// The program's texts in five languages: the German, Italian, French and
// Spanish tables, and that every setting and control the settings book shows
// has a text in each.
#include <cstdio>
#include <cstdlib>
#include <set>
#include <regex>
#include <string>
#include <vector>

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
  bool all = true;
  for (const auto& table : bd::i18n::tables()) {
    bool found = false;
    for (const auto& [e, t] : *table.entries) found = found || english == e;
    if (!found) std::printf("  no %s for: \"%s\"\n", table.name, english.c_str());
    all = all && found;
  }
  return all;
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

TEST(i18n_french_and_spanish_are_looked_up_and_keep_an_id) {
  EnglishAfter after;
  bd::i18n::set_language(Language::French);
  CHECK(std::string(bd::i18n::tr("Play")) == "Jouer");
  CHECK(std::string(bd::i18n::tr("Stop##music")) == "Arr\u00eater##music");
  CHECK(bd::i18n::trf("You have {0}.", {"0.9"}) == "Vous avez la version 0.9.");
  bd::i18n::set_language(Language::Spanish);
  CHECK(std::string(bd::i18n::tr("Play")) == "Jugar");
  CHECK(std::string(bd::i18n::tr("Stop##music")) == "Detener##music");
  CHECK(bd::i18n::trf("You have {0}.", {"0.9"}) == "Tienes la versi\u00f3n 0.9.");
}

TEST(i18n_every_table_has_the_texts_of_the_german) {
  // A text added to one table is added to all four.
  std::set<std::string> german;
  for (const auto& [english, g] : bd::i18n::german_table()) german.insert(english);
  for (const auto& table : bd::i18n::tables()) {
    std::set<std::string> these;
    for (const auto& [english, t] : *table.entries) these.insert(english);
    for (const auto& e : german)
      if (!these.contains(e)) std::printf("  no %s for: \"%s\"\n", table.name, e.c_str());
    for (const auto& e : these)
      if (!german.contains(e)) std::printf("  only in the %s table: \"%s\"\n", table.name, e.c_str());
    CHECK(these == german);
  }
}

TEST(i18n_every_text_has_only_characters_the_programs_font_has) {
  // The program's own font (the fallback for every other) has Latin-1, but
  // not its non-breaking space: no \u0153, no typographic quotes or dashes.
  for (const auto& table : bd::i18n::tables())
    for (const auto& [english, translated] : *table.entries) {
      bool fine = true;
      for (const unsigned char* c = reinterpret_cast<const unsigned char*>(translated); *c != 0; ++c) {
        if (*c < 0x80) continue;
        // UTF-8: a lead byte C2 or C3 is U+0080..U+00FF; C2 A0 is the space.
        fine = fine && (*c == 0xC2 || *c == 0xC3) && c[1] >= 0x80 && c[1] <= 0xBF && !(*c == 0xC2 && c[1] == 0xA0);
        ++c;
      }
      if (!fine) std::printf("  a character the font lacks in the %s for: \"%s\"\n", table.name, english);
      CHECK(fine);
    }
}

TEST(i18n_every_german_text_has_the_places_of_its_english) {
  const std::regex mark(R"(\{\d\}|%[-+ #0]*\d*(?:\.\d+)?[a-zA-Z]+)");
  for (const auto& table : bd::i18n::tables())
  for (const auto& [english, german] : *table.entries) {
    std::multiset<std::string> a, b;
    const std::string e(english), g(german);
    for (auto it = std::sregex_iterator(e.begin(), e.end(), mark); it != std::sregex_iterator(); ++it) a.insert(it->str());
    for (auto it = std::sregex_iterator(g.begin(), g.end(), mark); it != std::sregex_iterator(); ++it) b.insert(it->str());
    if (a != b) std::printf("  other places in: \"%s\"\n", english);
    CHECK(a == b);
  }
}

TEST(i18n_no_english_text_is_in_the_table_twice) {
  for (const auto& table : bd::i18n::tables()) {
    std::set<std::string> seen;
    for (const auto& [english, translated] : *table.entries) {
      if (!seen.insert(english).second) std::printf("  twice in the %s table: \"%s\"\n", table.name, english);
      CHECK(seen.count(english) == 1);
    }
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
  CHECK(language_of_locales("fr_FR.UTF-8") == Language::French);
  CHECK(language_of_locales("fr_CA") == Language::French);
  CHECK(language_of_locales("fr-BE") == Language::French);
  CHECK(language_of_locales("es_ES.UTF-8") == Language::Spanish);
  CHECK(language_of_locales("es-419") == Language::Spanish);
  CHECK(language_of_locales("es_MX") == Language::Spanish);
  // The first of a list that has texts.
  CHECK(language_of_locales("ja_JP:it:en") == Language::Italian);
  CHECK(language_of_locales("fr_FR:it:en") == Language::French);
  CHECK(language_of_locales("en_US:de") == Language::English);
  CHECK(!language_of_locales("ja_JP.UTF-8").has_value());
  CHECK(!language_of_locales("fra").has_value());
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

#ifndef _WIN32
TEST(i18n_the_computers_languages_are_read_as_gettext_reads_them) {
  // The environment as it was, put back after.
  struct Kept {
    const char* name;
    std::string value;
    bool set;
  };
  std::vector<Kept> kept;
  for (const char* name : {"LANGUAGE", "LC_ALL", "LC_MESSAGES", "LANG"}) {
    const char* v = std::getenv(name);
    kept.push_back({name, v != nullptr ? v : "", v != nullptr});
    unsetenv(name);
  }
  const auto codes = [] { return bd::i18n::system_languages(); };
  setenv("LANG", "de_AT.UTF-8", 1);
  CHECK(codes() == std::vector<std::string>{"de"});
  CHECK(bd::i18n::system_language() == Language::German);
  setenv("LANG", "it-IT", 1);
  CHECK(bd::i18n::system_language() == Language::Italian);
  // LANGUAGE's list first: the first language the program has texts for.
  setenv("LANGUAGE", "fr_FR:de:en", 1);
  CHECK((codes() == std::vector<std::string>{"fr", "de", "en", "it"}));
  CHECK(bd::i18n::system_language() == Language::French);
  setenv("LANGUAGE", "ja:es_419:de", 1);
  CHECK((codes() == std::vector<std::string>{"ja", "es", "de", "it"}));
  CHECK(bd::i18n::system_language() == Language::Spanish);
  setenv("LANGUAGE", "fr_FR:de:en", 1);
  CHECK(bd::i18n::first_of(codes(), {"en", "fr", "de", "it", "es"}) == "fr");
  // LC_ALL before LANG; with the C locale LANGUAGE is not read.
  setenv("LC_ALL", "C.UTF-8", 1);
  CHECK(codes().empty());
  CHECK(bd::i18n::system_language() == Language::English);
  unsetenv("LANGUAGE");
  setenv("LC_ALL", "IT_ch", 1);
  CHECK(bd::i18n::system_language() == Language::Italian);
  setenv("LC_ALL", "es_AR.UTF-8", 1);
  CHECK(bd::i18n::system_language() == Language::Spanish);
  setenv("LC_ALL", "fr_CH", 1);
  CHECK(bd::i18n::system_language() == Language::French);
  for (const Kept& k : kept) {
    if (k.set) setenv(k.name, k.value.c_str(), 1);
    else unsetenv(k.name);
  }
}
#endif
