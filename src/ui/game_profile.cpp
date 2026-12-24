#include "ui/game_profile.h"

#include <cctype>

namespace bd::ui {

namespace {
std::string_view trimmed(std::string_view s) {
  while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.remove_prefix(1);
  while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.remove_suffix(1);
  return s;
}
}  // namespace

std::filesystem::path profile_file(const std::filesystem::path& user_data, const std::filesystem::path& rom) {
  std::filesystem::path name = rom.filename();
  if (name.empty()) name = rom.parent_path().filename();
  return user_data / "profiles" / (name.stem().string() + ".txt");
}

std::vector<std::string> apply_profile_text(platform::Settings& settings, std::string_view text,
                                            std::vector<std::string>& applied) {
  std::vector<std::string> problems;
  while (!text.empty()) {
    const std::size_t end = text.find('\n');
    const std::string_view line = trimmed(text.substr(0, end));
    text = end == std::string_view::npos ? std::string_view() : text.substr(end + 1);
    if (line.empty() || line.front() == '#') continue;
    const std::size_t eq = line.find('=');
    if (eq == std::string_view::npos) {
      problems.push_back("not a setting: " + std::string(line));
      continue;
    }
    const std::string key(trimmed(line.substr(0, eq)));
    if (settings.overridden(key)) continue;
    if (Status s = settings.set_for_run(key, trimmed(line.substr(eq + 1))); !s) {
      problems.push_back(s.error().message);
      continue;
    }
    applied.push_back(key);
  }
  return problems;
}

}  // namespace bd::ui
