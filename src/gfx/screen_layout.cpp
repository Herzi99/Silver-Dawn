#include "gfx/screen_layout.h"

#include <algorithm>
#include <cmath>

namespace bd::gfx {

namespace {

struct Size {
  double x = 0, y = 0;
};

// A screen's width at `scale`: a wide one's as wide_width * scale, which is
// exact where it is whole.
double screen_width(const LayoutOptions& options, bool wide, double scale) {
  return wide ? std::max<double>(options.wide_width, kScreenWidth) * scale : kScreenWidth * scale;
}
bool top_is_wide(const LayoutOptions& options) { return options.wide_screen == 0 || options.wide_screen == 2; }
bool bottom_is_wide(const LayoutOptions& options) { return options.wide_screen == 1 || options.wide_screen == 2; }
double top_width(const LayoutOptions& options, double scale) { return screen_width(options, top_is_wide(options), scale); }
double bottom_width(const LayoutOptions& options, double scale) {
  return screen_width(options, bottom_is_wide(options), scale);
}

// The pair's size at `scale` (1: in DS pixels).
Size unscaled_size(const LayoutOptions& options, double scale = 1) {
  const double gap = std::max(options.gap, 0) * scale, height = kScreenHeight * scale;
  const double top = top_width(options, scale), bottom = bottom_width(options, scale);
  if (options.arrangement == Arrangement::BottomOnly || options.arrangement == Arrangement::MainScreen)
    return {bottom, height};
  if (options.arrangement == Arrangement::Stacked) return {std::max(top, bottom), 2 * height + gap};
  if (options.arrangement == Arrangement::StackedMain)
    return {std::max(top * kStackedTopScale, bottom), height * (1 + kStackedTopScale) + gap};
  if (options.arrangement == Arrangement::SideColumn)
    return {bottom + gap + kScreenWidth * kSideColumnShare * scale, height};
  return {top + bottom + gap, height};
}

}  // namespace

ScreenLayout lay_out(int width, int height, const LayoutOptions& options) {
  ScreenLayout layout;
  if (width <= 0 || height <= 0) return layout;
  const Size size = unscaled_size(options);
  const double fit = std::min(static_cast<double>(width) / size.x, static_cast<double>(height) / size.y);
  double scale = fit;
  if (options.scaling == Scaling::WholeNumbers) {
    // Up to half a pixel short of a whole number counts as it, each way (a
    // window a pixel smaller than window_size gives, as a window system can
    // make it).
    const double whole = std::floor(std::min((width + 0.5) / size.x, (height + 0.5) / size.y));
    if (whole >= 1) scale = whole;
  }
  if (options.arrangement == Arrangement::SideColumn && options.scaling == Scaling::Fit) {
    // Silver Dawn: the column made narrower, down to kSideColumnLeast, where
    // the window is too narrow for it at the full height.
    const double least = size.x - kScreenWidth * (kSideColumnShare - kSideColumnLeast);
    scale = std::min(static_cast<double>(width) / least, static_cast<double>(height) / size.y);
  }
  layout.scale = scale;
  layout.top_wide = top_is_wide(options) && options.arrangement != Arrangement::BottomOnly &&
                    options.arrangement != Arrangement::MainScreen && options.arrangement != Arrangement::SideColumn;
  layout.bottom_wide = bottom_is_wide(options);
  layout.wide_width = std::max<double>(options.wide_width, kScreenWidth);
  layout.stretch_2d = options.stretch_2d;

  Size scaled = unscaled_size(options, scale);
  const double h = kScreenHeight * scale;
  const double top_w = top_width(options, scale);
  double bottom_w = bottom_width(options, scale), column = kScreenWidth * kSideColumnShare * scale;
  const double gap = std::max(options.gap, 0) * scale;
  if (options.arrangement == Arrangement::SideColumn && options.scaling == Scaling::Fit) {
    // Silver Dawn: the column takes the window's width the touch screen
    // leaves (more or less than its share), but never less than its least.
    column = std::max(width - bottom_w - gap, kScreenWidth * kSideColumnLeast * scale);
    scaled.x = column + gap + bottom_w;
  } else if (options.scaling == Scaling::Fit && width > scaled.x) {
    // Silver Dawn: a wide touch screen made wider by the window's width its
    // whole DS pixels leave, where that is a DS pixel or less at each side.
    const double free = width - scaled.x;
    if (options.fill_width && bottom_is_wide(options) && free <= 2 * scale + 0.5) {
      bottom_w += free;
      scaled.x = width;
    }
  }
  const double left = (width - scaled.x) / 2, top = (height - scaled.y) / 2;
  if (options.arrangement == Arrangement::BottomOnly) {
    layout.top = Rect{left + bottom_w / 2, top + h / 2, 0, 0};
    layout.bottom = Rect{left, top, bottom_w, h};
    return layout;
  }
  if (options.arrangement == Arrangement::MainScreen) {
    layout.bottom = Rect{left, top, bottom_w, h};
    // The top screen: a share of the window's height, at 4:3, over the top
    // edge of the touch screen's picture (in the window), a little in from it.
    const double small_h = std::min(kTopOverlayShare * height, h), small_w = small_h * kScreenWidth / kScreenHeight;
    const double margin = 0.02 * small_h;
    const double l = std::max(left, 0.0), right = std::min(left + bottom_w, static_cast<double>(width));
    const double x = options.top_overlay_at < 0   ? l + margin
                     : options.top_overlay_at > 0 ? right - small_w - margin
                                                  : (l + right - small_w) / 2;
    if (options.top_overlay && options.bottom_2d) {
      // Beside the touch screen, never over it.
      const double bar_left = std::max(left, 0.0), bar_right = std::max(width - (left + bottom_w), 0.0);
      const bool at_right = options.top_overlay_at > 0 ? bar_right >= bar_left * 0.5 : bar_right > bar_left;
      const double bar = at_right ? bar_right : bar_left;
      const double across = std::min(small_w, bar - 2 * margin);
      if (across >= small_w / 2) {
        const double down = across * kScreenHeight / kScreenWidth;
        layout.top = Rect{at_right ? width - bar_right + margin : bar_left - across - margin, std::max(top, 0.0) + margin,
                          across, down};
        return layout;
      }
      LayoutOptions stacked = options;
      stacked.arrangement = Arrangement::StackedMain;
      return lay_out(width, height, stacked);
    }
    if (options.top_overlay) {
      layout.top = Rect{x, std::max(top, 0.0) + margin, small_w, small_h};
      layout.top_over_bottom = true;
    } else {
      layout.top = Rect{right, top, 0, 0};
    }
    return layout;
  }
  if (options.arrangement == Arrangement::SideColumn) {
    // The column at the left, the touch screen at the right, both at the
    // full height; the top screen at the column's top, 4:3, in its middle
    // where the column is wider (filling the window), as wide as it where
    // it is narrower.
    const double top_across = std::min(kScreenWidth * kSideColumnShare * scale, column);
    const double top_down = top_across * kScreenHeight / kScreenWidth;
    layout.top = Rect{left + (column - top_across) / 2, top, top_across, top_down};
    layout.bottom = Rect{left + column + gap, top, bottom_w, h};
    layout.panel = Rect{left, top + top_down, column, h - top_down};
    return layout;
  }
  if (options.arrangement == Arrangement::StackedMain) {
    // The top screen smaller, centred over the touch screen.
    const double across = scaled.x, small_w = top_w * kStackedTopScale, small_h = h * kStackedTopScale;
    layout.top = Rect{left + (across - small_w) / 2, top, small_w, small_h};
    layout.bottom = Rect{left + (across - bottom_w) / 2, top + small_h + gap, bottom_w, h};
    return layout;
  }
  const double first_w = options.bottom_first ? bottom_w : top_w, second_w = options.bottom_first ? top_w : bottom_w;
  Rect first, second;
  if (options.arrangement == Arrangement::Stacked) {
    // Each centred across the wider.
    const double across = scaled.x;
    first = Rect{left + (across - first_w) / 2, top, first_w, h};
    second = Rect{left + (across - second_w) / 2, top + h + gap, second_w, h};
  } else {
    first = Rect{left, top, first_w, h};
    second = Rect{left + first_w + gap, top, second_w, h};
  }
  layout.top = options.bottom_first ? second : first;
  layout.bottom = options.bottom_first ? first : second;
  return layout;
}

int fill_side(int width, int height, const LayoutOptions& options, int most) {
  if (width <= 0 || height <= 0 || most <= 0) return 0;
  LayoutOptions narrow = options;
  narrow.wide_screen = 1;
  narrow.wide_width = kScreenWidth;
  // The height does not change with the touch screen's width.
  const Size size = unscaled_size(narrow);
  double scale = height / size.y;
  if (options.scaling == Scaling::WholeNumbers) {
    const double whole = std::floor((height + 0.5) / size.y);
    if (whole >= 1) scale = whole;
  }
  // What the rest of the arrangement takes of the width, in DS pixels.
  const double gap = std::max(options.gap, 0);
  const double others = options.arrangement == Arrangement::SideColumn   ? gap + kScreenWidth * kSideColumnShare
                        : options.arrangement == Arrangement::SideBySide ? gap + kScreenWidth
                                                                         : 0.0;
  const double across = width / scale - others;
  const double side = std::floor((across - kScreenWidth) / 2 + 1e-6);
  if (side <= 0) return 0;
  return side >= most ? most : static_cast<int>(side);
}

Point window_size(int scale, const LayoutOptions& options) {
  const Size size = unscaled_size(options, std::max(scale, 1));
  return {static_cast<int>(std::lround(size.x)), static_cast<int>(std::lround(size.y))};
}

std::optional<Point> wide_touch(double x, double y, const std::vector<TouchMove>& moves) {
  if (y < 0 || y >= kScreenHeight) return std::nullopt;
  const int across = static_cast<int>(std::floor(x)), down = static_cast<int>(std::floor(y));
  for (const TouchMove& m : moves)
    if (across >= m.x0 && across < m.x1 && down >= m.y0 && down < m.y1)
      return Point{std::clamp(across - m.dx, 0, kScreenWidth - 1), down};
  if (across < 0 || across >= kScreenWidth) return std::nullopt;
  return Point{across, down};
}

std::optional<Point> touch_point(const ScreenLayout& layout, double x, double y, const std::vector<TouchMove>& moves) {
  if (layout.top_over_bottom) {
    // Not under the top screen's picture over the touch screen.
    const Rect& t = layout.top;
    if (t.w > 0 && t.h > 0 && x >= t.x && y >= t.y && x < t.x + t.w && y < t.y + t.h) return std::nullopt;
  }
  Rect r = layout.bottom;
  if (layout.bottom_wide && !layout.bottom_stretched && !moves.empty() && r.w > 0 && r.h > 0 && x >= r.x && y >= r.y && x < r.x + r.w &&
      y < r.y + r.h) {
    // On a moved element: where it came from. Elsewhere as without it.
    const double across = (x - r.x) * layout.wide_width / r.w - (layout.wide_width - kScreenWidth) / 2;
    const double down = (y - r.y) * kScreenHeight / r.h;
    const int a = static_cast<int>(std::floor(across)), d = static_cast<int>(std::floor(down));
    for (const TouchMove& m : moves)
      if (a >= m.x0 && a < m.x1 && d >= m.y0 && d < m.y1) return wide_touch(across, down, moves);
  }
  const Rect whole = r;
  if (layout.bottom_wide && !layout.bottom_stretched) {
    // The DS's screen: the columns in the middle (else stretched across).
    const double w = r.w * kScreenWidth / layout.wide_width;
    r = Rect{r.x + (r.w - w) / 2, r.y, w, r.h};
  }
  if (r.w <= 0 || r.h <= 0) return std::nullopt;
  // At the wide screen's sides, past the DS's columns: its edge column, at
  // the same height, so that the stylus held out there (walking on the
  // field, a drag) still points that way.
  const bool at_side = x >= whole.x && x < whole.x + whole.w && (x < r.x || x >= r.x + r.w);
  if (at_side && y >= r.y && y < r.y + r.h)
    return Point{x < r.x ? 0 : kScreenWidth - 1,
                 std::clamp(static_cast<int>((y - r.y) * kScreenHeight / r.h), 0, kScreenHeight - 1)};
  if (x < r.x || y < r.y || x >= r.x + r.w || y >= r.y + r.h) return std::nullopt;
  const int across = static_cast<int>((x - r.x) * kScreenWidth / r.w);
  const int down = static_cast<int>((y - r.y) * kScreenHeight / r.h);
  return Point{std::clamp(across, 0, kScreenWidth - 1), std::clamp(down, 0, kScreenHeight - 1)};
}

int prescale_factor(double scale, int largest_texture) {
  int factor = 1;
  if (scale > 1) {
    // A hair below a whole number counts as it: the layout's arithmetic is
    // in doubles.
    factor = static_cast<int>(std::ceil(scale - 1e-6));
  }
  const int most = largest_texture / kScreenWidth;
  if (factor > most) factor = most;
  return factor < 1 ? 1 : factor;
}

int enlarge_factor(ScreenFilter filter, double scale, int largest_texture, int made_at) {
  if (filter != ScreenFilter::SharpSmoothEdges || made_at < 1) return made_at;
  // The smallest whole multiple of the picture at or above the scale, so that
  // each of its pixels stays a block and the smoothing only shrinks.
  const int at_least = prescale_factor(scale, 1 << 30);
  int factor = (at_least + made_at - 1) / made_at * made_at;
  const int most = largest_texture / kScreenWidth / made_at * made_at;
  if (factor > most) factor = most;
  return factor < made_at ? made_at : factor;
}

double rim_fade(double past) {
  const double left = 1 - std::clamp(past, 0.0, 1.0);
  return kRimNearLight * left * left;
}

std::vector<RimSide> rim_light(const Rect& screen, const Rect& picture) {
  std::vector<RimSide> sides;
  if (picture.w <= 0 || picture.h <= 0) return sides;
  const double top = picture.y, bottom = picture.y + picture.h;
  const auto side = [&](double inner, double outer, double u) {
    if (std::abs(outer - inner) < 0.5) return;  // Less than half a pixel.
    for (int k = 0; k < kRimStrips; ++k) {
      const double a = static_cast<double>(k) / kRimStrips, b = static_cast<double>(k + 1) / kRimStrips;
      const double x0 = inner + (outer - inner) * a, x1 = inner + (outer - inner) * b;
      sides.push_back(RimSide{{x0, top, u, 0, rim_fade(a)},
                              {x0, bottom, u, 1, rim_fade(a)},
                              {x1, top, u, 0, rim_fade(b)},
                              {x1, bottom, u, 1, rim_fade(b)}});
    }
  };
  side(picture.x, screen.x, 0);
  side(picture.x + picture.w, screen.x + screen.w, 1);
  return sides;
}

bool fullscreen_wrong(int window_w, int window_h, int display_w, int display_h, int pixels_w, int pixels_h,
                      int output_w, int output_h) {
  constexpr int kRounding = 2;
  if (window_w > 0 && window_h > 0 && display_w > 0 && display_h > 0 &&
      (window_w + kRounding < display_w || window_h + kRounding < display_h))
    return true;
  return pixels_w > 0 && pixels_h > 0 && output_w > 0 && output_h > 0 && (pixels_w != output_w || pixels_h != output_h);
}

}  // namespace bd::gfx
