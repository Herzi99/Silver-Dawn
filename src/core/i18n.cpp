#include "core/i18n.h"

#include <atomic>
#include <cstdlib>
#include <mutex>
#include <unordered_map>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace bd::i18n {

namespace {

std::atomic<Language> current{Language::English};

const std::unordered_map<std::string_view, const char*>& german() {
  static const std::unordered_map<std::string_view, const char*> table = [] {
    std::unordered_map<std::string_view, const char*> t;
    for (const auto& [english, translated] : german_table()) t.emplace(english, translated);
    return t;
  }();
  return table;
}

// "Label##id" translated: kept, so that its text lives on.
const char* with_id(std::string_view english) {
  const std::size_t at = english.find("##");
  if (at == std::string_view::npos || at == 0) return nullptr;
  const auto& table = german();
  const auto found = table.find(english.substr(0, at));
  if (found == table.end()) return nullptr;
  static std::mutex mutex;
  static std::unordered_map<std::string, std::string> made;
  const std::lock_guard<std::mutex> lock(mutex);
  std::string& text = made[std::string(english)];
  if (text.empty()) text = std::string(found->second) + std::string(english.substr(at));
  return text.c_str();
}

}  // namespace

void set_language(Language language) { current.store(language); }

Language language() { return current.load(); }

Language system_language() {
#ifdef _WIN32
  if (PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_GERMAN) return Language::German;
  return Language::English;
#else
  for (const char* name : {"LANGUAGE", "LC_ALL", "LC_MESSAGES", "LANG"}) {
    const char* value = std::getenv(name);
    if (value == nullptr || *value == '\0') continue;
    return std::string_view(value).substr(0, 2) == "de" ? Language::German : Language::English;
  }
  return Language::English;
#endif
}

const char* tr(const char* english) {
  if (english == nullptr || current.load() != Language::German) return english;
  const auto& table = german();
  if (const auto found = table.find(english); found != table.end()) return found->second;
  if (const char* labelled = with_id(english)) return labelled;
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
