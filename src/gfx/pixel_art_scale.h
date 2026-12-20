// Smooth pixel art (Silver Dawn, Screen filtering): the DS's 2D pictures
// (text, menus, icons, sprites) made larger with their diagonal and
// shallow edges drawn as lines, not as stairs, and every straight edge kept
// sharp.
//
// The way of xBR (level 2) by Hyllian (MIT licence; see
// third_party/xbr/NOTICE.txt), written anew here: for each corner of each pixel,
// its neighbours decide whether an edge runs across that corner (at 45
// degrees, or at half or twice that slope); where one does, the part of the
// pixel past the edge's line takes the colour of the neighbour beyond it,
// mixed over one output pixel along the line so that it is smooth but not
// soft. Nothing new is made: every output pixel is a source pixel's colour
// or a mix of two neighbours'. Pixels whose four neighbours are the same
// as themselves stay as they are.
//
// shaders/compose.frag does the same on the graphics hardware for its
// pictures (smooth_2d()), at any scale; this one is the processor's, at a
// whole multiple of the DS's size, for the screens it draws (the processor
// drawing the 3D, or the system's own renderer) and for the tests.
#pragma once

#include <cstdint>
#include <vector>

namespace bd::gfx::pixel_art {

// The corners' edges of each pixel: four bits a corner (corner c at bits 4c
// to 4c + 3), the corners in the order bottom right, bottom left, top
// right, top left (kCorners). kEdge45: an edge cuts the corner at 45
// degrees; kShallow: at half that slope (along the row); kSteep: at twice
// it (along the column); kTakesSide: the colour past the edge is the
// neighbour beside (across the row), else the one below or above.
inline constexpr std::uint32_t kEdge45 = 1, kShallow = 2, kSteep = 4, kTakesSide = 8;
struct Corner {
  int x, y;  // The direction to the corner: 1 right or down, -1 left or up.
};
inline constexpr Corner kCorners[4] = {{1, 1}, {-1, 1}, {1, -1}, {-1, -1}};

// For pixels as four bytes each (red, green, blue, alpha in memory order),
// `width` by `height`: each one's corners, as above. Past the picture's
// edges its edge pixels go on.
std::vector<std::uint16_t> corners(const std::uint32_t* pixels, int width, int height);

// The picture made `factor` times as large each way (1 to 8), as above.
std::vector<std::uint32_t> scaled(const std::uint32_t* pixels, int width, int height, int factor);

// How different two colours (four bytes each) look: the difference of
// their luma, and less of the differences of their colour (as xBR weighs
// them), and of their alpha, in steps of 255; the same colours are 0.
float difference(std::uint32_t a, std::uint32_t b);
// Taken as the same colour: less apart than one step of the DS's five bits
// in any part.
inline constexpr float kSame = 1.0f;

}  // namespace bd::gfx::pixel_art
