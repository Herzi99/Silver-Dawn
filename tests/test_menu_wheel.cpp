#include <unordered_map>

#include "game/menu_wheel.h"
#include "input/bindings.h"
#include "test.h"

using bd::game::MenuWheel;

namespace {

class Memory : public bd::game::GuestMemory {
 public:
  Memory() { words[bd::game::kGameCodeAddress] = bd::game::kEuropeCode; }
  std::uint32_t read32(std::uint32_t address) const override {
    const auto i = words.find(address);
    return i == words.end() ? 0 : i->second;
  }
  void write32(std::uint32_t address, std::uint32_t value) override { words[address] = value; }
  std::unordered_map<std::uint32_t, std::uint32_t> words;
};

constexpr std::uint32_t kScene = 0x022C5370;

// The game runs the scene whose virtual table is `table`.
void show(Memory& m, std::uint32_t table) {
  m.words[MenuWheel::kEurope.scene_pointer] = kScene;
  m.words[kScene] = table;
}

// The buttons given to the game over `frames` frames, with `turns` in the
// first, each frame's or'd together; `pressed` counts the frames a button
// was down.
std::uint32_t run(MenuWheel& wheel, const Memory& m, int turns, unsigned frames, unsigned* pressed = nullptr) {
  std::uint32_t all = 0;
  for (unsigned f = 0; f < frames; ++f) {
    const std::uint32_t held = wheel.frame(m, 0, f == 0 ? turns : 0, true);
    all |= held;
    if (pressed != nullptr && held != 0) ++*pressed;
  }
  return all;
}

}  // namespace

TEST(menu_wheel_knows_the_field_the_pages_and_elsewhere) {
  Memory m;
  CHECK(MenuWheel::shown(m) == MenuWheel::Shown::Other);  // No scene yet.
  show(m, MenuWheel::kEurope.field_tables[0]);
  CHECK(MenuWheel::shown(m) == MenuWheel::Shown::Field);
  show(m, MenuWheel::kEurope.field_tables[1]);
  CHECK(MenuWheel::shown(m) == MenuWheel::Shown::Field);
  for (const std::uint32_t page : MenuWheel::kEurope.page_tables) {
    show(m, page);
    CHECK(MenuWheel::shown(m) == MenuWheel::Shown::Page);
  }
  show(m, MenuWheel::kEurope.turning_table);
  CHECK(MenuWheel::shown(m) == MenuWheel::Shown::Turning);
  show(m, 0x021FE0E0);  // A page opened from the bar.
  CHECK(MenuWheel::shown(m) == MenuWheel::Shown::Other);
  m.words[MenuWheel::kEurope.scene_pointer] = 0x01000000;  // Not on the heap.
  m.words[0x01000000] = MenuWheel::kEurope.field_tables[0];
  CHECK(MenuWheel::shown(m) == MenuWheel::Shown::Other);
}

TEST(menu_wheel_opens_the_menu_on_the_field_with_one_press_of_x) {
  Memory m;
  show(m, MenuWheel::kEurope.field_tables[0]);
  MenuWheel wheel;
  unsigned pressed = 0;
  // Three notches at once: one press of X, the rest not kept.
  CHECK(run(wheel, m, 3, 30, &pressed) == MenuWheel::kX);
  CHECK(pressed == MenuWheel::kPressFrames);
  CHECK(wheel.waiting() == 0);
  // While the menu opens (the field still shown), turns do nothing.
  CHECK(run(wheel, m, 1, 20) == 0);
  // Then the menu's first page: the next turn goes to the next page.
  show(m, MenuWheel::kEurope.page_tables[0]);
  pressed = 0;
  CHECK(run(wheel, m, 1, 20, &pressed) == MenuWheel::kRight);
  CHECK(pressed == MenuWheel::kPressFrames);
}

