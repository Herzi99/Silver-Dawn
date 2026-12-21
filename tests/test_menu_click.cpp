// A left click in the game's menu (game/menu_click.h): on the game's
// elements the stylus, elsewhere A; a drag always the stylus.
#include <vector>

#include "game/menu_click.h"
#include "test.h"

using bd::game::MenuClick;
using bd::game::MenuElements;

namespace {

// A flat polygon with a texture (256 colours, at `address`).
MenuElements::Polygon quad(int x0, int y0, int x1, int y1, std::uint32_t address) {
  return {x0, y0, x1, y1, 0x30000000u | address, true, {}};
}

// The menu's bar as the European game draws it (seen in its 3D scene): the
// B button, the bar's icons, the rail and the label and the message box in
// pieces of one shared texture, a coin from it too, and a polygon without a
// texture.
std::vector<MenuElements::Polygon> bar() {
  std::vector<MenuElements::Polygon> p;
  p.push_back(quad(232, 160, 256, 192, 0x01230c00));  // B.
  for (int i = 0; i < 6; ++i) p.push_back(quad(38 + 37 * i, 133, 70 + 37 * i, 165, 0x012f0d00 + 0x80 * i));
  constexpr std::uint32_t kShared = 0x01c00280;
  p.push_back(quad(0, 130, 40, 148, kShared));
  p.push_back(quad(40, 130, 95, 138, kShared));
  p.push_back(quad(94, 130, 118, 145, kShared));      // An element's size, but shared.
  p.push_back(quad(3, 114, 19, 130, kShared));        // The coin.
  p.push_back(quad(8, 168, 224, 180, kShared));       // The message box.
  p.push_back({0, 32, 20, 48, 0x20000000u, true, {}});  // No texture.
  p.push_back(quad(252, 40, 292, 72, 0x01330d80));    // Mostly off the screen.
  return p;
}

}  // namespace

TEST(menu_elements_are_the_icons_and_the_b_button) {
  const std::vector<MenuElements::Element> found = MenuElements::find(bar(), true);
  REQUIRE(found.size() == 7);
  CHECK(found[0].box == (MenuElements::Box{232, 160, 256, 192}));
  CHECK(found[1].box == (MenuElements::Box{38, 133, 70, 165}));
  CHECK(MenuElements::on(found, 240, 170));  // B.
  CHECK(MenuElements::on(found, 120, 150));  // An icon of the bar.
  CHECK(!MenuElements::on(found, 72, 150));  // Between two icons.
  CHECK(!MenuElements::on(found, 100, 175)); // The message box.
  CHECK(!MenuElements::on(found, 10, 120));  // The coin.
  CHECK(!MenuElements::on(found, 10, 40));   // No texture.
  CHECK(!MenuElements::on(found, 254, 50));  // Off the screen.
  CHECK(!MenuElements::on(found, 0, 0));
}

TEST(menu_elements_are_the_models_in_the_menu_not_in_a_battle) {
  // A triangle of a figure on the status screen (not flat), and a flat
  // panel piece.
  std::vector<MenuElements::Polygon> p = bar();
  p.push_back({100, 40, 140, 80, 0x30000000u | 0x02432580, false, {{100, 40}, {140, 40}, {100, 80}}});
  const std::vector<MenuElements::Element> menu = MenuElements::find(p, true);
  CHECK(MenuElements::on(menu, 105, 45));
  CHECK(MenuElements::on(menu, 119, 59));
  CHECK(!MenuElements::on(menu, 135, 75));  // In its box, not in it.
  // The corners the other way round.
  p.back().corners = {{100, 40}, {100, 80}, {140, 40}};
  CHECK(MenuElements::on(MenuElements::find(p, true), 105, 45));
  // In a battle the models are its scene: not elements.
  CHECK(!MenuElements::on(MenuElements::find(p, false), 105, 45));
}

