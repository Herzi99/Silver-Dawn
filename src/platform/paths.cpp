#if defined(_MSC_VER)
#define _CRT_SECURE_NO_WARNINGS  // std::getenv is used read-only here.
#endif

#include "platform/paths.h"

#include <cstdlib>
#include <string>
#include <system_error>
#include <vector>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#endif

namespace bd::platform {
namespace {

std::filesystem::path env_path(const char* name) {
  const char* value = std::getenv(name);
  if (value == nullptr || *value == '\0') return {};
  return std::filesystem::path(value);
}

}  // namespace

Result<std::filesystem::path> user_data_dir() {
  if (Result<std::filesystem::path> exe = executable_path(); exe) {
    std::error_code error;
    const std::filesystem::path folder = exe.value().parent_path();
    if (std::filesystem::is_regular_file(folder / "portable.txt", error)) return folder / "user data";
  }
#if defined(_WIN32)
  if (auto base = env_path("LOCALAPPDATA"); !base.empty()) return base / "SilverDawn";
  return Error{ErrorCode::Io, "LOCALAPPDATA is not set; cannot locate the user data directory"};
#elif defined(__APPLE__)
  if (auto home = env_path("HOME"); !home.empty())
    return home / "Library" / "Application Support" / "SilverDawn";
  return Error{ErrorCode::Io, "HOME is not set; cannot locate the user data directory"};
#else
  if (auto xdg = env_path("XDG_DATA_HOME"); !xdg.empty() && xdg.is_absolute())
    return xdg / "silver-dawn";
  if (auto home = env_path("HOME"); !home.empty()) return home / ".local" / "share" / "silver-dawn";
  return Error{ErrorCode::Io,
               "neither XDG_DATA_HOME nor HOME is set; cannot locate the user data directory"};
#endif
}

Result<std::filesystem::path> executable_path() {
#if defined(_WIN32)
  std::vector<wchar_t> buffer(MAX_PATH);
  for (;;) {
    const DWORD n = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
    if (n == 0) return Error{ErrorCode::Io, "the program's own path is not known"};
    if (n < buffer.size()) return std::filesystem::path(std::wstring(buffer.data(), n));
    if (buffer.size() >= 32768) return Error{ErrorCode::Io, "the program's own path is too long"};
    buffer.resize(buffer.size() * 2);
  }
#elif defined(__APPLE__)
  std::uint32_t size = 0;
  _NSGetExecutablePath(nullptr, &size);
  std::vector<char> buffer(size + 1);
  if (_NSGetExecutablePath(buffer.data(), &size) != 0)
    return Error{ErrorCode::Io, "the program's own path is not known"};
  std::error_code ec;
  const std::filesystem::path real = std::filesystem::canonical(buffer.data(), ec);
  return ec ? std::filesystem::path(buffer.data()) : real;
#else
  std::error_code ec;
  const std::filesystem::path path = std::filesystem::read_symlink("/proc/self/exe", ec);
  if (ec) return Error{ErrorCode::Io, "the program's own path is not known: " + ec.message()};
  return path;
#endif
}

std::optional<std::filesystem::path> appimage_file_of(const std::filesystem::path& program, const char* appimage,
                                                      const char* appdir) {
  if (appimage == nullptr || *appimage == '\0' || appdir == nullptr || *appdir == '\0') return std::nullopt;
  const std::filesystem::path file(appimage), folder(appdir);
  if (!file.is_absolute() || !folder.is_absolute() || program.empty()) return std::nullopt;
  // The program in the mounted folder: each part of the folder's path is the
  // start of the program's.
  const std::filesystem::path inside = program.lexically_normal(), mount = folder.lexically_normal();
  auto p = inside.begin();
  for (auto m = mount.begin(); m != mount.end(); ++m, ++p) {
    if (m->empty()) continue;  // The empty last part of a folder named with a slash at its end.
    if (p == inside.end() || *p != *m) return std::nullopt;
  }
  if (p == inside.end()) return std::nullopt;
  std::error_code ec;
  if (!std::filesystem::is_regular_file(file, ec)) return std::nullopt;
  return file.lexically_normal();
}

std::optional<std::filesystem::path> appimage_file() {
#if defined(_WIN32) || defined(__APPLE__)
  return std::nullopt;
#else
  const Result<std::filesystem::path> program = executable_path();
  if (!program) return std::nullopt;
  return appimage_file_of(program.value(), std::getenv("APPIMAGE"), std::getenv("APPDIR"));
#endif
}

}  // namespace bd::platform