TEST(menu_wheel_turns_the_pages_one_press_at_a_time) {
  Memory m;
  show(m, MenuWheel::kEurope.page_tables[2]);
  MenuWheel wheel;
  // Up: Left, pressed and let go, twice for two notches.
  std::vector<std::uint32_t> given;
  for (unsigned f = 0; f < 2 * (MenuWheel::kPressFrames + MenuWheel::kGapFrames); ++f)
    given.push_back(wheel.frame(m, 0, f == 0 ? -2 : 0, true));
  for (unsigned f = 0; f < given.size(); ++f) {
    const unsigned in_turn = f % (MenuWheel::kPressFrames + MenuWheel::kGapFrames);
    CHECK(given[f] == (in_turn < MenuWheel::kPressFrames ? MenuWheel::kLeft : 0u));
  }
  CHECK(wheel.waiting() == 0);
  // While the bar goes to the next page, a turn waits for it.
  show(m, MenuWheel::kEurope.turning_table);
  CHECK(run(wheel, m, 1, 30) == 0);
  CHECK(wheel.waiting() == 1);
  show(m, MenuWheel::kEurope.page_tables[3]);
  CHECK(run(wheel, m, 0, 10) == MenuWheel::kRight);
  // A quick spin keeps a few turns, not all.
  CHECK(run(wheel, m, 20, 1) == MenuWheel::kRight);
  CHECK(wheel.waiting() == MenuWheel::kMostWaiting - 1);
}

TEST(menu_wheel_goes_down_and_up_in_a_page_opened_from_the_bar) {
  Memory m;
  MenuWheel wheel;
  // Elsewhere (the title, the save files' screen): nothing.
  show(m, 0x021FF860);
  CHECK(run(wheel, m, 2, 30) == 0);
  // The bar, then a page opened from it: Down, then Up.
  show(m, MenuWheel::kEurope.page_tables[2]);
  CHECK(run(wheel, m, 0, 5) == 0);
  show(m, 0x021FF860);
  CHECK(run(wheel, m, 1, 10) == MenuWheel::kDown);
  CHECK(run(wheel, m, -1, 10) == MenuWheel::kUp);
  // A press goes back.
  CHECK(wheel.frame(m, 0, 0, true, true) == MenuWheel::kB);
  // Back on the field, that scene is no page again.
  show(m, MenuWheel::kEurope.field_tables[1]);
  run(wheel, m, 0, 80);
  show(m, 0x021FF860);
  CHECK(run(wheel, m, 1, 10) == 0);
}

TEST(menu_wheel_goes_along_the_rows_of_a_page_opened_from_the_bar) {
  Memory m;
  MenuWheel wheel;
  show(m, MenuWheel::kEurope.page_tables[2]);  // Items.
  CHECK(run(wheel, m, 0, 5) == 0);
  // Its "whose items" row, a member's items, what to do with one: Right and
  // Left, as in Psynergy's row and a member's Psynergy.
  for (const std::uint32_t row : MenuWheel::kEurope.row_tables) {
    show(m, row);
    CHECK(MenuWheel::next_button(m) == MenuWheel::kRight);
    CHECK(run(wheel, m, 1, 10) == MenuWheel::kRight);
    CHECK(run(wheel, m, -1, 10) == MenuWheel::kLeft);
  }
  // The Djinn's rows (one for each member), and screens not known: Down, Up.
  for (const std::uint32_t other : {0x021FE0E0u, 0x021FE100u, 0x021FF860u}) {
    show(m, other);
    CHECK(MenuWheel::next_button(m) == MenuWheel::kDown);
    CHECK(run(wheel, m, 1, 10) == MenuWheel::kDown);
    CHECK(run(wheel, m, -1, 10) == MenuWheel::kUp);
  }
  // Two notches along a row: two presses of Right, never X.
  show(m, MenuWheel::kEurope.row_tables[0]);
  unsigned pressed = 0;
  CHECK(run(wheel, m, 2, 30, &pressed) == MenuWheel::kRight);
  CHECK(pressed == 2 * MenuWheel::kPressFrames);
  // No scene: Down.
  m.words[MenuWheel::kEurope.scene_pointer] = 0;
  CHECK(MenuWheel::next_button(m) == MenuWheel::kDown);
}

TEST(menu_wheel_closes_the_menu_when_pressed) {
  Memory m;
  MenuWheel wheel;
  // On a page of the bar: B, once, and turns still waiting are dropped.
  show(m, MenuWheel::kEurope.page_tables[1]);
  std::uint32_t all = 0;
  unsigned pressed = 0;
  for (unsigned f = 0; f < 20; ++f) {
    const std::uint32_t held = wheel.frame(m, 0, f == 0 ? 2 : 0, true, f == 0);
    all |= held;
    if (held != 0) ++pressed;
  }
  CHECK(all == MenuWheel::kB);
  CHECK(pressed == MenuWheel::kPressFrames);
  CHECK(wheel.waiting() == 0);
  // While the bar turns, the press waits for the page.
  show(m, MenuWheel::kEurope.turning_table);
  CHECK(wheel.frame(m, 0, 0, true, true) == 0);
  show(m, MenuWheel::kEurope.page_tables[2]);
  CHECK(run(wheel, m, 0, 10) == MenuWheel::kB);
  // On the field, in a battle and elsewhere it does nothing, and is not
  // kept for the next time the menu opens.
  show(m, MenuWheel::kEurope.field_tables[0]);
  CHECK(wheel.frame(m, 0, 0, true, true) == 0);
  show(m, 0x02123456);
  CHECK(wheel.frame(m, 0, 0, true, true) == 0);
  show(m, MenuWheel::kEurope.page_tables[0]);
  CHECK(run(wheel, m, 0, 10) == 0);
}

