// The parts of the window that do not need a window: where the screens go,
// how their colours are passed on, the default bindings and frame pacing.
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <map>
#include <set>
#include <utility>
#include <vector>

#include "gfx/screen_image.h"
#include "gfx/screen_layout.h"
#include "input/bindings.h"
#include "nds/wide_aspect.h"
#include "platform/frame_clock.h"
#include "platform/paths.h"
#include "test.h"

namespace {

bool same(const bd::gfx::Rect& r, double x, double y, double w, double h) {
  return r.x == x && r.y == y && r.w == w && r.h == h;
}

}  // namespace

TEST(layout_stacks_the_screens_at_the_largest_whole_scale) {
  using namespace bd::gfx;
  const ScreenLayout exact = lay_out(256, 384, {});
  CHECK(exact.scale == 1);
  CHECK(same(exact.top, 0, 0, 256, 192));
  CHECK(same(exact.bottom, 0, 192, 256, 192));
  // 800 by 600 fits 1.5625 times: once, centred.
  const ScreenLayout centred = lay_out(800, 600, {});
  CHECK(centred.scale == 1);
  CHECK(same(centred.top, 272, 108, 256, 192));
  CHECK(same(centred.bottom, 272, 300, 256, 192));
}

TEST(layout_can_fill_the_window_as_far_as_the_shape_allows) {
  using namespace bd::gfx;
  LayoutOptions options;
  options.scaling = Scaling::Fit;
  const ScreenLayout layout = lay_out(800, 600, options);
  CHECK(layout.scale == 1.5625);
  CHECK(same(layout.top, 200, 0, 400, 300));
  CHECK(same(layout.bottom, 200, 300, 400, 300));
}

TEST(layout_puts_the_screens_side_by_side_with_a_scaled_gap) {
  using namespace bd::gfx;
  LayoutOptions options;
  options.arrangement = Arrangement::SideBySide;
  options.gap = 16;
  const ScreenLayout layout = lay_out(1056, 384, options);
  CHECK(layout.scale == 2);
  CHECK(same(layout.top, 0, 0, 512, 384));
  CHECK(same(layout.bottom, 544, 0, 512, 384));
  CHECK(window_size(2, options).x == 1056 && window_size(2, options).y == 384);
}

TEST(layout_can_put_the_touch_screen_first) {
  using namespace bd::gfx;
  LayoutOptions options;
  options.bottom_first = true;
  const ScreenLayout layout = lay_out(256, 384, options);
  CHECK(same(layout.bottom, 0, 0, 256, 192));
  CHECK(same(layout.top, 0, 192, 256, 192));
}

TEST(layout_shows_the_touch_screen_alone) {
  using namespace bd::gfx;
  LayoutOptions options;
  options.arrangement = Arrangement::BottomOnly;
  options.gap = 40;            // Neither the gap
  options.bottom_first = true;  // nor which is first matters.
  // Whole numbers: three times in 800 by 600, centred; the top screen has
  // no area.
  const ScreenLayout layout = lay_out(800, 600, options);
  CHECK(layout.scale == 3);
  CHECK(same(layout.bottom, 16, 12, 768, 576));
  CHECK(layout.top.w == 0 && layout.top.h == 0);
  CHECK(window_size(2, options).x == 512 && window_size(2, options).y == 384);
  // Filling the window: as large as its shape allows.
  options.scaling = Scaling::Fit;
  const ScreenLayout filled = lay_out(1000, 600, options);
  CHECK(filled.scale == 600.0 / 192);
  CHECK(same(filled.bottom, 100, 0, 800, 600));
  // Smaller than the screen: shrunk.
  options.scaling = Scaling::WholeNumbers;
  CHECK(lay_out(128, 96, options).scale == 0.5);
}

TEST(touch_maps_onto_the_touch_screen_alone) {
  using namespace bd::gfx;
  LayoutOptions options;
  options.arrangement = Arrangement::BottomOnly;
  const ScreenLayout layout = lay_out(800, 600, options);  // At (16, 12), three times the size.
  const auto at = [&](double x, double y) { return touch_point(layout, x, y); };
  CHECK(at(16, 12).has_value() && at(16, 12)->x == 0 && at(16, 12)->y == 0);
  CHECK(at(400, 300)->x == 128 && at(400, 300)->y == 96);
  CHECK(at(16 + 767.9, 12 + 575.9)->x == 255 && at(16 + 767.9, 12 + 575.9)->y == 191);
  CHECK(at(16 + 3 * 10 + 1, 12 + 3 * 20 + 2)->x == 10 && at(16 + 3 * 10 + 1, 12 + 3 * 20 + 2)->y == 20);
  // The border round it is not the touch screen, and neither is where the
  // top screen would be.
  CHECK(!at(15, 300).has_value() && !at(400, 11).has_value() && !at(784, 300).has_value() && !at(400, 588).has_value());
  // Filling a wide window.
  options.scaling = Scaling::Fit;
  const ScreenLayout wide = lay_out(1000, 600, options);
  CHECK(touch_point(wide, 100, 0)->x == 0 && touch_point(wide, 899, 599)->x == 255 && touch_point(wide, 899, 599)->y == 191);
  CHECK(!touch_point(wide, 99, 300).has_value() && !touch_point(wide, 900, 300).has_value());
}

TEST(layout_shrinks_the_screens_when_not_even_one_whole_scale_fits) {
  using namespace bd::gfx;
  const ScreenLayout small = lay_out(128, 192, {});
  CHECK(small.scale == 0.5);
  CHECK(same(small.top, 0, 0, 128, 96));
  CHECK(same(small.bottom, 0, 96, 128, 96));
  const ScreenLayout none = lay_out(0, 384, {});
  CHECK(none.scale == 0 && none.bottom.w == 0);
  CHECK(!touch_point(none, 0, 0).has_value());
}

