// Per-user storage locations. Extracted and cached game data lives here, never
// next to the executable and never inside the source tree.
#pragma once

#include <filesystem>

#include "core/result.h"

namespace bd::platform {

// Directory for user data owned by Silver Dawn:
//   Windows: %LOCALAPPDATA%\SilverDawn
//   macOS:   ~/Library/Application Support/SilverDawn
//   other:   $XDG_DATA_HOME/silver-dawn, or ~/.local/share/silver-dawn  (Silver Dawn: apart from Bright Dawn)
// A test install (Silver Dawn, for the developer's own test builds): with a
// file portable.txt next to the program, its folder "user data" beside it
// instead, so that the test build keeps its settings and saves apart from an
// installed release.
// The directory is not created by this call.
Result<std::filesystem::path> user_data_dir();

// The running program's own file.
Result<std::filesystem::path> executable_path();

}  // namespace bd::platform
