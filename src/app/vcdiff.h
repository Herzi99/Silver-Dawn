// Applying a VCDIFF patch (.xdelta), as Silver Dusk's town builder writes
// them: RFC 3284 windows with the default code table, ADD and COPY
// instructions, and xdelta3's Adler-32 of every window, so that a patch for
// another ROM is refused instead of giving a broken game.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace bd::app {

// The patched bytes, or false with `error` saying why not.
bool apply_vcdiff(const std::vector<std::uint8_t>& source, const std::vector<std::uint8_t>& patch,
                  std::vector<std::uint8_t>& out, std::string& error);

}  // namespace bd::app