TEST(layout_gives_the_window_size_for_a_scale) {
  using namespace bd::gfx;
  CHECK(window_size(3, {}).x == 768 && window_size(3, {}).y == 1152);
  // Less than one is taken as one.
  CHECK(window_size(0, {}).x == 256 && window_size(0, {}).y == 384);
}

TEST(layout_finds_the_touch_screen_pixel_under_a_point) {
  using namespace bd::gfx;
  const ScreenLayout one = lay_out(256, 384, {});
  const auto corner = touch_point(one, 10, 192);
  CHECK(corner.has_value() && corner->x == 10 && corner->y == 0);
  const auto last = touch_point(one, 255.9, 383.9);
  CHECK(last.has_value() && last->x == 255 && last->y == 191);
  // The top screen, and outside both, are not the touch screen.
  CHECK(!touch_point(one, 10, 191.9).has_value());
  CHECK(!touch_point(one, 256, 200).has_value());
  CHECK(!touch_point(one, 10, 384).has_value());
  // Twice the size: two window pixels to a touch screen pixel.
  const ScreenLayout two = lay_out(512, 768, {});
  const auto middle = touch_point(two, 100, 384 + 50);
  CHECK(middle.has_value() && middle->x == 50 && middle->y == 25);
  const auto end = touch_point(two, 511, 767);
  CHECK(end.has_value() && end->x == 255 && end->y == 191);
}

TEST(layout_makes_one_screen_wide_and_centres_the_other) {
  using namespace bd::gfx;
  // Widescreen on the touch screen, at 3 times: 1026 by 576 (16:9, 342 DS
  // pixels: a whole number at each side) under the top screen's 768 by
  // 576, which is centred over it.
  LayoutOptions options;
  options.wide_screen = 1;
  options.wide_width = bd::nds::kWide16x9.ds_width();
  CHECK(window_size(3, options).x == 1026 && window_size(3, options).y == 1152);
  const ScreenLayout stacked = lay_out(1026, 1152, options);
  CHECK(stacked.scale == 3 && stacked.bottom_wide && !stacked.top_wide);
  CHECK(same(stacked.top, 129, 0, 768, 576));
  CHECK(same(stacked.bottom, 0, 576, 1026, 576));
  // Side by side, the top screen wide.
  options.arrangement = Arrangement::SideBySide;
  options.wide_screen = 0;
  CHECK(window_size(3, options).x == 1794 && window_size(3, options).y == 576);
  const ScreenLayout beside = lay_out(1794, 576, options);
  CHECK(beside.top_wide && !beside.bottom_wide);
  CHECK(same(beside.top, 0, 0, 1026, 576));
  CHECK(same(beside.bottom, 1026, 0, 768, 576));
  // The touch screen alone, wide.
  options.arrangement = Arrangement::BottomOnly;
  options.wide_screen = 1;
  CHECK(window_size(3, options).x == 1026 && window_size(3, options).y == 576);
  CHECK(same(lay_out(1026, 576, options).bottom, 0, 0, 1026, 576));
  // The top screen wide, with the touch screen alone shown: 4:3.
  options.wide_screen = 0;
  const ScreenLayout alone = lay_out(1026, 576, options);
  CHECK(!alone.top_wide && !alone.bottom_wide && same(alone.bottom, 129, 0, 768, 576));
  // At 4x a wide screen is 1368 pixels across: a window of 1368 is 4x, one
  // a pixel narrower 3x.
  options.arrangement = Arrangement::Stacked;
  options.wide_screen = 1;
  CHECK(window_size(4, options).x == 1368);
  CHECK(lay_out(1368, 1536, options).scale == 4);
  CHECK(lay_out(1367, 1536, options).scale == 3);
}

TEST(layout_makes_a_16_10_screen) {
  using namespace bd::gfx;
  // 16:10 on the touch screen: 308 DS pixels across (26 at each side), 924
  // at 3 times, under the top screen's 768, which is centred over it.
  LayoutOptions options;
  options.wide_screen = 1;
  options.wide_width = bd::nds::kWide16x10.ds_width();
  CHECK(window_size(3, options).x == 924 && window_size(3, options).y == 1152);
  const ScreenLayout stacked = lay_out(924, 1152, options);
  CHECK(stacked.scale == 3 && stacked.bottom_wide && !stacked.top_wide);
  CHECK(same(stacked.bottom, 0, 576, 924, 576) && same(stacked.top, 78, 0, 768, 576));
  CHECK(stacked.wide_width == 308);
  // At every scale the window is the whole scale.
  for (int scale = 1; scale <= 8; ++scale) {
    const Point size = window_size(scale, options);
    const double whole = lay_out(size.x, size.y, options).scale;
    if (whole != scale) std::printf("    %d: %d by %d at %g\n", scale, size.x, size.y, whole);
    CHECK(whole == scale && size.x == 308 * scale);
    CHECK(lay_out(size.x - 1, size.y, options).scale == scale - 1 || scale == 1);
  }
  // A touch in the middle 768 window pixels of the 924 (78 in from the
  // window's edge): the DS's columns.
  const double left = 78;
  const auto first = touch_point(stacked, left + 0.1, 576);
  CHECK(first.has_value() && first->x == 0 && first->y == 0);
  const auto last = touch_point(stacked, left + 767.9, 1151.9);
  CHECK(last.has_value() && last->x == 255 && last->y == 191);
  // At the sides: the edge columns.
  CHECK(touch_point(stacked, left - 0.1, 600)->x == 0 && touch_point(stacked, left + 768.1, 600)->x == 255);
}