TEST(menu_wheel_goes_through_the_battle_commands) {
  Memory m;
  show(m, 0x02123456);  // A battle's scene: none of the field's or the menu's.
  MenuWheel wheel;
  // Down: Right, up: Left, a press each; no X, and the wheel's press is dropped.
  std::uint32_t all = 0;
  unsigned pressed = 0;
  for (unsigned f = 0; f < 2 * (MenuWheel::kPressFrames + MenuWheel::kGapFrames); ++f) {
    const std::uint32_t held = wheel.frame(m, 0, f == 0 ? 2 : 0, false, f == 0);
    all |= held;
    if (held != 0) ++pressed;
  }
  CHECK(all == MenuWheel::kRight);
  CHECK(pressed == 2 * MenuWheel::kPressFrames);
  all = 0;
  for (unsigned f = 0; f < 10; ++f) all |= wheel.frame(m, 0, f == 0 ? -1 : 0, false);
  CHECK(all == MenuWheel::kLeft);
  // Even where the field is still behind the battle.
  show(m, MenuWheel::kEurope.field_tables[0]);
  all = 0;
  for (unsigned f = 0; f < 10; ++f) all |= wheel.frame(m, 0, f == 0 ? 1 : 0, false, true);
  CHECK(all == MenuWheel::kRight);
  // Turns still waiting when it ends do not open the menu.
  CHECK(wheel.frame(m, 0, 3, false) == MenuWheel::kRight);
  CHECK((run(wheel, m, 0, 80) & MenuWheel::kX) == 0);
}

TEST(menu_wheel_does_nothing_elsewhere) {
  Memory m;
  show(m, MenuWheel::kEurope.field_tables[0]);
  MenuWheel wheel;
  // The save files' screen, or a page opened from the bar.
  show(m, 0x021FF860);
  CHECK(run(wheel, m, 2, 30) == 0);
  CHECK(wheel.waiting() == 0);
  // What the player holds goes through.
  show(m, MenuWheel::kEurope.page_tables[0]);
  CHECK(wheel.frame(m, 1u << 0, 0, true) == 1u << 0);
  CHECK((wheel.frame(m, 1u << 0, 1, true) & (1u << 0 | MenuWheel::kRight)) == (1u << 0 | MenuWheel::kRight));
}

TEST(menu_wheel_counts_whole_notches) {
  float rest = 0;
  CHECK(MenuWheel::notches(rest, -1, false) == 1);  // Down: the next.
  CHECK(MenuWheel::notches(rest, 2, false) == -2);  // Up.
  CHECK(MenuWheel::notches(rest, 1, true) == 1);    // Turned round.
  CHECK(MenuWheel::notches(rest, -0.4f, false) == 0);
  CHECK(MenuWheel::notches(rest, -0.4f, false) == 0);
  CHECK(MenuWheel::notches(rest, -0.4f, false) == 1);  // A touchpad's parts.
  CHECK(rest > 0.19f && rest < 0.21f);
}

TEST(scripted_wheel_turns_are_read_and_found_by_frame) {
  using namespace bd::input;
  const auto down = parse_scripted_wheel("1@1200");
  REQUIRE(down.has_value());
  CHECK(down->notches == 1 && down->frame == 1200);
  const auto up = parse_scripted_wheel("-2@1300");
  REQUIRE(up.has_value());
  CHECK(up->notches == -2 && up->frame == 1300);
  for (const char* bad : {"1", "@5", "0@5", "10@5", "--1@5", "1@0", "1@5-6", "a@5"})
    CHECK(!parse_scripted_wheel(bad).has_value());
  const std::vector<ScriptedWheel> script = {*down, *up, *down};
  CHECK(scripted_wheel(script, 1200) == 2);
  CHECK(scripted_wheel(script, 1300) == -2);
  CHECK(scripted_wheel(script, 1) == 0);
}

