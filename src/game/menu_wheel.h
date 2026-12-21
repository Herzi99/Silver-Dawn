// The mouse wheel as the quick way into Golden Sun: Dark Dawn's own menu
// (Silver Dawn). On the field a turn of the wheel opens the game's menu, as
// X does; in the menu, a turn down goes to the next page of its bar
// (Psynergy, Djinn, Items, Status, ...), as Right does, and a turn up to
// the one before, as Left does; in a page opened from the bar (A) a turn
// moves the choice the way that screen's choices run: along a row (the
// party's members, a member's Psynergy, items and what to do with one) as
// Right and Left do, elsewhere (the Djinn's rows, the save files, screens
// not seen yet) down and up, as Down and Up do. A press of the wheel (the
// middle button) is B: it closes the menu from its bar, and goes back from
// a page opened from it. In a battle a turn
// goes through the battle's commands (down: the next, as Right does; up: as
// Left), and a press does nothing: that menu is not to be closed.
// While the menu is shown (its bar, or a screen opened from it) or a battle
// runs, a click of the mouse's left button, wherever the pointer is, is A:
// it confirms what the wheel chose, without aiming at the game's small
// icons; the right button is B, as the game's own back. Elsewhere (the
// field, the world map, the name entry, ...) the left button stays the
// stylus (clicks(): Settings, Game, "Clicks confirm in menus").
// Everywhere else (the title, the save files' screen) a turn does nothing:
// on the save files' screen X would delete one.
//
// The wheel does not reach the game itself: each turn is pressed for the
// game, kPressFrames frames, then let go kGapFrames frames, so that the game
// sees a press each time (it reads the buttons once a frame, and a press
// only when a button goes down).
//
// What is shown is told by the scene the game runs, the object at
// scene_pointer, by its virtual table: the field's (field_tables), one for
// each page of the menu's bar (page_tables, in the bar's order), and
// turning_table while the bar goes from one page to the next. A page opened
// from the bar (A) is a scene of its own, not in these: it is told by the
// bar having been shown since the field last was. These were seen on the
// European game (BO5P): X on the world map, then Right through the nine
// pages and back to the first. With another release than the European or
// the American, nothing is known to be shown (Shown::Other).
#pragma once

#include <array>
#include <cstdint>

#include "game/opening_skip.h"
#include "game/release.h"

namespace bd::game {

class MenuWheel {
 public:
  // The buttons, as bits of the DS's button register (input::bit()).
  static constexpr std::uint32_t kA = 1u << 0, kB = 1u << 1, kRight = 1u << 4, kLeft = 1u << 5, kUp = 1u << 6, kDown = 1u << 7, kX = 1u << 10;

  struct Addresses {
    std::uint32_t scene_pointer;
    // The field's scene: as a save is loaded, and as it is made again when
    // the menu closes.
    std::array<std::uint32_t, 2> field_tables;
    // The bar's pages: Psynergy, Djinn, Items, Status, Encyclopedia, Djinn
    // lexicon, Atlas, Settings, Save (Right goes from the last to the first).
    std::array<std::uint32_t, 9> page_tables;
    std::uint32_t turning_table;
    // Screens opened from the bar whose choices run along a row, as the
    // scene's virtual table tells them (seen pressing A, Right and Down
    // through the menu): Psynergy's "whose Psynergy" row and a member's
    // Psynergy; Items' "whose items" row, a member's items and what to do
    // with one (and the scenes going from one to the next); a question's yes
    // and no (seen saving over a file: "Diese Datei überschreiben?"). A turn
    // there is Right or Left; in any other screen opened from the bar (the
    // Djinn's rows, one for each member, the save files, ...) Down or Up.
    std::array<std::uint32_t, 8> row_tables;
    // The screens of a shop, opened by talking to its keeper on the field
    // (seen buying and selling at Tüftlers Laden): its bar (buy, sell, ...),
    // the list of what it has, the scene between them, whom it is for, how
    // many (a slider: Right more, Left fewer), the keeper's greeting; whose
    // item is sold, that member's items and the scene between them. Their
    // choices run along a row. These, and a question's yes and no (the last
    // of row_tables: also an inn's "Wollt ihr hier übernachten?"), are the
    // game's menu too when they come from the field: there the wheel and the
    // clicks work as in the menu.
    std::array<std::uint32_t, 9> shop_tables;
  };
  // The European release's (BO5P, ROM version 0), as seen; the American's
  // (BO5E) are the same tables, 0x1A0 bytes lower (overlay 0 is loaded 0xC0
  // bytes lower and its code before them is 0xE0 bytes shorter; the same for
  // the menu's overlay after it), as the code that makes each scene shows.
  static constexpr Addresses kEurope{
      kEuropeGame.scene_pointer,
      kEuropeGame.field_tables,
      {0x021DF858, 0x021DF790, 0x021DFB50, 0x021DFB28, 0x021DF920, 0x021DF8F8, 0x021DF8D0, 0x021DF880, 0x021DF8A8},
      0x021DF714,
      {0x021E0448, 0x021FBF34, 0x021E0614, 0x021DFB78, 0x021E0CC0, 0x021FBE54, 0x021DF808, 0x021E03D0},
      {0x021DFA38, 0x021E0AF4, 0x021DF9C0, 0x021E04A4, 0x021E0874, 0x021FB980, 0x021E0670, 0x021E0C08,
       0x021DF970},
  };
  static constexpr Addresses kUsa{
      kUsaGame.scene_pointer,
      kUsaGame.field_tables,
      {0x021DF6B8, 0x021DF5F0, 0x021DF9B0, 0x021DF988, 0x021DF780, 0x021DF758, 0x021DF730, 0x021DF6E0, 0x021DF708},
      0x021DF574,
      {0x021E02A8, 0x021FBD94, 0x021E0474, 0x021DF9D8, 0x021E0B20, 0x021FBCB4, 0x021DF668, 0x021E0230},
      {0x021DF898, 0x021E0954, 0x021DF820, 0x021E0304, 0x021E06D4, 0x021FB7E0, 0x021E04D0, 0x021E0A68,
       0x021DF7D0},
  };