TEST(touch_maps_onto_the_middle_of_a_wide_touch_screen) {
  using namespace bd::gfx;
  LayoutOptions options;
  options.wide_screen = 1;
  options.wide_width = bd::nds::kWide16x9.ds_width();
  const ScreenLayout layout = lay_out(1026, 1152, options);
  // The DS's 256 columns are the middle 768 window pixels of the 1026. At
  // the sides, the edge column at the same height (the stylus held out
  // there still points that way); above the touch screen, nothing.
  const auto left = touch_point(layout, 10, 600);
  CHECK(left.has_value() && left->x == 0 && left->y == 8);
  CHECK(!touch_point(layout, 10, 575).has_value());
  const auto first = touch_point(layout, 129, 576);
  CHECK(first.has_value() && first->x == 0 && first->y == 0);
  const auto middle = touch_point(layout, 513, 576 + 288);
  CHECK(middle.has_value() && middle->x == 128 && middle->y == 96);
  const auto last = touch_point(layout, 896.9, 1151.9);
  CHECK(last.has_value() && last->x == 255 && last->y == 191);
  const auto right = touch_point(layout, 1020, 1151);
  CHECK(right.has_value() && right->x == 255 && right->y == 191);
}

namespace {

// The black left round what is shown (Silver Dawn, Automatic widescreen):
// the window's pixels from each edge to the nearest screen (or the side
// column), in window pixels.
struct Bars {
  double left = 0, right = 0, top = 0, bottom = 0;
};
Bars bars_of(const bd::gfx::ScreenLayout& layout, int width, int height) {
  double x0 = 1e9, y0 = 1e9, x1 = -1e9, y1 = -1e9;
  for (const bd::gfx::Rect& r : {layout.top, layout.bottom, layout.panel}) {
    if (r.w <= 0 || r.h <= 0) continue;
    x0 = std::min(x0, r.x);
    y0 = std::min(y0, r.y);
    x1 = std::max(x1, r.x + r.w);
    y1 = std::max(y1, r.y + r.h);
  }
  return {x0, width - x1, y0, height - y1};
}
bool no_bars(const Bars& b) {
  return std::abs(b.left) < 0.01 && std::abs(b.right) < 0.01 && std::abs(b.top) < 0.01 && std::abs(b.bottom) < 0.01;
}

// The options as the game sets them for Automatic widescreen in a window
// of `width` by `height` (GameScreen::fill_aspect), and their side.
bd::gfx::LayoutOptions filling(bd::gfx::Arrangement arrangement, int width, int height, int& side,
                               bd::gfx::Scaling scaling = bd::gfx::Scaling::Fit) {
  bd::gfx::LayoutOptions o;
  o.arrangement = arrangement;
  o.scaling = scaling;
  o.fill_width = true;
  side = bd::gfx::fill_side(width, height, o, bd::nds::kWidestSide);
  const bd::nds::WideAspect aspect = bd::nds::wide_aspect_with_side(side);
  o.wide_screen = aspect.wide() ? 1 : -1;
  o.wide_width = aspect.ds_width();
  return o;
}

}  // namespace

// Silver Dawn, Automatic widescreen: the touch screen made as wide as the
// window lets it be fills the window, in every arrangement and at every
// common window size, with no black bars; but where the window is wider
// than the widest the widescreen draws (21:9's 448 DS pixels: bars at the
// sides only, but in the side column, which takes them), or narrower than
// 4:3 leaves the touch screen (bars above and below only; the side column
// narrows to its least first).
TEST(automatic_widescreen_fills_the_window_in_every_arrangement) {
  using namespace bd::gfx;
  const std::pair<int, int> sizes[] = {{1920, 1080}, {2560, 1440}, {3440, 1440}, {5120, 1440}, {1280, 800}, {1024, 768}};
  for (const Arrangement arrangement : {Arrangement::Stacked, Arrangement::SideBySide, Arrangement::BottomOnly,
                                        Arrangement::MainScreen, Arrangement::StackedMain, Arrangement::SideColumn}) {
    for (const auto& [width, height] : sizes) {
      int side = 0;
      const LayoutOptions o = filling(arrangement, width, height, side);
      const ScreenLayout layout = lay_out(width, height, o);
      const Bars b = bars_of(layout, width, height);
      const bool widest = side == bd::nds::kWidestSide, narrow = side == 0;
      const bool sides_ok = (widest && arrangement != Arrangement::SideColumn) ||
                            (std::abs(b.left) < 0.01 && std::abs(b.right) < 0.01);
      const bool ends_ok = narrow || (std::abs(b.top) < 0.01 && std::abs(b.bottom) < 0.01);
      if (!sides_ok || !ends_ok)
        std::printf("    arrangement %d, %d by %d, side %d: bars %g %g %g %g\n", static_cast<int>(arrangement), width,
                    height, side, b.left, b.right, b.top, b.bottom);
      CHECK(sides_ok && ends_ok);
      // Never more than a DS pixel stretched at each side.
      if (layout.bottom_wide) CHECK(layout.bottom.w <= (o.wide_width + 2) * layout.scale + 0.01);
      // The bars there are, at the sides, are even.
      CHECK(std::abs(b.left - b.right) < 0.01 && std::abs(b.top - b.bottom) < 0.01);
    }
  }
  // The touch screen alone: its side at each shape.
  int side = 0;
  CHECK((filling(Arrangement::BottomOnly, 1920, 1080, side), side == 42));  // 16:9: 341 1/3, rounded down.
  CHECK((filling(Arrangement::BottomOnly, 1280, 800, side), side == 25));   // 16:10: 307.2, rounded down.
  CHECK((filling(Arrangement::BottomOnly, 1024, 768, side), side == 0));    // 4:3: no widescreen.
  CHECK((filling(Arrangement::BottomOnly, 3440, 1440, side), side == bd::nds::kWidestSide));
  // The side column at 16:9 and 16:9's 2560 by 1440: the touch screen 4:3,
  // the column narrower, no bars.
  for (const auto& [width, height] : {std::pair{1920, 1080}, std::pair{2560, 1440}}) {
    const LayoutOptions o = filling(Arrangement::SideColumn, width, height, side);
    CHECK(side == 0 && no_bars(bars_of(lay_out(width, height, o), width, height)));
  }
}

