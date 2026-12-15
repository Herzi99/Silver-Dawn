#include "app/build_tools.h"

#include <SDL3/SDL.h>

#include <cstdio>
#include <system_error>

#include "app/child_process.h"
#include "core/checksum.h"
#include "game_library_host.h"
#include "ui/build_progress.h"

namespace bd::app {

namespace {

bool is_builder(const std::filesystem::path& folder) {
  std::error_code ec;
  return std::filesystem::is_regular_file(folder / "tools" / "gamebuilder" / "build_game.py", ec) &&
         std::filesystem::is_regular_file(folder / "tools" / "translator" / "translate_game.py", ec) &&
         std::filesystem::is_regular_file(folder / "src" / "runtime" / "game_library_glue.cpp", ec);
}

FoundTool find_tool(const std::vector<std::vector<std::string>>& candidates, std::array<int, 3> least,
                    const char* name) {
  FoundTool best;
  best.problem = std::string(name) + " was not found";
  for (const std::vector<std::string>& command : candidates) {
    std::vector<std::string> ask = command;
    ask.emplace_back("--version");
    const ProgramOutput out = run_program(ask, 10000);
    if (!out.started || (ChildProcess::kExitCodeKnown && out.exit_code != 0)) continue;
    const auto version = ui::version_in(out.output);
    if (!version) continue;
    std::string text = std::to_string((*version)[0]) + "." + std::to_string((*version)[1]) + "." +
                       std::to_string((*version)[2]);
    if (*version < least) {
      best.problem = std::string(name) + " " + text + " was found; " + std::to_string(least[0]) + "." +
                     std::to_string(least[1]) + " or later is needed";
      continue;
    }
    best.found = true;
    best.command = command;
    best.version = text;
    best.problem.clear();
    return best;
  }
  return best;
}

}  // namespace

std::string utf8(const std::filesystem::path& path) {
  const std::u8string s = path.u8string();
  return std::string(s.begin(), s.end());
}

std::filesystem::path from_utf8(const std::string& text) {
  return std::filesystem::path(std::u8string(text.begin(), text.end()));
}

std::optional<std::filesystem::path> find_builder() {
  const char* base_text = SDL_GetBasePath();
  if (base_text == nullptr) return std::nullopt;
  const std::filesystem::path base = from_utf8(base_text);
  if (is_builder(base / "builder")) return base / "builder";
  // A build of the source tree: the program is in the build folder, which
  // is in the source tree or next to it.
  std::filesystem::path folder = base;
  for (int up = 0; up < 4 && folder.has_parent_path(); ++up) {
    if (is_builder(folder)) return folder;
    const std::filesystem::path parent = folder.parent_path();
    if (parent == folder) break;
    folder = parent;
  }
  return std::nullopt;
}

FoundTool find_python() {
#if defined(_WIN32)
  // The Python launcher first: "python" may be the Store's placeholder.
  return find_tool({{"py", "-3"}, {"python"}, {"python3"}}, {3, 10, 0}, "Python");
#else
  return find_tool({{"python3"}, {"python"}}, {3, 10, 0}, "Python");
#endif
}

std::optional<Download> python_download() {
#if defined(_WIN32) && (defined(_M_X64) || defined(__x86_64__))
  return Download{"Python 3.13.16",
                  "https://api.nuget.org/v3-flatcontainer/python/3.13.16/python.3.13.16.nupkg",
                  "95fad176338f1d6a799e45946488063f4aa61764e6cff2f132ddeffbf7a04c34",
                  14817881,
                  "tools",
                  "tools/python.exe"};
#else
  return std::nullopt;
#endif
}

std::filesystem::path game_library_path(const std::filesystem::path& user_data) {
  return user_data / "game" / runtime::GameLibrary::file_name();
}

std::uint32_t program_code_id(const nds::Program& program) {
  std::vector<std::uint8_t> all(program.arm9.begin(), program.arm9.end());
  for (const nds::OverlayCode& o : program.overlays) {
    const std::uint32_t head[2] = {static_cast<std::uint32_t>(o.id), o.load_address};
    for (const std::uint32_t v : head)
      for (int b = 0; b < 4; ++b) all.push_back(static_cast<std::uint8_t>(v >> (8 * b)));
    all.insert(all.end(), o.image.begin(), o.image.end());
  }
  return crc32(ByteSpan(all.data(), all.size()));
}

bool is_release_code(std::uint32_t code_id) { return code_id == kReleaseCode; }

std::string code_variant(std::uint32_t code_id) {
  if (is_release_code(code_id)) return {};
  char text[16];
  std::snprintf(text, sizeof text, "%08x", static_cast<unsigned>(code_id));
  return text;
}

std::filesystem::path game_library_build_path(const std::filesystem::path& user_data, std::uint32_t code_id) {
  const std::string variant = code_variant(code_id);
  if (variant.empty()) return game_library_path(user_data);
  return user_data / "game" / variant / runtime::GameLibrary::file_name();
}

std::string save_file_name(std::string_view game_code, std::uint32_t code_id) {
  const std::string variant = code_variant(code_id);
  return std::string(game_code) + (variant.empty() ? "" : "-" + variant) + ".sav";
}

std::filesystem::path game_library_path(const std::filesystem::path& user_data, std::uint32_t code_id) {
  const std::string variant = code_variant(code_id);
  if (!variant.empty()) {
    std::error_code ec;
    const std::filesystem::path own = user_data / "game" / variant / runtime::GameLibrary::file_name();
    if (std::filesystem::is_regular_file(own, ec)) return own;
  }
  return game_library_path(user_data);
}

}  // namespace bd::app
