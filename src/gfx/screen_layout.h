// Where the DS's two screens go in a window, and where a point of the window
// falls on the touch screen.
//
// The screens are 256 by 192 pixels each. They are shown one above the other
// (as on the console) or side by side, with an optional gap between them in
// DS pixels, which is scaled with the screens, or the touch screen alone.
// Either screen can be put first. What is shown is centred in the window
// and scaled:
// - by whole numbers (every DS pixel the same size on screen), the largest
//   that fits; when not even one fits, as by Fit;
// - or to fill as much of the window as the screens' shape allows (Fit).
//
// With the graphics hardware's widescreen (app/hardware_3d.h), one screen,
// the one with the 3D scene, is wider (LayoutOptions::wide_width DS pixels
// across: 342 at 16:9, 308 at 16:10), its 256 columns in the middle; the other stays 4:3, and in a
// stack it is centred over or under the wide one. Both are wide where the
// 3D goes to each in turn and each shows it (the title).
//
// Nothing here knows about a window system: sizes are in window pixels.
#pragma once

#include <optional>
#include <vector>

namespace bd::gfx {

inline constexpr int kScreenWidth = 256, kScreenHeight = 192;

// BottomOnly: the touch screen alone; the top screen is not shown (its
// rectangle has no area), and the gap and which is first do not matter.
// MainScreen (Silver Dawn, for a PC monitor): the touch screen, where Dark
// Dawn shows its 3D field and its menus, fills the window as BottomOnly
// does, and the top screen (map, status) is a small picture over its top
// edge (in the middle, or at the left or right: LayoutOptions::
// top_overlay_at), kTopOverlayShare of the window's height, or not shown
// when LayoutOptions::top_overlay is off. The gap and which is first do not
// matter. A point on the top screen's picture is not a touch.
// StackedMain (Silver Dawn): one above the other as on the console, the top
// screen at kStackedTopScale of the touch screen's size (a third of the
// height to its two thirds), so that the touch screen, the field's, is large
// on a wide monitor. Which is first does not matter.
// SideColumn (Silver Dawn, for a wide monitor): the touch screen at the
// window's full height on the right, the top screen in a column at its left,
// at the column's top, kSideColumnShare of the height high; below it the
// rest of the column is free (ScreenLayout::panel). With the touch screen
// 16:9 wide, the pair is about 21:9. Filling the window (Scaling::Fit), the
// touch screen is at the window's full height where the column can be
// kSideColumnLeast of the DS's width or more, and the column takes the
// width it leaves, so that there are no bars: wider, the top screen keeps
// its size, in the column's middle, and the panel grows with the column;
// narrower, the top screen is as wide as the column, at 4:3.
enum class Arrangement { Stacked, SideBySide, BottomOnly, MainScreen, StackedMain, SideColumn };
inline constexpr double kTopOverlayShare = 0.3;
inline constexpr double kSideColumnShare = 0.4;
inline constexpr double kSideColumnLeast = 0.25;
inline constexpr double kStackedTopScale = 0.5;
enum class Scaling { WholeNumbers, Fit };

struct LayoutOptions {
  Arrangement arrangement = Arrangement::Stacked;
  Scaling scaling = Scaling::WholeNumbers;
  int gap = 0;                // DS pixels between the screens; 0 or more.
  bool bottom_first = false;  // The touch screen above (or left of) the other.
  bool top_overlay = true;    // MainScreen: the top screen shown over the touch screen's top edge,
  int top_overlay_at = 0;     // in the middle (0), at the left (-1) or at the right (1).
  // MainScreen (Silver Dawn): the touch screen shows neither the field nor
  // a battle now (the name entry, the menus), where the top screen's picture
  // would cover what is touched: it goes beside the touch screen where the
  // window has room for it at half its size or more, else the two are laid
  // out as StackedMain.
  bool bottom_2d = false;
  bool stretch_2d = false;    // On a wide screen, a picture of the DS's width (2D menus) stretched across it.
  int wide_screen = -1;       // The screen shown wide: 0 the top, 1 the touch screen, 2 both, -1 neither.
  // A wide screen's width in DS pixels, at the DS's 192 lines
  // (nds::WideAspect::ds_width(): 342 at 16:9, 308 at 16:10).
  double wide_width = kScreenWidth;
  // Silver Dawn, Automatic widescreen (fill_side): filling the window
  // (Scaling::Fit), a wide touch screen is made wider by what its whole DS
  // pixels leave of the window's width, up to a DS pixel at each side, so
  // that it meets the window's edges (or the column's) exactly.
  bool fill_width = false;
};

struct Rect {
  double x = 0, y = 0, w = 0, h = 0;
};

struct ScreenLayout {
  Rect top, bottom;  // The console's top screen and its touch screen.
  double scale = 0;  // Window pixels per DS pixel.
  // Whether each is wide (wide_width across, the DS's screen in the middle).
  bool top_wide = false, bottom_wide = false;
  double wide_width = kScreenWidth;  // LayoutOptions::wide_width.
  bool top_over_bottom = false;      // The top screen is drawn over the touch screen (MainScreen).
  bool stretch_2d = false;           // LayoutOptions::stretch_2d.
  bool bottom_stretched = false;     // Set as drawn: the touch screen's 2D picture is stretched across it now.
  Rect panel;                        // SideColumn: the column's free part, below the top screen.

};

struct Point {
  int x = 0, y = 0;
};

// The screens' places in a window of `width` by `height` pixels. A window
// with no area gets screens with no area.
ScreenLayout lay_out(int width, int height, const LayoutOptions& options);

// Silver Dawn, Automatic widescreen: the side, in whole DS pixels, by which
// the touch screen is made wider than the DS's at each side so that the
// arrangement fills a window of `width` by `height` pixels: the touch
// screen's height is the window's (or its share of it in a stack), and it
// takes the width the arrangement leaves it (all of it alone; beside the
// other screen or the column, the rest), at the scale the window is filled
// at (by whole numbers: the largest whole scale of the height). Rounded
// down (LayoutOptions::fill_width makes up the rest), and from 0 (the DS's
// 4:3, where the window is narrower than that) to `most` (the widest the
// widescreen draws; past it there are bars at the sides, but in the side
// column, which takes them). `options.wide_width` does not matter.
int fill_side(int width, int height, const LayoutOptions& options, int most);

// The window size that shows the screens at `scale` (1 or more) with no
// border.
Point window_size(int scale, const LayoutOptions& options);

// How a screen's pixels are scaled to the window.
enum class ScreenFilter {
  // Each DS pixel a sharp block, with the boundary between two blocks mixed
  // over one window pixel where it falls inside one: no block wider than
  // another, and no blur. The screen's picture (the console's, or the
  // graphics hardware's at N times the resolution) is enlarged without
  // smoothing to a whole multiple of itself (enlarge_factor), then smoothed
  // (bilinear) to the window. At whole-number sizes it is the same as Sharp.
  SharpSmoothEdges,
  Smooth,  // Bilinear from the screen's own pixels: soft throughout.
  Sharp,   // Nearest: each DS pixel a block, some a pixel wider at sizes that are not whole numbers
           // (as melonDS shows the screens with its filter off).
};

// The whole multiple of the screen's size to enlarge it to before
// smoothing it to `scale` window pixels per DS pixel: the smallest that is
// at least the scale, so that the smoothing only ever shrinks, by less than
// half; 1 when the scale is below 1. No larger than a texture of
// `largest_texture` pixels across allows (and never below 1).
int prescale_factor(double scale, int largest_texture);

// The pixels per DS pixel a screen's picture, made at `made_at` pixels per
// DS pixel (1 for the console's own picture, N for the graphics hardware's
// at N times the resolution), is enlarged to without smoothing before the
// window shows it at `scale` window pixels per DS pixel with `filter`
// (smoothed but for Sharp). `made_at` when it is not enlarged.
int enlarge_factor(ScreenFilter filter, double scale, int largest_texture, int made_at);

// The rim light beside a picture of the DS's size on a wide screen (one
// that cannot be widened: a 4:3 picture in the wide place), as a video
// site's ambient light: a little of the picture's colour near each edge,
// blurred far past any detail (the caller samples a picture a few texels
// across), spilt onto the black and fading out to the screen's edge. Each
// side is kRimStrips quads from the picture's edge (inner) to the screen's
// (outer); u the picture's edge (0 at the left, 1 at the right), v down
// it; `light` what the colour is multiplied by: kRimNearLight at the
// picture, then down as the square of what is left of the side, to 0.
// Nothing where the picture fills the screen.
struct RimCorner {
  double x = 0, y = 0, u = 0, v = 0, light = 0;
};
struct RimSide {
  RimCorner inner_top, inner_bottom, outer_top, outer_bottom;
};
inline constexpr int kRimStrips = 8;
inline constexpr double kRimNearLight = 0.55;
double rim_fade(double past);  // The light at `past` (0 at the picture to 1 at the screen's edge).
std::vector<RimSide> rim_light(const Rect& screen, const Rect& picture);

// A place on a wide touch screen where the picture shows something moved
// across (the widescreen HUD, nds::HudPlan::touches): x0 up to x1 and y0
// up to y1 in DS pixels from the DS screen's left edge (less than 0 at the
// left side); a touch there is at x - dx on the DS's screen.
struct TouchMove {
  int x0 = 0, y0 = 0, x1 = 0, y1 = 0, dx = 0;
};

// The touch screen pixel (0-255 across, 0-191 down) under a point of the
// window, or nothing when the point is not on the touch screen. On a wide
// touch screen, its 256 columns in the middle are the DS's, and a place in
// `moves` is the DS's where its element came from.
std::optional<Point> touch_point(const ScreenLayout& layout, double x, double y,
                                 const std::vector<TouchMove>& moves = {});
// A touch at x, y on a wide touch screen (DS pixels, x from the DS screen's
// left edge): on the DS's screen, through `moves`; nothing at the sides
// where nothing was moved.
std::optional<Point> wide_touch(double x, double y, const std::vector<TouchMove>& moves);

// Whether a window made full screen is not as it should be: smaller than
// its display (in the system's units, a pixel or two allowed for rounding),
// or drawn at another size than it has in pixels (the renderer's output
// left at an earlier size). Sizes of 0 are not known and count as right.
bool fullscreen_wrong(int window_w, int window_h, int display_w, int display_h, int pixels_w, int pixels_h,
                      int output_w, int output_h);

}  // namespace bd::gfx