  static constexpr std::uint32_t kPressFrames = 4, kGapFrames = 4;
  // After X, the menu takes this long at most to show its first page; turns
  // in the meantime are not kept (the one that opened it is spent).
  static constexpr std::uint32_t kMostOpeningFrames = 60;
  // Turns kept to go on with at most, each way: a quick spin of the wheel
  // does not leave the menu turning its pages for seconds.
  static constexpr int kMostWaiting = 3;

  enum class Shown { Field, Page, Turning, Other };
  static Shown shown(const GuestMemory& memory);
  // The virtual table of the scene the game runs, or 0 (for the log).
  static std::uint32_t scene_table(const GuestMemory& memory);
  // In a screen opened from the bar (Shown::Other): the button a turn down
  // presses, kRight along a row, else kDown (up: kLeft or kUp).
  static std::uint32_t next_button(const GuestMemory& memory);

  // Once a frame, before the game's next one: `turns` are the notches the
  // wheel was turned since the last frame (down positive), `held` what the
  // player holds; returns what the game is to be given. `allowed`: false
  // while a battle runs: turns then press Right and Left for the battle's
  // commands, and a press of the wheel is dropped. `close`: the wheel was
  // pressed, which closes the menu if a page of its bar is shown (or once
  // the bar has turned to one); elsewhere it does nothing.
  // `click`: the button a click of the mouse stands for (kA, kB; clicks()),
  // pressed after the turns still waiting, in the menu and in a battle;
  // elsewhere it is dropped.
  // `free`: the field's shortcuts are shown (the player walks): the field,
  // whatever scene the game's pointer still names (after a message or a
  // question it can stay on that scene while the field goes on).
  std::uint32_t frame(const GuestMemory& memory, std::uint32_t held, int turns, bool allowed, bool close = false,
                      std::uint32_t click = 0, bool free = false);

  // Whether the last frame() was in the game's menu (its bar, a screen
  // opened from it, once it has opened) or in a battle: there a click is a
  // button (clicks()), not a touch.
  bool menu_shown() const { return menu_shown_; }
  // Whether, there, a click beside the game's elements is A (the menu's bar,
  // the screens whose choices run along a row: kRowTables, a question's yes
  // and no; and battles). The other screens opened from the bar (the Djinn's
  // rows, the status screen, the save files, the encyclopedia, the Djinn
  // lexicon, the atlas, the settings) show their choices as rows of text
  // drawn in 2D, which the game takes touches on: there a click on the touch
  // screen is always a touch, and A only beside it (game/menu_click.h).
  bool confirms_beside() const { return confirms_beside_; }

  enum class Mouse { Left, Right };
  // What a click of a mouse button stands for: kA (left) or kB (right) when
  // `on` (the setting) and the menu or a battle is shown (`menu`, as
  // menu_shown()), unless it is on one of Silver Dawn's own things in the
  // window (`on_own`: the side column's plates, the quick heal's slot), which
  // the click is for; else 0: the left button is the stylus, the right one
  // nothing (on the field it holds the Psynergy wheel).
  static std::uint32_t clicks(bool on, bool menu, bool on_own, Mouse button);

  // Whole notches from SDL's wheel amounts, which a touchpad gives in parts:
  // `rest` keeps what is left over between calls. `y` is up positive (as
  // SDL gives it), the notches down positive; `flipped`: the system turns
  // the wheel's direction round (SDL_MOUSEWHEEL_FLIPPED).
  static int notches(float& rest, float y, bool flipped);

  int waiting() const { return waiting_; }
  // The button whose press began in the last frame(), or 0 (for the log).
  std::uint32_t began() const { return began_; }
  // Whether that press is a click's (not a turn's or the wheel's press).
  bool began_click() const { return began_click_; }

 private:
  int waiting_ = 0;
  bool closing_ = false;
  bool in_battle_ = false;  // The last frame() was in a battle.
  bool in_menu_ = false;    // The menu's bar was shown since the field last was.
  bool menu_shown_ = false;
  bool confirms_beside_ = false;
  std::uint32_t clicking_ = 0;  // A click's button, waiting to be pressed.
  bool began_click_ = false;
  std::uint32_t pressing_ = 0, began_ = 0;  // The button being pressed, or let go.
  std::uint32_t press_left_ = 0, gap_left_ = 0, opening_left_ = 0;
};

}  // namespace bd::game