TEST(menu_wheel_takes_clicks_as_a_and_b_only_in_the_menu_and_battles) {
  using Mouse = MenuWheel::Mouse;
  // In the menu or a battle, with the setting on: left A, right B.
  CHECK(MenuWheel::clicks(true, true, false, Mouse::Left) == MenuWheel::kA);
  CHECK(MenuWheel::clicks(true, true, false, Mouse::Right) == MenuWheel::kB);
  // The setting off, elsewhere (the field: the stylus, the Psynergy wheel),
  // or on Silver Dawn's own things: no button.
  CHECK(MenuWheel::clicks(false, true, false, Mouse::Left) == 0);
  CHECK(MenuWheel::clicks(true, false, false, Mouse::Left) == 0);
  CHECK(MenuWheel::clicks(true, false, false, Mouse::Right) == 0);
  CHECK(MenuWheel::clicks(true, true, true, Mouse::Left) == 0);
  CHECK(MenuWheel::clicks(true, true, true, Mouse::Right) == 0);
}

TEST(menu_wheel_knows_where_the_menu_is_shown) {
  Memory m;
  MenuWheel wheel;
  // The field, and the field while X opens the menu: not the menu.
  show(m, MenuWheel::kEurope.field_tables[0]);
  run(wheel, m, 0, 2);
  CHECK(!wheel.menu_shown());
  run(wheel, m, 1, 2);
  CHECK(!wheel.menu_shown());
  // The name entry, the title, the save files (before the bar was shown).
  show(m, 0x021FF860);
  run(wheel, m, 0, 80);
  CHECK(!wheel.menu_shown());
  // The bar, its turning, a page opened from it.
  show(m, MenuWheel::kEurope.page_tables[0]);
  run(wheel, m, 0, 1);
  CHECK(wheel.menu_shown());
  show(m, MenuWheel::kEurope.turning_table);
  run(wheel, m, 0, 1);
  CHECK(wheel.menu_shown());
  show(m, MenuWheel::kEurope.row_tables[0]);
  run(wheel, m, 0, 1);
  CHECK(wheel.menu_shown());
  // The field again: not, and a scene after it neither.
  show(m, MenuWheel::kEurope.field_tables[1]);
  run(wheel, m, 0, 1);
  CHECK(!wheel.menu_shown());
  show(m, 0x021FF860);
  run(wheel, m, 0, 1);
  CHECK(!wheel.menu_shown());
  // A battle, whatever scene is behind it.
  show(m, MenuWheel::kEurope.field_tables[0]);
  wheel.frame(m, 0, 0, false);
  CHECK(wheel.menu_shown());
}

TEST(menu_wheel_presses_a_click_once_after_the_turns) {
  Memory m;
  MenuWheel wheel;
  // On a page of the bar: A, once, kPressFrames frames.
  show(m, MenuWheel::kEurope.page_tables[2]);
  std::uint32_t all = 0;
  unsigned pressed = 0;
  for (unsigned f = 0; f < 20; ++f) {
    const std::uint32_t held = wheel.frame(m, 0, 0, true, false, f == 0 ? MenuWheel::kA : 0);
    if (f == 0) CHECK(wheel.began() == MenuWheel::kA && wheel.began_click());
    all |= held;
    if (held != 0) ++pressed;
  }
  CHECK(all == MenuWheel::kA);
  CHECK(pressed == MenuWheel::kPressFrames);
  // In a page opened from it: a notch, then the click: Down first, then A.
  show(m, 0x021FE0E0);
  std::vector<std::uint32_t> began;
  for (unsigned f = 0; f < 30; ++f) {
    wheel.frame(m, 0, f == 0 ? 1 : 0, true, false, f == 0 ? MenuWheel::kA : 0);
    if (wheel.began() != 0) began.push_back(wheel.began());
  }
  CHECK(began == (std::vector<std::uint32_t>{MenuWheel::kDown, MenuWheel::kA}));
  // B goes back there.
  CHECK(wheel.frame(m, 0, 0, true, false, MenuWheel::kB) == MenuWheel::kB);
  run(wheel, m, 0, 10);
  // While the bar turns, a click waits for the page.
  show(m, MenuWheel::kEurope.turning_table);
  CHECK(wheel.frame(m, 0, 0, true, false, MenuWheel::kA) == 0);
  show(m, MenuWheel::kEurope.page_tables[3]);
  CHECK(run(wheel, m, 0, 10) == MenuWheel::kA);
  // In a battle: A, and B too (the game's own back from a target).
  show(m, 0x02123456);
  all = 0;
  for (unsigned f = 0; f < 10; ++f) all |= wheel.frame(m, 0, 0, false, false, f == 0 ? MenuWheel::kB : 0);
  CHECK(all == MenuWheel::kB);
  // On the field, or elsewhere, it is dropped, and not kept for the menu.
  show(m, MenuWheel::kEurope.field_tables[0]);
  CHECK(run(wheel, m, 0, 80) == 0);
  CHECK(wheel.frame(m, 0, 0, true, false, MenuWheel::kA) == 0);
  show(m, MenuWheel::kEurope.page_tables[0]);
  CHECK(run(wheel, m, 0, 10) == 0);
}