TEST(menu_elements_are_the_pieces_of_a_button_panel_in_the_menu) {
  // "Mit L verknüpfen" on a member's Psynergy screen: nine pieces of the
  // shared panel texture, from its button part (seen in the European game).
  std::vector<MenuElements::Polygon> p = bar();
  const auto piece = [](int x0, int y0, int x1, int y1, int s0, int t0, int s1, int t1) {
    MenuElements::Polygon q = quad(x0, y0, x1, y1, 0x01c00280);
    q.s0 = s0, q.t0 = t0, q.s1 = s1, q.t1 = t1;
    return q;
  };
  p.push_back(piece(36, 40, 44, 48, 0, 24, 8, 32));
  p.push_back(piece(44, 40, 212, 48, 8, 24, 8, 32));
  p.push_back(piece(44, 48, 212, 56, 8, 32, 8, 32));
  p.push_back(piece(44, 56, 212, 64, 8, 32, 8, 40));
  // A label's piece (above the bar), another part of the same texture.
  p.push_back(piece(94, 108, 162, 119, 24, 40, 56, 51));
  const std::vector<MenuElements::Element> menu = MenuElements::find(p, true);
  CHECK(MenuElements::on(menu, 40, 44));
  CHECK(MenuElements::on(menu, 128, 52));
  CHECK(MenuElements::on(menu, 200, 60));
  CHECK(!MenuElements::on(menu, 128, 112));
  // Not in a battle: its panels' texture is laid out otherwise.
  CHECK(!MenuElements::on(MenuElements::find(p, false), 128, 52));
}

TEST(menu_elements_are_the_targets_while_a_battle_shows_its_ring) {
  // A battle's target choice (seen in the European game): the ring around
  // the target, 62 by 62, and the target's model.
  std::vector<MenuElements::Polygon> p;
  p.push_back(quad(57, 160, 89, 192, 0x01207250));  // The command's icon.
  p.push_back({110, 80, 140, 130, 0x30000000u | 0x02435000, false, {{110, 80}, {140, 80}, {140, 130}, {110, 130}}});
  CHECK(!MenuElements::ring(p));
  CHECK(!MenuElements::on(MenuElements::find(p, false), 120, 100));  // The battle's scene.
  const auto ring = [](int x0, int y0, int x1, int y1) {
    MenuElements::Polygon q = quad(x0, y0, x1, y1, 0x012f71d0);
    q.s1 = q.t1 = 64;  // All of a texture of 64 by 64.
    return q;
  };
  p.push_back(ring(97, 75, 159, 137));  // The ring.
  CHECK(MenuElements::ring(p));
  // 78 by 78 and 36 by 36 (the American release, pulsing around a
  // Drohnenbiene).
  p.back() = ring(89, 71, 167, 149);
  CHECK(MenuElements::ring(p));
  p.back() = ring(86, 58, 122, 94);
  CHECK(MenuElements::ring(p));
  // A square of that size showing a texture of 32 (an icon, a face): no.
  p.back() = quad(86, 58, 122, 94, 0x012f71d0);
  p.back().s1 = p.back().t1 = 32;
  CHECK(!MenuElements::ring(p));
  p.back() = ring(89, 71, 167, 149);
  const std::vector<MenuElements::Element> found = MenuElements::find(p, true);
  CHECK(MenuElements::on(found, 120, 100));
  CHECK(MenuElements::on(found, 70, 170));
  CHECK(!MenuElements::on(found, 20, 20));
  // An icon of 32 is no ring.
  p.pop_back();
  CHECK(!MenuElements::ring(p));
}

TEST(menu_elements_are_square_sprites) {
  // A battle's sprites on the touch screen (seen in the European game): the
  // B button, 32 by 32 at 230, 161 (256 colours); small ones of 8 by 8; a
  // text of 32 by 16; a hidden one; a window.
  const auto sprite = [](unsigned attr0, unsigned attr1) { return attr0 | attr1 << 16; };
  const std::vector<std::uint32_t> oam = {
      sprite(0x2000 | 161, 0x8000 | 230),          // B.
      sprite(0x2000 | 8, 0x0000 | 15),             // 8 by 8.
      sprite(0x4000 | 112, 0x8000 | 64),           // 32 by 16: text.
      sprite(0x0200 | 50, 0x8000 | 50),            // Hidden.
      sprite(0x0800 | 100, 0x8000 | 100),          // A window.
      sprite(0x0000 | 40, 0x4000 | 500),           // 16 by 16 at -12: mostly off.
  };
  const std::vector<MenuElements::Element> found = MenuElements::sprites(oam);
  REQUIRE(found.size() == 1);
  CHECK(found[0].box == (MenuElements::Box{230, 161, 256, 192}));
  CHECK(MenuElements::on(found, 244, 176));
  CHECK(!MenuElements::on(found, 70, 120));
}

