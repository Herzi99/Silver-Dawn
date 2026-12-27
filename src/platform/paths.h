// Per-user storage locations. Extracted and cached game data lives here, never
// next to the executable and never inside the source tree.
#pragma once

#include <filesystem>
#include <optional>

#include "core/result.h"

namespace bd::platform {

// Directory for user data owned by Silver Dawn:
//   Windows: %LOCALAPPDATA%\SilverDawn
//   macOS:   ~/Library/Application Support/SilverDawn
//   other:   $XDG_DATA_HOME/silver-dawn, or ~/.local/share/silver-dawn  (Silver Dawn: apart from Bright Dawn)
// A test install (Silver Dawn, for the developer's own test builds): with a
// file portable.txt next to the program, its folder "user data" beside it
// instead, so that the test build keeps its settings and saves apart from an
// installed release. An AppImage has no portable.txt in it (the program's
// folder is its read-only image): it always uses the folder above.
// The directory is not created by this call.
Result<std::filesystem::path> user_data_dir();

// The running program's own file. In an AppImage, the file in its mounted,
// read-only image (see appimage_file).
Result<std::filesystem::path> executable_path();

// Started from an AppImage (the Linux package of one file): the AppImage's
// own file, which an update replaces; nothing otherwise. The AppImage's
// runtime mounts the image read-only, names its folder in APPDIR and the
// AppImage in APPIMAGE, and starts the program in it: only a program inside
// APPDIR is taken to be the AppImage's, so that a program started by
// another AppImage (which hands these on) is not.
std::optional<std::filesystem::path> appimage_file();
// The same from the values given: the program's file, APPIMAGE and APPDIR
// (null when not set).
std::optional<std::filesystem::path> appimage_file_of(const std::filesystem::path& program, const char* appimage,
                                                      const char* appdir);

}  // namespace bd::platform