TEST(menu_wheel_knows_where_a_click_beside_the_elements_confirms) {
  // In both releases, each with its own tables.
  for (const bool usa : {false, true}) {
    const MenuWheel::Addresses& at = usa ? MenuWheel::kUsa : MenuWheel::kEurope;
    Memory m;
    m.words[bd::game::kGameCodeAddress] = usa ? bd::game::kUsaCode : bd::game::kEuropeCode;
    const auto shown = [&](std::uint32_t table) {
      m.words[at.scene_pointer] = kScene;
      m.words[kScene] = table;
    };
    MenuWheel wheel;
    // The bar: yes.
    shown(at.page_tables[0]);
    run(wheel, m, 0, 1);
    CHECK(wheel.confirms_beside());
    // A screen whose choices run along a row (a member's Psynergy, a
    // question's yes and no): yes.
    for (const std::uint32_t row : at.row_tables) {
      shown(row);
      run(wheel, m, 0, 1);
      CHECK(wheel.menu_shown() && wheel.confirms_beside());
    }
    // A screen of rows of text (the save files, the encyclopedia): no,
    // though the menu is shown.
    shown(0x021FF958);
    run(wheel, m, 0, 1);
    CHECK(wheel.menu_shown() && !wheel.confirms_beside());
    // A battle: yes. The field: no.
    wheel.frame(m, 0, 0, false);
    CHECK(wheel.confirms_beside());
    shown(at.field_tables[0]);
    run(wheel, m, 0, 1);
    CHECK(!wheel.menu_shown() && !wheel.confirms_beside());
  }
}

TEST(menu_wheel_takes_a_shop_and_a_question_from_the_field_as_the_menu) {
  for (const bool usa : {false, true}) {
    const MenuWheel::Addresses& at = usa ? MenuWheel::kUsa : MenuWheel::kEurope;
    Memory m;
    m.words[bd::game::kGameCodeAddress] = usa ? bd::game::kUsaCode : bd::game::kEuropeCode;
    const auto shown = [&](std::uint32_t table) {
      m.words[at.scene_pointer] = kScene;
      m.words[kScene] = table;
    };
    MenuWheel wheel;
    shown(at.field_tables[0]);
    run(wheel, m, 0, 1);
    // The keeper's talk (not one of these): not the menu.
    shown(0x021FB928);
    run(wheel, m, 0, 1);
    CHECK(!wheel.menu_shown());
    // A shop's screens: the menu, along a row; a click beside is A.
    for (const std::uint32_t table : at.shop_tables) {
      shown(table);
      run(wheel, m, 0, 1);
      CHECK(wheel.menu_shown() && wheel.confirms_beside());
      CHECK(run(wheel, m, 1, 10) == MenuWheel::kRight);
    }
    CHECK(wheel.frame(m, 0, 0, true, false, MenuWheel::kA) == MenuWheel::kA);
    run(wheel, m, 0, 10);
    // Back on the field: no more.
    shown(at.field_tables[1]);
    run(wheel, m, 0, 1);
    CHECK(!wheel.menu_shown());
    // An inn's question straight from the field: the menu.
    shown(at.row_tables.back());
    run(wheel, m, 0, 1);
    CHECK(wheel.menu_shown() && wheel.confirms_beside());
    // The question's scene still named while the player walks again (the
    // field's shortcuts shown): the field, clicks are touches.
    for (unsigned f = 0; f < 3; ++f) wheel.frame(m, 0, 0, true, false, 0, true);
    CHECK(!wheel.menu_shown());
    CHECK(wheel.frame(m, 0, 0, true, false, MenuWheel::kA, true) == 0);
  }
}