TEST(menu_elements_are_aimed_at_their_centre_also_from_beside) {
  const std::vector<MenuElements::Element> found = MenuElements::find(bar(), true);
  // On B, near its edge: its centre.
  auto aim = MenuElements::aim(found, 233, 190);
  REQUIRE(aim.has_value());
  CHECK(aim->x == 244 && aim->y == 176);
  // Just beside the second icon of the bar (38..70, 133..165), below it:
  // that icon's centre.
  aim = MenuElements::aim(found, 50, 167);
  REQUIRE(aim.has_value());
  CHECK(aim->x == 54 && aim->y == 149);
  // Further away: none.
  CHECK(!MenuElements::aim(found, 50, 175).has_value());
  CHECK(!MenuElements::aim(found, 128, 60).has_value());
  // A model: the point itself.
  std::vector<MenuElements::Polygon> p = bar();
  p.push_back({100, 40, 140, 80, 0x30000000u | 0x02432580, false, {{100, 40}, {140, 40}, {100, 80}}});
  aim = MenuElements::aim(MenuElements::find(p, true), 105, 45);
  REQUIRE(aim.has_value());
  CHECK(aim->x == 105 && aim->y == 45);
}

TEST(menu_click_on_an_element_touches_its_centre_until_dragged) {
  MenuClick click;
  click.press(true, MenuClick::Point{234, 188}, true, MenuClick::Point{244, 176});
  MenuClick::Given g = click.sample(true, MenuClick::Point{235, 188});
  CHECK(g.touching && g.at.x == 244 && g.at.y == 176);
  // Moved away: where the pointer is.
  g = click.sample(true, MenuClick::Point{220, 150});
  CHECK(g.touching && g.at.x == 220 && g.at.y == 150);
  g = click.sample(true, MenuClick::Point{234, 188});
  CHECK(g.touching && g.at.x == 234);
  CHECK(!click.sample(false, MenuClick::Point{234, 188}).touching);
}

TEST(menu_click_on_an_element_is_the_stylus) {
  MenuClick click;
  click.press(true, MenuClick::Point{240, 170}, true);
  MenuClick::Given g = click.sample(true, MenuClick::Point{240, 170});
  CHECK(g.touching && g.at.x == 240 && g.at.y == 170 && !g.confirm);
  g = click.sample(false, MenuClick::Point{240, 170});
  CHECK(!g.touching && !g.confirm);
}

TEST(menu_click_beside_the_elements_is_a_when_let_go) {
  MenuClick click;
  click.press(true, MenuClick::Point{100, 100}, false);
  CHECK(click.waiting());
  // Held, a little moved: nothing yet, no touch.
  MenuClick::Given g = click.sample(true, MenuClick::Point{102, 101});
  CHECK(!g.touching && !g.confirm);
  g = click.sample(false, MenuClick::Point{102, 101});
  CHECK(!g.touching && g.confirm);
  // Only once.
  g = click.sample(false, MenuClick::Point{102, 101});
  CHECK(!g.confirm);
  // Off the touch screen (the top screen, the window's sides): A as well.
  click.press(true, std::nullopt, false);
  CHECK(click.sample(true, std::nullopt).touching == false);
  CHECK(click.sample(false, std::nullopt).confirm);
}

TEST(menu_click_moved_is_a_drag_from_where_it_was_pressed) {
  MenuClick click;
  click.press(true, MenuClick::Point{100, 100}, false);
  MenuClick::Given g = click.sample(true, MenuClick::Point{100 + MenuClick::kDragDistance + 1, 100});
  CHECK(g.touching && g.at.x == 100 && g.at.y == 100);  // The drag begins where it was pressed.
  CHECK(click.dragging());
  g = click.sample(true, MenuClick::Point{150, 120});
  CHECK(g.touching && g.at.x == 150 && g.at.y == 120);
  g = click.sample(false, MenuClick::Point{150, 120});
  CHECK(!g.touching && !g.confirm);  // Let go: no A.
  // A drag that begins on an element (a face on the status screen) is the
  // stylus from the start.
  click.press(true, MenuClick::Point{120, 140}, true);
  CHECK(click.sample(true, MenuClick::Point{120, 140}).touching);
  g = click.sample(true, MenuClick::Point{180, 140});
  CHECK(g.touching && g.at.x == 180);
  CHECK(!click.sample(false, MenuClick::Point{180, 140}).confirm);
}

TEST(menu_click_not_for_the_menu_is_the_stylus) {
  MenuClick click;
  click.press(false, MenuClick::Point{50, 60}, false);
  const MenuClick::Given g = click.sample(true, MenuClick::Point{50, 60});
  CHECK(g.touching && g.at.x == 50);
  CHECK(!click.sample(false, MenuClick::Point{50, 60}).confirm);
  // Held without a press seen (the window got the button down before):
  // the stylus too.
  CHECK(click.sample(true, MenuClick::Point{10, 10}).touching);
}
