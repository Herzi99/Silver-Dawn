#include "core/i18n.h"

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <cctype>
#include <optional>
#include <mutex>
#include <unordered_map>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace bd::i18n {

namespace {

std::atomic<Language> current{Language::English};

using Lookup = std::unordered_map<std::string_view, const char*>;

Lookup make(const std::vector<std::pair<const char*, const char*>>& pairs) {
  Lookup t;
  for (const auto& [english, translated] : pairs) t.emplace(english, translated);
  return t;
}

// The table of a language other than English.
const Lookup& table_of(Language language) {
  static const Lookup german = make(german_table());
  static const Lookup italian = make(italian_table());
  static const Lookup french = make(french_table());
  static const Lookup spanish = make(spanish_table());
  switch (language) {
    case Language::Italian: return italian;
    case Language::French: return french;
    case Language::Spanish: return spanish;
    default: return german;
  }
}

// The two-letter code of a language.
const char* code_of(Language language) {
  switch (language) {
    case Language::German: return "de";
    case Language::Italian: return "it";
    case Language::French: return "fr";
    case Language::Spanish: return "es";
    default: return "en";
  }
}

// "Label##id" translated: kept, so that its text lives on.
const char* with_id(std::string_view english, Language language) {
  const std::size_t at = english.find("##");
  if (at == std::string_view::npos || at == 0) return nullptr;
  const auto& table = table_of(language);
  const auto found = table.find(english.substr(0, at));
  if (found == table.end()) return nullptr;
  static std::mutex mutex;
  static std::unordered_map<std::string, std::string> made;
  const std::lock_guard<std::mutex> lock(mutex);
  std::string& text = made[std::string(english) + "\x01" + code_of(language)];
  if (text.empty()) text = std::string(found->second) + std::string(english.substr(at));
  return text.c_str();
}

}  // namespace

void set_language(Language language) { current.store(language); }

Language language() { return current.load(); }

std::optional<Language> language_of_locales(std::string_view locales) {
  // "de_DE.UTF-8", "it-IT", "es-419", "en_GB:en", "ja:fr": the first that
  // has texts.
  while (!locales.empty()) {
    const std::size_t end = (std::min)(locales.find_first_of(":,;"), locales.size());
    const std::string_view one = locales.substr(0, end);
    locales.remove_prefix((std::min)(end + 1, locales.size()));
    if (one.size() < 2 || (one.size() > 2 && std::isalpha(static_cast<unsigned char>(one[2])))) continue;
    const char a = static_cast<char>(std::tolower(static_cast<unsigned char>(one[0])));
    const char b = static_cast<char>(std::tolower(static_cast<unsigned char>(one[1])));
    if (a == 'd' && b == 'e') return Language::German;
    if (a == 'i' && b == 't') return Language::Italian;
    if (a == 'f' && b == 'r') return Language::French;
    if (a == 'e' && b == 's') return Language::Spanish;
    if (a == 'e' && b == 'n') return Language::English;
  }
  return std::nullopt;
}

std::vector<std::string> system_languages() {
  std::vector<std::string> codes;
  const auto add = [&](std::string_view code) {
    if (code.size() < 2) return;
    std::string two{static_cast<char>(code[0] | 0x20), static_cast<char>(code[1] | 0x20)};
    if (two[0] < 'a' || two[0] > 'z' || two[1] < 'a' || two[1] > 'z') return;
    if (std::find(codes.begin(), codes.end(), two) == codes.end()) codes.push_back(two);
  };
#ifdef _WIN32
  // Windows' display language, then the language of its region settings.
  const auto code_of = [](LANGID id) -> std::string_view {
    switch (PRIMARYLANGID(id)) {
      case LANG_GERMAN: return "de";
      case LANG_ITALIAN: return "it";
      case LANG_FRENCH: return "fr";
      case LANG_SPANISH: return "es";
      case LANG_JAPANESE: return "ja";
      case LANG_ENGLISH: return "en";
      default: return "xx";
    }
  };
  add(code_of(GetUserDefaultUILanguage()));
  add(code_of(GetUserDefaultLangID()));
#else
  // As gettext reads them: LANGUAGE (a list, "fr:de:en", unless the locale is
  // C), then the first of LC_ALL, LC_MESSAGES and LANG that is set. A locale
  // such as "de_AT.UTF-8" or "de-CH" is taken by its language.
  std::string_view locale;
  for (const char* name : {"LC_ALL", "LC_MESSAGES", "LANG"}) {
    const char* value = std::getenv(name);
    if (value != nullptr && *value != '\0') {
      locale = value;
      break;
    }
  }
  const bool plain = locale == "C" || locale == "POSIX" || locale.substr(0, 2) == "C.";
  if (const char* list = std::getenv("LANGUAGE"); list != nullptr && !plain) {
    std::string_view rest(list);
    while (!rest.empty()) {
      const std::size_t colon = rest.find(':');
      add(rest.substr(0, colon));
      if (colon == std::string_view::npos) break;
      rest.remove_prefix(colon + 1);
    }
  }
  if (!plain) add(locale);
#endif
  return codes;
}

std::string_view first_of(const std::vector<std::string>& wanted, std::initializer_list<std::string_view> known) {
  for (const std::string& code : wanted)
    for (const std::string_view k : known)
      if (code == k) return k;
  return {};
}

Language system_language() {
  const std::string_view code = first_of(system_languages(), {"en", "de", "it", "fr", "es"});
  return code == "de"   ? Language::German
         : code == "it" ? Language::Italian
         : code == "fr" ? Language::French
         : code == "es" ? Language::Spanish
                        : Language::English;
}

std::vector<Table> tables() {
  return {{Language::German, "German", &german_table()},
          {Language::Italian, "Italian", &italian_table()},
          {Language::French, "French", &french_table()},
          {Language::Spanish, "Spanish", &spanish_table()}};
}

const char* tr(const char* english) {
  const Language language = current.load();
  if (english == nullptr || language == Language::English) return english;
  const auto& table = table_of(language);
  if (const auto found = table.find(english); found != table.end()) return found->second;
  if (const char* labelled = with_id(english, language)) return labelled;
  return english;
}

std::string tr(const std::string& english) { return tr(english.c_str()); }

namespace {

std::string substitute(std::string_view format, std::initializer_list<std::string_view> arguments) {
  std::string out;
  out.reserve(format.size() + 32);
  for (std::size_t i = 0; i < format.size(); ++i) {
    if (format[i] == '{' && i + 2 < format.size() && format[i + 2] == '}' && format[i + 1] >= '0' &&
        format[i + 1] <= '9') {
      const std::size_t n = static_cast<std::size_t>(format[i + 1] - '0');
      if (n < arguments.size()) out += *(arguments.begin() + n);
      i += 2;
      continue;
    }
    out += format[i];
  }
  return out;
}

}  // namespace

std::string trf(const char* english, std::initializer_list<std::string_view> arguments) {
  return substitute(tr(english), arguments);
}

std::string fill(const char* english, std::initializer_list<std::string_view> arguments) {
  return substitute(english, arguments);
}

}  // namespace bd::i18n
