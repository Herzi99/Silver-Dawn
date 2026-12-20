// The program's own texts in the player's language: its launcher, settings,
// menus and messages (the game's texts come from the ROM). English is what
// the code is written in; German, Italian, French and Spanish come from a
// table each (i18n_de.cpp, i18n_it.cpp, i18n_fr.cpp, i18n_es.cpp), English
// text by English text. A text a table lacks stays English.
//
// A new text: write it in English in the code, then add an entry with the
// same English text to each of the four tables (tools/check_translations.py
// and the tests ask for all four).
//
//   ImGui::Button(i18n::tr("Play"));
//   note(i18n::trf("The patch {0} is applied: {1}.", {patch, written}));
//
// {0}, {1} … stand for the arguments, so that a translation may put them in
// another order. "Label##id" (an ImGui label with an id) is translated by
// its label; the id stays.
#pragma once

#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace bd::i18n {

enum class Language { English, German, Italian, French, Spanish };

// The language the texts are shown in, from now on. Any thread.
void set_language(Language language);
Language language();

// The languages the computer is set to, most wanted first, as two-letter
// codes ("de", "fr"): on Windows its display language, elsewhere LANGUAGE,
// LC_ALL, LC_MESSAGES and LANG.
std::vector<std::string> system_languages();
// The first of `wanted` that is one of `known`; empty for none.
std::string_view first_of(const std::vector<std::string>& wanted, std::initializer_list<std::string_view> known);
// The language the computer is set to, as far as the program has texts for
// it (English otherwise): the first of its languages that is English,
// German, Italian, French or Spanish, so that "ja:fr:de" gives French.
Language system_language();
// The first language of a list of locales ("de_DE.UTF-8", "fr:it:en") that
// the program has texts for; none if it has none of them.
std::optional<Language> language_of_locales(std::string_view locales);

// `english` in the current language. The result lives as long as the
// program (a table entry, or `english` itself).
const char* tr(const char* english);
std::string tr(const std::string& english);

// `english` with {0}, {1} … replaced by `arguments`, in the current language.
std::string trf(const char* english, std::initializer_list<std::string_view> arguments);
// The same in English, whatever the language: for the log, which stays
// English so that anyone can read a report.
std::string fill(const char* english, std::initializer_list<std::string_view> arguments);

// The German table: every English text and its German one, in the order
// written (for tests).
const std::vector<std::pair<const char*, const char*>>& german_table();
// The Italian table, the same way (i18n_it.cpp).
const std::vector<std::pair<const char*, const char*>>& italian_table();
// The French table (i18n_fr.cpp).
const std::vector<std::pair<const char*, const char*>>& french_table();
// The Spanish table (i18n_es.cpp).
const std::vector<std::pair<const char*, const char*>>& spanish_table();
// The four tables, each with its language and that language's English name
// (for the tests).
struct Table {
  Language language;
  const char* name;
  const std::vector<std::pair<const char*, const char*>>* entries;
};
std::vector<Table> tables();

}  // namespace bd::i18n