// The owner's display: 3440 by 1440 (about 2.39:1), the side column at the
// left, filling the window. Automatic gives the touch screen the full
// height and the width the column leaves it: 2672 of the 3440 pixels, 356
// DS pixels at 7.5 times (50 at each side), stretched by the 0.27 DS pixel
// it falls short.
TEST(automatic_widescreen_fills_a_3440_by_1440_side_column) {
  using namespace bd::gfx;
  int side = 0;
  const LayoutOptions o = filling(Arrangement::SideColumn, 3440, 1440, side);
  CHECK(side == 50 && o.wide_width == 356);
  const ScreenLayout layout = lay_out(3440, 1440, o);
  CHECK(layout.scale == 7.5 && layout.bottom_wide);
  CHECK(layout.bottom.y == 0 && layout.bottom.h == 1440 && layout.bottom.x + layout.bottom.w == 3440);
  // The column takes the 2 window pixels the touch screen's whole DS
  // pixels leave: 770 of them; the top screen stays 768 by 576, in its
  // middle.
  CHECK(std::abs(layout.bottom.x - 770) < 0.01 && std::abs(layout.panel.w - 770) < 0.01);
  CHECK(same(layout.top, 1, 0, 768, 576) && layout.panel.y == 576 && layout.panel.h == 864);
  // Touches still reach the DS's 256 columns in the touch screen's middle.
  const double middle = layout.bottom.x + layout.bottom.w / 2;
  const auto centre = touch_point(layout, middle, 720);
  CHECK(centre.has_value() && centre->x == 128 && centre->y == 96);
  // Whole numbers: 7 times, filling the width but for under 2 DS pixels
  // (no stretching), the bars above and below those of the whole scale.
  const LayoutOptions whole = filling(Arrangement::SideColumn, 3440, 1440, side, Scaling::WholeNumbers);
  const ScreenLayout w = lay_out(3440, 1440, whole);
  CHECK(side == 66 && w.scale == 7);
  const Bars b = bars_of(w, 3440, 1440);
  CHECK(b.left >= 0 && b.left < 7 && b.top == 48);
}

// Silver Dawn: filling the window, the side column takes the width that
// a fixed widescreen leaves at the sides. 16:9 at 3440 by 1440: no bars.
// 21:9 cannot: its touch screen alone (448 DS pixels at 7.5 times, 3360)
// leaves the column 80 window pixels, less than its least (64 DS pixels,
// 480), so the pair is scaled to the width with the column at its least,
// with bars above and below (75 pixels, 120 with the column's share);
// Automatic avoids them.
TEST(side_column_takes_the_width_a_fixed_widescreen_leaves) {
  using namespace bd::gfx;
  LayoutOptions o;
  o.arrangement = Arrangement::SideColumn;
  o.scaling = Scaling::Fit;
  o.wide_screen = 1;
  o.wide_width = bd::nds::kWide16x9.ds_width();
  const ScreenLayout sixteen = lay_out(3440, 1440, o);
  Bars b = bars_of(sixteen, 3440, 1440);
  CHECK(sixteen.scale == 7.5 && no_bars(b));
  CHECK(std::abs(sixteen.bottom.w - 342 * 7.5) < 0.01 && std::abs(sixteen.panel.w - (3440 - 342 * 7.5)) < 0.01);
  CHECK(std::abs(sixteen.top.w - 768) < 0.01 && std::abs(sixteen.top.x - (sixteen.panel.w - 768) / 2) < 0.01);
  // Off: the column takes even more; the top screen keeps its size.
  o.wide_screen = -1;
  o.wide_width = 256;
  b = bars_of(lay_out(3440, 1440, o), 3440, 1440);
  CHECK(no_bars(b));
  // 21:9: bars above and below, as before.
  o.wide_screen = 1;
  o.wide_width = bd::nds::kWide21x9.ds_width();
  const ScreenLayout ultra = lay_out(3440, 1440, o);
  b = bars_of(ultra, 3440, 1440);
  CHECK(std::abs(b.left) < 0.01 && std::abs(b.right) < 0.01 && std::abs(b.top - 75) < 0.01 && std::abs(b.bottom - 75) < 0.01);
  CHECK(std::abs(ultra.panel.w - 64 * ultra.scale) < 0.01 && std::abs(ultra.top.w - ultra.panel.w) < 0.01);
  // A 16:9 window, the touch screen 4:3 (16:9 is too wide for it beside the
  // column: Automatic makes it so): the column narrower than its share
  // (1920 - 1440 = 480 of 1920 by 1080), the top screen as wide as it.
  o.wide_screen = -1;
  o.wide_width = 256;
  const ScreenLayout narrow = lay_out(1920, 1080, o);
  CHECK(no_bars(bars_of(narrow, 1920, 1080)) && narrow.scale == 5.625);
  CHECK(std::abs(narrow.panel.w - 480) < 0.01 && std::abs(narrow.top.w - 480) < 0.01 && std::abs(narrow.top.h - 360) < 0.01);
  // By whole numbers the column stays as it was.
  o.wide_screen = 1;
  o.wide_width = bd::nds::kWide16x9.ds_width();
  o.scaling = Scaling::WholeNumbers;
  const ScreenLayout whole = lay_out(3440, 1440, o);
  CHECK(whole.scale == 7 && whole.panel.w == 256 * kSideColumnShare * 7);
}

