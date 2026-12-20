#include "core/i18n.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdlib>
#include <mutex>
#include <optional>
#include <unordered_map>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace bd::i18n {

namespace {

std::atomic<Language> current{Language::English};

using Table = std::unordered_map<std::string_view, const char*>;

Table make(const std::vector<std::pair<const char*, const char*>>& pairs) {
  Table t;
  for (const auto& [english, translated] : pairs) t.emplace(english, translated);
  return t;
}

// The table of a language other than English.
const Table& table_of(Language language) {
  static const Table german = make(german_table());
  static const Table italian = make(italian_table());
  return language == Language::Italian ? italian : german;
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
  std::string& text = made[std::string(english) + (language == Language::Italian ? "\x01" "it" : "\x01" "de")];
  if (text.empty()) text = std::string(found->second) + std::string(english.substr(at));
  return text.c_str();
}

}  // namespace

void set_language(Language language) { current.store(language); }

Language language() { return current.load(); }

std::optional<Language> language_of_locales(std::string_view locales) {
  // "de_DE.UTF-8", "it-IT", "en_GB:en", "fr:de": the first that has texts.
  while (!locales.empty()) {
    const std::size_t end = (std::min)(locales.find_first_of(":,;"), locales.size());
    const std::string_view one = locales.substr(0, end);
    locales.remove_prefix((std::min)(end + 1, locales.size()));
    if (one.size() < 2 || (one.size() > 2 && std::isalpha(static_cast<unsigned char>(one[2])))) continue;
    const char a = static_cast<char>(std::tolower(static_cast<unsigned char>(one[0])));
    const char b = static_cast<char>(std::tolower(static_cast<unsigned char>(one[1])));
    if (a == 'd' && b == 'e') return Language::German;
    if (a == 'i' && b == 't') return Language::Italian;
    if (a == 'e' && b == 'n') return Language::English;
  }
  return std::nullopt;
}

Language system_language() {
#ifdef _WIN32
  const LANGID ui = PRIMARYLANGID(GetUserDefaultUILanguage());
  if (ui == LANG_GERMAN) return Language::German;
  if (ui == LANG_ITALIAN) return Language::Italian;
  return Language::English;
#else
  // As gettext reads them: the locale of messages (LC_ALL, else
  // LC_MESSAGES, else LANG), unless LANGUAGE lists languages in order of
  // preference; the C locale is English.
  const auto variable = [](const char* name) {
    const char* value = std::getenv(name);
    return std::string_view(value != nullptr ? value : "");
  };
  std::string_view locale;
  for (const char* name : {"LC_ALL", "LC_MESSAGES", "LANG"})
    if (locale.empty()) locale = variable(name);
  const bool plain = locale.empty() || locale == "C" || locale.starts_with("C.") || locale == "POSIX";
  if (!plain)
    if (const std::optional<Language> listed = language_of_locales(variable("LANGUAGE"))) return *listed;
  return language_of_locales(locale).value_or(Language::English);
#endif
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
