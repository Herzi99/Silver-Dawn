// Game profiles (Silver Dawn): settings for one game or mod, kept in a
// file "profiles/<name of the ROM>.txt" in the user data folder, as lines
// of "key = value" (as the settings file; "#" starts a comment). They are
// used while that game is played, as a command line value is: for the run,
// not saved. A value given on the command line wins over the profile's.
#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "platform/settings.h"

namespace bd::ui {

// The profile of the game at `rom` (a file or a folder).
std::filesystem::path profile_file(const std::filesystem::path& user_data, const std::filesystem::path& rom);

// Applies the profile's lines for the run. The keys set go to `applied`; what
// was wrong (a line each) is returned, the rest is taken.
std::vector<std::string> apply_profile_text(platform::Settings& settings, std::string_view text,
                                            std::vector<std::string>& applied);

}  // namespace bd::ui