// The rim light beside a 4:3 picture on a wide screen: strips each way
// from the picture's edge to the screen's, the colour of the picture's edge
// (no detail mirrored), fading from kRimNearLight to nothing; none where
// it fills it.
TEST(rim_light_fills_the_sides_beside_a_narrower_picture) {
  using namespace bd::gfx;
  const Rect screen{0, 576, 1026, 576}, picture{129, 576, 768, 576};
  const std::vector<RimSide> sides = rim_light(screen, picture);
  REQUIRE(sides.size() == 2 * kRimStrips);
  const RimSide& first = sides[0];
  const RimSide& last = sides[kRimStrips - 1];
  CHECK(first.inner_top.x == 129 && last.outer_top.x == 0 && first.inner_bottom.y == 1152 && first.outer_top.y == 576);
  CHECK(first.inner_top.light == kRimNearLight && last.outer_bottom.light == 0);
  for (int k = 0; k < kRimStrips; ++k) {
    const RimSide& s = sides[static_cast<std::size_t>(k)];
    CHECK(s.inner_top.u == 0 && s.outer_top.u == 0 && s.inner_top.v == 0 && s.inner_bottom.v == 1);
    CHECK(s.outer_top.light < s.inner_top.light);
    if (k > 0) CHECK(s.inner_top.x == sides[static_cast<std::size_t>(k - 1)].outer_top.x);
  }
  // Fading faster near the picture than near the screen's edge (a square).
  CHECK(rim_fade(0.5) == kRimNearLight / 4);
  const RimSide& right = sides[kRimStrips];
  CHECK(right.inner_top.x == 897 && sides[2 * kRimStrips - 1].outer_top.x == 1026 && right.inner_top.u == 1);
  // Filled, or nothing to put it by: no sides.
  CHECK(rim_light(picture, picture).empty());
  CHECK(rim_light(screen, Rect{}).empty());
}

TEST(screen_image_makes_six_bits_eight) {
  using bd::gfx::eight_bits;
  CHECK(eight_bits(0) == 0);
  CHECK(eight_bits(63) == 255);
  CHECK(eight_bits(31) == 125);
  CHECK(eight_bits(32) == 130);
  // Red 63, green 0, blue 31, with something above the colour.
  const std::uint32_t pixels[2] = {63u | 31u << 12 | 0x1Fu << 18, 1u << 6};
  std::uint8_t out[8] = {};
  bd::gfx::to_rgba_bytes(pixels, 2, out);
  CHECK(out[0] == 255 && out[1] == 0 && out[2] == 125 && out[3] == 255);
  CHECK(out[4] == 0 && out[5] == 4 && out[6] == 0 && out[7] == 255);
}

TEST(default_bindings_press_every_button_once) {
  using namespace bd::input;
  for (const auto* bindings : {&default_keyboard_bindings(), &default_controller_bindings()}) {
    std::set<unsigned> buttons;
    std::set<std::string> controls;
    for (const Binding& b : *bindings) {
      buttons.insert(static_cast<unsigned>(b.button));
      controls.insert(b.control);
    }
    CHECK(bindings->size() == kDsButtonCount);
    CHECK(buttons.size() == kDsButtonCount);
    CHECK(controls.size() == kDsButtonCount);
  }
  CHECK(std::string(name(DsButton::Select)) == "Select");
  CHECK(std::string(name(DsButton::Y)) == "Y");
  CHECK(bit(DsButton::Start) == 1u << 3);
}

TEST(default_controller_bindings_use_only_the_buttons_every_controller_has) {
  // The four face buttons, the shoulders, Start, Back and the d-pad: on a
  // Steam Deck too. Its Steam and "..." buttons belong to Steam (Guide and
  // misc1), and its back buttons L4, R4, L5 and R5 (the paddles), the
  // triggers and the touch pads are left unbound, so that pressing one does
  // nothing in the game.
  using namespace bd::input;
  const std::set<std::string> everywhere = {"a",     "b",    "x",      "y",      "leftshoulder", "rightshoulder",
                                            "start", "back", "dpup",   "dpdown", "dpleft",       "dpright"};
  for (const Binding& b : default_controller_bindings()) CHECK(everywhere.count(b.control) == 1);
  // The DS's A, on the right of its four buttons, is the right one (b) and
  // its B the bottom one (a), as on the DS.
  for (const Binding& b : default_controller_bindings()) {
    if (b.button == DsButton::A) CHECK(b.control == "b");
    if (b.button == DsButton::B) CHECK(b.control == "a");
  }
}

TEST(stick_presses_the_directions_it_is_pushed_past_the_threshold) {
  using namespace bd::input;
  CHECK(directions_from_stick(0, 0) == 0);
  CHECK(directions_from_stick(16384, 0) == bit(DsButton::Right));
  CHECK(directions_from_stick(16383, -16383) == 0);
  CHECK(directions_from_stick(-16384, -32768) == (bit(DsButton::Left) | bit(DsButton::Up)));
  CHECK(directions_from_stick(0, 32767) == bit(DsButton::Down));
}

TEST(frame_clock_makes_a_step_due_after_one_console_frame_of_real_time) {
  bd::platform::FrameClock clock;
  clock.tick(1000);  // Starts the clock; no time yet.
  CHECK(!clock.step_due());
  CHECK(clock.alpha() == 0);
  // One step is 560190 * 10^9 / 33513982 ns: 16715113 and a fraction.
  CHECK(clock.until_due() == 16715114);
  clock.tick(1000 + 16715113);
  CHECK(!clock.step_due());
  CHECK(clock.until_due() == 1);
  clock.tick(1000 + 16715114);
  CHECK(clock.step_due() && clock.until_due() == 0);
  clock.step_taken();
  CHECK(!clock.step_due());
  // Taking a step that is not there leaves the account empty.
  clock.step_taken();
  CHECK(clock.alpha() == 0);
}

