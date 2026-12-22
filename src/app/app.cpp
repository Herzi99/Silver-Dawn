#include "app/app.h"

#include <cstdio>

#include "core/i18n.h"
#include "core/log.h"
#include "app/build_tools.h"
#include "app/system_info.h"
#include "ui/game_settings.h"
#include "ui/motion.h"

namespace bd::app {

void App::settings_changed(const std::vector<std::string>& keys, bool by_player) {
  if (keys.empty()) return;
  if (by_player) ui::recommended::chosen_by_player(settings, keys);
  for (const std::string& key : keys) {
    log::info("settings", key + " = " + settings.value(key));
    if (key == ui::key::kProgramLanguage) i18n::set_language(ui::program_language(settings));
    if (key == ui::key::kReduceAnimations) apply_motion_setting(settings);
  }
  if (settings_path.empty()) return;
  if (Status saved = settings.save(settings_path); !saved) log::warning("settings", saved.error().message);
}

void apply_motion_setting(const platform::Settings& settings) {
  // The computer's own wish is asked once: it does not change while the
  // program runs, as a rule.
  static const bool system_less = system_prefers_less_motion();
  const bool reduced = settings.toggle(ui::key::kReduceAnimations) || system_less;
  if (reduced != ui::motion::reduced() || system_less)
    log::info("settings", std::string("animations ") + (reduced ? "reduced" : "shown") +
                              (system_less ? " (the computer is set to show fewer)" : ""));
  ui::motion::set_reduced(reduced);
}

const ui::Machine& App::machine() {
  if (!machine_found) machine_found = describe_machine(window, gpu);
  return *machine_found;
}

void App::set_setting(std::string_view key, std::string_view value) {
  if (Status s = settings.set(key, value); !s) {
    log::warning("settings", s.error().message);
    return;
  }
  settings_changed({std::string(key)});
}

void complain(SDL_Window* window, const std::string& message) {
  std::fprintf(stderr, "%s\n", message.c_str());
  log::error("message", message);
  SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Silver Dawn", message.c_str(), window);
}

void open_folder(const std::filesystem::path& folder) {
  std::error_code ec;
  std::filesystem::create_directories(folder, ec);
  std::string url = "file:///" + utf8(folder);
  for (char& c : url)
    if (c == '\\') c = '/';
  // "file:////home" is read as a network share on some systems.
  if (url.rfind("file:////", 0) == 0) url.erase(7, 1);
  if (!SDL_OpenURL(url.c_str())) log::warning("app", std::string("cannot open the folder: ") + SDL_GetError());
}

std::filesystem::path music_folder(const std::filesystem::path& user_data) {
  return user_data.empty() ? std::filesystem::path() : user_data / "music";
}

std::filesystem::path frame_log_path() {
  const char* base = SDL_GetBasePath();
  return from_utf8(base != nullptr ? base : "") / "silver-dawn-frames.csv";
}

std::filesystem::path perf_report_path() {
  const char* base = SDL_GetBasePath();
  return from_utf8(base != nullptr ? base : "") / "silver-dawn-performance.json";
}

void report_problem(const App& app) {
  const std::string url = ui::problem_report_url(app.report);
  log::info("app", "report a problem: " + url);
  if (!SDL_OpenURL(url.c_str())) {
    log::warning("app", std::string("cannot open the browser: ") + SDL_GetError());
    complain(app.window, "The browser could not be opened. Please report the problem at\n" +
                             std::string(ui::kNewIssueUrl) + "\nand attach the log.");
  }
  if (const std::filesystem::path file = log::file_path(); !file.empty()) open_folder(file.parent_path());
}

}  // namespace bd::app
