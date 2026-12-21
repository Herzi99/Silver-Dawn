#include "game/menu_click.h"

#include <algorithm>
#include <cstdlib>
#include <iterator>
#include <unordered_map>

namespace bd::game {

bool MenuElements::ring(const std::vector<Polygon>& polygons) {
  const auto textured = [](std::uint32_t texture) { return ((texture >> 26) & 7) != 0; };
  std::unordered_map<std::uint32_t, int> uses;
  for (const Polygon& p : polygons)
    if (p.flat && textured(p.texture)) ++uses[p.texture];
  return std::any_of(polygons.begin(), polygons.end(), [&](const Polygon& p) {
    const int w = p.x1 - p.x0, h = p.y1 - p.y0;
    return p.flat && textured(p.texture) && uses[p.texture] == 1 && p.s1 - p.s0 >= kRingTexels &&
           p.t1 - p.t0 >= kRingTexels && w >= kLeastRing && w <= kMostRing && h >= kLeastRing && h <= kMostRing &&
           std::abs(w - h) <= 6;
  });
}

std::vector<MenuElements::Element> MenuElements::find(const std::vector<Polygon>& polygons, bool models) {
  // Texture format: bits 26 to 28 of the parameter word; 0 is none.
  const auto textured = [](std::uint32_t texture) { return ((texture >> 26) & 7) != 0; };
  std::unordered_map<std::uint32_t, int> uses;
  for (const Polygon& p : polygons)
    if (p.flat && textured(p.texture)) ++uses[p.texture];
  std::vector<Element> found;
  for (const Polygon& p : polygons) {
    if (!p.flat) {
      if (models && p.corners.size() >= 3) found.push_back({{p.x0, p.y0, p.x1, p.y1}, p.corners});
      continue;
    }
    if (!textured(p.texture)) continue;
    if (uses[p.texture] != 1) {
      // A piece of a button panel, in the menu.
      const bool button = models && std::any_of(std::begin(kButtonParts), std::end(kButtonParts), [&](const Part& part) {
        return p.s0 >= part.s0 && p.t0 >= part.t0 && p.s1 <= part.s1 && p.t1 <= part.t1;
      });
      if (button) found.push_back({{p.x0, p.y0, p.x1, p.y1}, {}});
      continue;
    }
    const int w = p.x1 - p.x0, h = p.y1 - p.y0;
    if (w < kLeast || h < kLeast || w > kMost || h > kMost) continue;
    const Box box{std::max(p.x0, 0), std::max(p.y0, 0), std::min(p.x1, kScreenWidth), std::min(p.y1, kScreenHeight)};
    if (box.x1 - box.x0 < kLeast / 2 || box.y1 - box.y0 < kLeast / 2) continue;  // Mostly off the screen.
    found.push_back({box, {}});
  }
  return found;
}

std::vector<MenuElements::Element> MenuElements::sprites(const std::vector<std::uint32_t>& attributes) {
  std::vector<Element> found;
  for (const std::uint32_t a : attributes) {
    const unsigned attr0 = a & 0xFFFF, attr1 = a >> 16;
    const bool affine = (attr0 & 0x100) != 0;
    if (!affine && (attr0 & 0x200) != 0) continue;  // Hidden.
    const unsigned mode = (attr0 >> 10) & 3;
    if (mode == 2) continue;  // A window, not drawn.
    // Square sprites only: shape 0, size 1 (16) or 2 (32).
    const unsigned shape = attr0 >> 14, size = attr1 >> 14;
    if (shape != 0 || (size != 1 && size != 2)) continue;
    int w = size == 1 ? 16 : 32;
    if (affine && (attr0 & 0x200) != 0) w *= 2;  // Drawn in twice the room.
    int y = static_cast<int>(attr0 & 0xFF), x = static_cast<int>(attr1 & 0x1FF);
    if (y >= kScreenHeight) y -= 256;
    if (x >= kScreenWidth) x -= 512;
    const Box box{std::max(x, 0), std::max(y, 0), std::min(x + w, kScreenWidth), std::min(y + w, kScreenHeight)};
    if (box.x1 - box.x0 < kLeast / 2 || box.y1 - box.y0 < kLeast / 2) continue;
    found.push_back({box, {}});
  }
  return found;
}

bool MenuElements::on(const std::vector<Element>& elements, int x, int y) {
  return std::any_of(elements.begin(), elements.end(), [&](const Element& e) {
    const Box& b = e.box;
    if (x < b.x0 || x >= b.x1 || y < b.y0 || y >= b.y1) return false;
    if (e.corners.empty()) return true;
    // Inside a convex polygon: on the same side of each of its edges, which
    // ever way round they run.
    bool left = false, right = false;
    for (std::size_t i = 0; i < e.corners.size(); ++i) {
      const Point& a = e.corners[i];
      const Point& c = e.corners[(i + 1) % e.corners.size()];
      const long long cross = static_cast<long long>(c.x - a.x) * (y - a.y) - static_cast<long long>(c.y - a.y) * (x - a.x);
      if (cross > 0) left = true;
      if (cross < 0) right = true;
    }
    return !(left && right);
  });
}

std::optional<MenuElements::Aim> MenuElements::aim(const std::vector<Element>& elements, int x, int y) {
  // On one: a model's polygon at the point, an icon's or button's centre.
  for (const Element& e : elements)
    if (on({e}, x, y)) {
      if (!e.corners.empty()) return Aim{x, y};
      return Aim{(e.box.x0 + e.box.x1) / 2, (e.box.y0 + e.box.y1) / 2};
    }
  // Near one (icons and buttons): the nearest.
  std::optional<Aim> best;
  int best_distance = kMargin + 1;
  for (const Element& e : elements) {
    if (!e.corners.empty()) continue;
    const int dx = x < e.box.x0 ? e.box.x0 - x : x >= e.box.x1 ? x - e.box.x1 + 1 : 0;
    const int dy = y < e.box.y0 ? e.box.y0 - y : y >= e.box.y1 ? y - e.box.y1 + 1 : 0;
    const int distance = std::max(dx, dy);
    if (distance < best_distance) {
      best_distance = distance;
      best = Aim{(e.box.x0 + e.box.x1) / 2, (e.box.y0 + e.box.y1) / 2};
    }
  }
  return best;
}

void MenuClick::press(bool confirms, std::optional<Point> at, bool on_element, std::optional<Point> aim) {
  start_ = at;
  aim_ = on_element ? aim : std::nullopt;
  state_ = confirms && !on_element ? State::Waiting : State::Stylus;
}

MenuClick::Given MenuClick::sample(bool held, std::optional<Point> at) {
  Given given;
  switch (state_) {
    case State::Stylus:
      given.touching = held && at.has_value();
      if (given.touching) {
        given.at = *at;
        // At the element's centre, until the pointer moves away (a drag).
        if (aim_ && start_ && std::max(std::abs(at->x - start_->x), std::abs(at->y - start_->y)) <= kDragDistance)
          given.at = *aim_;
        else
          aim_.reset();
      }
      if (!held) aim_.reset();
      return given;
    case State::Waiting:
      if (!held) {
        // Let go where it was pressed: A.
        state_ = State::Stylus;
        given.confirm = true;
        return given;
      }
      // Moved far enough on the touch screen from where it was pressed: a
      // drag, from there.
      if (start_ && at && std::max(std::abs(at->x - start_->x), std::abs(at->y - start_->y)) > kDragDistance) {
        state_ = State::Dragging;
        given.touching = true;
        given.at = *start_;
      }
      return given;
    case State::Dragging:
      if (!held) {
        state_ = State::Stylus;
        return given;
      }
      given.touching = at.has_value();
      if (given.touching) given.at = *at;
      return given;
  }
  return given;
}

}  // namespace bd::game