TEST(frame_clock_runs_two_or_three_times_as_fast_when_asked) {
  bd::platform::FrameClock clock;
  clock.set_speed(2);
  clock.tick(0);
  CHECK(clock.until_due() == 8357557);  // Half of 16715113.something, rounded up.
  clock.tick(8357557);
  CHECK(clock.step_due());
  clock.step_taken();
  clock.set_speed(3);
  clock.tick(8357557 + 5571705);
  CHECK(clock.step_due());
  clock.set_speed(0);  // Never slower than the console.
  CHECK(clock.speed() == 1);
}

TEST(frame_clock_says_how_far_into_the_next_step_real_time_is) {
  bd::platform::FrameClock clock;
  clock.tick(0);
  clock.tick(8357556);  // Half a step, to within a nanosecond.
  CHECK(clock.alpha() > 0.4999999 && clock.alpha() < 0.5);
  // Time that runs backwards adds nothing.
  clock.tick(100);
  CHECK(clock.alpha() > 0.4999999 && clock.alpha() < 0.5);
}

TEST(frame_clock_keeps_the_console_rate_without_drift) {
  // Ticks every millisecond for 100 seconds, taking every step that is due:
  // exactly 100 * 10^9 * 33513982 / (560190 * 10^9) steps, rounded down.
  bd::platform::FrameClock clock;
  std::uint64_t steps = 0;
  for (std::uint64_t ms = 0; ms <= 100000; ++ms) {
    clock.tick(ms * 1000000);
    while (clock.step_due()) {
      clock.step_taken();
      ++steps;
    }
  }
  CHECK(steps == 5982);
  CHECK(clock.drops() == 0);
}

TEST(frame_clock_shows_a_faster_screen_more_pictures_than_steps) {
  // A screen refreshed 120 times a second: two pictures a step, give or
  // take the difference between 120 and twice 59.83.
  bd::platform::FrameClock clock;
  std::uint64_t steps = 0, pictures = 0;
  for (std::uint64_t refresh = 0; refresh <= 1200; ++refresh) {
    clock.tick(refresh * 1'000'000'000ull / 120);
    while (clock.step_due()) {
      clock.step_taken();
      ++steps;
    }
    ++pictures;
  }
  CHECK(steps == 598);  // Ten seconds: 59.83 a second, rounded down.
  CHECK(pictures == 1201);
  CHECK(clock.drops() == 0);
}

TEST(frame_clock_drops_time_it_cannot_catch_up_on) {
  bd::platform::FrameClock clock;
  clock.tick(0);
  // Four steps' worth and a little more are kept, to be caught up on.
  clock.tick(4 * 16715113);
  CHECK(clock.drops() == 0);
  // A second is far more: one step is left, and the rest dropped.
  clock.tick(4 * 16715113 + 1'000'000'000ull);
  CHECK(clock.drops() == 1);
  CHECK(clock.step_due());
  clock.step_taken();
  CHECK(!clock.step_due() && clock.alpha() == 0);
  // A very long pause is no different, and does not overflow.
  clock.tick(~std::uint64_t{0} / 2);
  CHECK(clock.drops() == 2 && clock.step_due());
}

TEST(buttons_are_found_by_name_in_any_case) {
  using namespace bd::input;
  CHECK(button_named("start") == DsButton::Start);
  CHECK(button_named("SELECT") == DsButton::Select);
  CHECK(button_named("y") == DsButton::Y);
  CHECK(!button_named("Starts").has_value());
  CHECK(!button_named("").has_value());
}

TEST(scripted_presses_are_read_and_held_over_their_frames) {
  using namespace bd::input;
  const auto range = parse_scripted_press("Start@300-310");
  REQUIRE(range.has_value());
  CHECK(range->button == DsButton::Start && range->first == 300 && range->last == 310);
  const auto one = parse_scripted_press("a@42");
  REQUIRE(one.has_value());
  CHECK(one->button == DsButton::A && one->first == 42 && one->last == 42);
  for (const char* bad : {"Start", "Start@", "Start@0", "Start@10-9", "Start@5-", "Start@x", "Turbo@5", "Start@5-6-7"})
    CHECK(!parse_scripted_press(bad).has_value());
  const std::vector<ScriptedPress> script = {*range, *one};
  CHECK(scripted_buttons(script, 299) == 0);
  CHECK(scripted_buttons(script, 300) == bit(DsButton::Start));
  CHECK(scripted_buttons(script, 310) == bit(DsButton::Start));
  CHECK(scripted_buttons(script, 311) == 0);
  CHECK(scripted_buttons(script, 42) == bit(DsButton::A));
}

TEST(scripted_touches_are_read_and_found_by_frame) {
  using namespace bd::input;
  const auto touch = parse_scripted_touch("128,96@600-610");
  REQUIRE(touch.has_value());
  CHECK(touch->x == 128 && touch->y == 96 && touch->first == 600 && touch->last == 610);
  const auto corner = parse_scripted_touch("255,191@1");
  REQUIRE(corner.has_value());
  CHECK(corner->x == 255 && corner->y == 191 && corner->first == 1 && corner->last == 1);
  for (const char* bad : {"128,96", "128@5", "256,0@5", "0,192@5", "-1,0@5", "1,,2@5", "1,2@0", "a,2@5", ",2@5"})
    CHECK(!parse_scripted_touch(bad).has_value());
  const std::vector<ScriptedTouch> script = {*touch, *corner};
  CHECK(scripted_touch(script, 599) == nullptr);
  CHECK(scripted_touch(script, 600) == &script[0]);
  CHECK(scripted_touch(script, 1) == &script[1]);
}

// The wide form reaches the sides of a wide touch screen (the widescreen
// HUD's moved icons); the plain form does not.
TEST(scripted_wide_touches_reach_the_sides) {
  using namespace bd::input;
  const auto left = parse_scripted_wide_touch("-27,176@780-786");
  REQUIRE(left.has_value());
  CHECK(left->wide && left->x == -27 && left->y == 176 && left->first == 780 && left->last == 786);
  const auto right = parse_scripted_wide_touch("319,0@1");
  REQUIRE(right.has_value());
  CHECK(right->x == 319);
  CHECK(!parse_scripted_touch("128,96@5")->wide);
  for (const char* bad : {"-65,0@5", "320,0@5", "0,192@5", "0,-1@5", "1,2@0"}) CHECK(!parse_scripted_wide_touch(bad).has_value());
}

TEST(frame_clock_shows_frames_run_on_time) {
  bd::platform::FrameClock clock;
  clock.tick(0);
  // Each frame is run in a millisecond: shown, and the next not yet due.
  CHECK(clock.frame_done(1000000));
  CHECK(!clock.step_due());
}

TEST(frame_clock_catches_up_after_a_hitch_before_showing_again) {
  bd::platform::FrameClock clock;
  clock.tick(0);
  // Three steps of real time pass during one frame; then frames are run
  // quickly. The slow frame is shown (nothing was due when it began), the two
  // steps owed are then run unshown, and the one after is shown.
  std::uint64_t now = 3 * 16715114;
  CHECK(clock.frame_done(now));
  CHECK(!clock.frame_done(now += 1000));
  CHECK(!clock.frame_done(now += 1000));
  CHECK(clock.frame_done(now += 1000));
  CHECK(!clock.step_due());
  CHECK(clock.drops() == 0);
}

TEST(frame_clock_shows_every_frame_when_the_computer_cannot_keep_up) {
  // Each frame takes three steps of real time: time is dropped, and from
  // then on every frame is shown.
  bd::platform::FrameClock clock;
  clock.tick(0);
  std::uint64_t now = 0, shown = 0;
  for (int frame = 0; frame < 100; ++frame) shown += clock.frame_done(now += 3 * 16715114) ? 1 : 0;
  CHECK(shown == 100);
  CHECK(clock.drops() > 0);
}

TEST(frame_clock_shows_a_frame_after_four_unshown_in_a_row) {
  // Each frame takes a step and a quarter: the game falls behind by a quarter
  // step a frame. Once a step is due when a frame begins, four frames go
  // unshown, then one is shown regardless.
  bd::platform::FrameClock clock;
  clock.tick(0);
  std::uint64_t now = 0;
  for (int frame = 0; frame < 4; ++frame) CHECK(clock.frame_done(now += 20893892));
  for (int frame = 0; frame < 4; ++frame) CHECK(!clock.frame_done(now += 20893892));
  CHECK(clock.frame_done(now += 20893892));
  CHECK(clock.drops() == 0);
}

TEST(frame_clock_shows_every_frame_with_vsync_at_60_hz) {
  // A frame is run in 8 ms, then the picture waits for the screen, refreshed
  // 60 times a second, and is shown again until the next step is due (as
  // GameScreen::frame does). The console's 59.83 frames a second all fit:
  // every frame is shown. Counting the run's time before deciding hid every
  // second one.
  bd::platform::FrameClock clock;
  clock.tick(0);
  std::uint64_t now = 0, refresh = 0, shown = 0;
  constexpr std::uint64_t kRefresh = 16666667;
  for (int frame = 0; frame < 600; ++frame) {
    now += 8'000'000;
    if (!clock.frame_done(now)) continue;
    ++shown;
    do {
      while (refresh <= now) refresh += kRefresh;
      now = refresh;
      clock.tick(now);
    } while (!clock.step_due());
  }
  CHECK(shown == 600);
  CHECK(clock.drops() == 0);
}

TEST(frame_clock_owes_nothing_for_a_pause) {
  bd::platform::FrameClock clock;
  clock.tick(0);
  clock.tick(8357556);  // Half a step,
  clock.restart(5'000'000'000ull);  // then a pause of five seconds.
  CHECK(!clock.step_due() && clock.alpha() == 0 && clock.until_due() == 16715114);
  CHECK(clock.drops() == 0);
  clock.tick(5'000'000'000ull + 16715114);
  CHECK(clock.step_due());
  // A frame after the pause is shown.
  CHECK(clock.frame_done(5'000'000'000ull + 16715114 + 1));
}

TEST(screens_are_enlarged_to_the_whole_multiple_at_or_above_the_scale) {
  using bd::gfx::prescale_factor;
  // Smoothing then only shrinks, by less than half.
  CHECK(prescale_factor(2.0, 8192) == 2);
  CHECK(prescale_factor(2.0000001, 8192) == 2);  // The layout's arithmetic, a hair over.
  CHECK(prescale_factor(1.9999999, 8192) == 2);
  CHECK(prescale_factor(2.3, 8192) == 3);
  CHECK(prescale_factor(4.97, 8192) == 5);
  CHECK(prescale_factor(1.0, 8192) == 1 && prescale_factor(0.5, 8192) == 1 && prescale_factor(0, 8192) == 1);
  // No larger than a texture may be: 2048 / 256 = 8.
  CHECK(prescale_factor(11.2, 2048) == 8);
  CHECK(prescale_factor(3.5, 100) == 1);
}

namespace {

// What the window shows in each column of a screen `scale` window pixels
// per DS pixel wide, for a picture made at `made_at` pixels per DS pixel and
// shown with `filter`: for each column, the weight of each of the picture's
// pixels in it, as the graphics hardware samples (nearest or bilinear from
// texel middles, clamped at the sides) after enlarging it by enlarge_factor.
std::vector<std::vector<std::pair<int, double>>> screen_columns(bd::gfx::ScreenFilter filter, double scale,
                                                                int made_at, int largest_texture = 8192) {
  const int across = 256 * made_at;
  const int factor = bd::gfx::enlarge_factor(filter, scale, largest_texture, made_at);
  const int texels = 256 * factor;
  const auto pixel_of = [&](long t) {
    t = std::clamp<long>(t, 0, texels - 1);
    return static_cast<int>(t * across / texels);  // Enlarged without smoothing.
  };
  const double width = 256 * scale;
  std::vector<std::vector<std::pair<int, double>>> columns;
  for (int x = 0; x < static_cast<int>(width + 1e-9); ++x) {
    const double u = (x + 0.5) * texels / width;  // In texels, from the left side.
    std::vector<std::pair<int, double>> mix;
    const auto add = [&](int pixel, double weight) {
      if (weight < 1e-6) return;
      for (auto& m : mix)
        if (m.first == pixel) {
          m.second += weight;
          return;
        }
      mix.push_back({pixel, weight});
    };
    if (filter == bd::gfx::ScreenFilter::Sharp) {
      add(pixel_of(static_cast<long>(u)), 1);
    } else {
      const double v = u - 0.5;
      const long t = static_cast<long>(std::floor(v));
      add(pixel_of(t), 1 - (v - t));
      add(pixel_of(t + 1), v - t);
    }
    columns.push_back(mix);
  }
  return columns;
}

// Columns of a mix of two pixels between each two neighbours, the most.
int most_mixed_per_boundary(const std::vector<std::vector<std::pair<int, double>>>& columns) {
  std::map<int, int> mixed;  // By the left pixel of the two.
  for (const auto& c : columns)
    if (c.size() > 1) ++mixed[std::min(c[0].first, c[1].first)];
  int most = 0;
  for (const auto& m : mixed) most = std::max(most, m.second);
  return most;
}

// Columns that show each pixel alone, the fewest and the most.
std::pair<int, int> pure_columns(const std::vector<std::vector<std::pair<int, double>>>& columns, int pixels) {
  std::vector<int> pure(static_cast<std::size_t>(pixels), 0);
  for (const auto& c : columns)
    if (c.size() == 1) ++pure[static_cast<std::size_t>(c[0].first)];
  return {*std::min_element(pure.begin(), pure.end()), *std::max_element(pure.begin(), pure.end())};
}

}  // namespace

TEST(sharp_pixels_smooth_edges_mixes_only_one_window_pixel_where_two_pixels_meet) {
  using bd::gfx::ScreenFilter;
  // The console's own picture and the graphics hardware's at 1, 2 and 4
  // times the resolution, at whole and other scales.
  const struct {
    double scale;
    int made_at;
  } cases[] = {{2.5, 1}, {3.7, 1}, {1.3, 1}, {5.25, 1}, {2.5, 2}, {3.7, 2}, {4.3, 4}, {7.1, 4}};
  for (const auto& k : cases) {
    const auto columns = screen_columns(ScreenFilter::SharpSmoothEdges, k.scale, k.made_at);
    CHECK(most_mixed_per_boundary(columns) <= 1);
    // So each pixel is a sharp block, of all but one column of its width.
    const double width = k.scale / k.made_at;
    const auto [fewest, most] = pure_columns(columns, 256 * k.made_at);
    CHECK(fewest >= static_cast<int>(width) - 1 && most <= static_cast<int>(std::ceil(width)));
  }
  // At whole scales, exact: each pixel the same number of columns, none mixed.
  for (const auto& [scale, made_at] : {std::pair{2.0, 1}, {3.0, 1}, {4.0, 2}, {6.0, 2}, {4.0, 4}, {8.0, 4}}) {
    for (ScreenFilter filter : {ScreenFilter::SharpSmoothEdges, ScreenFilter::Sharp}) {
      const auto columns = screen_columns(filter, scale, made_at);
      CHECK(most_mixed_per_boundary(columns) == 0);
      const int each = static_cast<int>(scale) / made_at;
      CHECK(pure_columns(columns, 256 * made_at) == std::pair(each, each));
    }
  }
  // Sharp never mixes.
  CHECK(most_mixed_per_boundary(screen_columns(ScreenFilter::Sharp, 2.5, 1)) == 0);
  CHECK(most_mixed_per_boundary(screen_columns(ScreenFilter::Sharp, 3.7, 2)) == 0);
  // The enlarged picture is a whole multiple of the one made, so its pixels stay
  // blocks of one size; no larger than a texture may be.
  CHECK(bd::gfx::enlarge_factor(ScreenFilter::SharpSmoothEdges, 2.5, 8192, 2) == 4);
  CHECK(bd::gfx::enlarge_factor(ScreenFilter::SharpSmoothEdges, 4.5, 1024, 4) == 4);
  CHECK(bd::gfx::enlarge_factor(ScreenFilter::SharpSmoothEdges, 2.5, 8192, 4) == 4);
  CHECK(bd::gfx::enlarge_factor(ScreenFilter::Smooth, 2.5, 8192, 1) == 1);
  CHECK(bd::gfx::enlarge_factor(ScreenFilter::Sharp, 2.5, 8192, 2) == 2);
}

TEST(the_program_knows_its_own_file) {
  const auto path = bd::platform::executable_path();
  REQUIRE(path.ok());
  CHECK(std::filesystem::is_regular_file(path.value()));
  CHECK(path.value().stem().string() == "bd_tests");
}
