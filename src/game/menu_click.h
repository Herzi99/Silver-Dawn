// A click of the left mouse button in the game's menu and in battles
// (Silver Dawn; the setting "Clicks confirm in menus", game/menu_wheel.h):
// on one of the game's own elements (an icon of the menu's bar, a member's
// face, an entry of a list, a battle command, the B button at the bottom
// right, ...) it is the stylus, as a touch there is on a DS: the game
// selects, opens or goes back as it does for a touch. Elsewhere it is A,
// which confirms what the mouse wheel chose; on the screens of rows of text
// (MenuWheel::confirms_beside()) the whole touch screen is the game's, and A
// is a click beside it. A press that moves before it is
// let go is always the stylus: a drag, as the game takes one (the party's
// order on the status screen, Djinn from one member to another, ...).
//
// The elements are what the game draws for them: its menus and battle
// commands are 3D, drawn flat (MenuElements::Polygon::flat), and each
// element is one square-ish polygon with a texture of its own; the panels,
// the bar's rail and the message box are made of many pieces of one shared
// texture, and the text is 2D. These were seen in the 3D scenes of the
// European game (BO5P): the menu's bar (its icons 32 by 32, the B button 24
// by 32), the screens opened from it (faces 32 by 32, the lists' icons),
// and a battle's commands (32 by 32), the yes and no of a question (32 by
// 32). The party's figures on the status screen, and the menu's other
// models, are elements too (in the menu, not in a battle, where the
// battle's scene is 3D): a press on one is the stylus at once, so that a
// drag of it begins where the game expects it. Nothing here depends on the game's
// addresses: it reads the 3D hardware's picture, the same in every release.
#pragma once

#include <cstdint>
#include <optional>
#include <vector>

namespace bd::game {

class MenuElements {
 public:
  struct Point {
    int x = 0, y = 0;
  };
  struct Polygon {
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;  // Its box on the screen, in pixels (x1, y1 past it).
    std::uint32_t texture = 0;          // The texture parameter word.
    bool flat = false;                  // Drawn without perspective (menus and HUD).
    // Its corners on the screen, in order around it (a model's polygons).
    std::vector<Point> corners;
    int s0 = 0, t0 = 0, s1 = 0, t1 = 0;  // The part of its texture it shows, in texels.
  };
  struct Box {
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    bool operator==(const Box&) const = default;
  };
  struct Element {
    Box box;
    std::vector<Point> corners;  // None: all of the box.
  };
  // An element is kLeast to kMost pixels wide and high (the icons are 32,
  // the B button 24 by 32; a panel's corner pieces are smaller, its middle
  // pieces longer).
  static constexpr int kLeast = 12, kMost = 48;
  static constexpr int kScreenWidth = 256, kScreenHeight = 192;
  // The menu's buttons that are panels: made, as the other panels are, of
  // pieces of the one texture the menu's panels share, but of their own part
  // of it (s0, t0 up to s1, t1, in texels): the brown panel with a gold edge
  // of "Mit L verknüpfen" (a member's Psynergy: L's shortcut). The labels
  // (above the bar), the message box, the coins' panel and the bar's rail
  // are other parts of it. Its pictures, not its words: the same in every
  // language.
  struct Part {
    int s0, t0, s1, t1;
  };
  static constexpr Part kButtonParts[] = {{0, 24, 16, 40}};

  // The elements among a frame's polygons: flat, textured, of a texture no
  // other flat polygon has, of an element's size, on the screen. With
  // `models` (the menu, not a battle, where the battle's scene is in 3D),
  // each polygon not flat too: the menu's models, the party's figures on
  // the status screen and the Djinn, which are touched and dragged; and the
  // pieces of a button panel (kButtonParts).
  static std::vector<Element> find(const std::vector<Polygon>& polygons, bool models);
  // In a battle, while a target is chosen, the game draws a ring around it:
  // one flat square polygon showing all of a texture of its own of
  // kRingTexels (64) or more, kLeastRing to kMostRing pixels wide and high:
  // it pulses, as large as the target and smaller (62 seen around a Ratte,
  // 78 and less than 40 around a Drohnenbiene); the icons show textures of
  // 32. Then what is shown in 3D is the targets (the
  // battle's ground is not drawn), and a touch on one chooses it, as on a
  // DS: ring() tells it, and the caller has find() take the models then. The
  // ring blinks (it is not drawn in every other few frames): the caller keeps
  // it for kRingFrames after it was last seen (seen gone for 45 frames).
  static constexpr int kLeastRing = 16, kMostRing = 160, kRingTexels = 64;
  static constexpr int kRingFrames = 120;
  static bool ring(const std::vector<Polygon>& polygons);
  // The elements among the sprites of the engine on the touch screen (its
  // 128 entries' first two attribute halves, attr0 | attr1 << 16): square
  // ones of 16 or 32 pixels, shown, not a window's. In a battle the B
  // button is one (32 by 32, at the bottom right); the text is in sprites
  // of 32 by 16 and 64 by 32, which are not.
  static std::vector<Element> sprites(const std::vector<std::uint32_t>& attributes);
  static bool on(const std::vector<Element>& elements, int x, int y);
  // Where a touch for a click at x, y is to go: an element's centre, if the
  // click is on one of the icons and buttons or up to kMargin pixels beside
  // one (the nearest; the game takes touches on a little less than what it
  // draws, so that a click near an icon's edge would miss it); the point
  // itself on a model. None: on no element.
  static constexpr int kMargin = 4;
  struct Aim {
    int x = 0, y = 0;
  };
  static std::optional<Aim> aim(const std::vector<Element>& elements, int x, int y);
};

class MenuClick {
 public:
  struct Point {
    int x = 0, y = 0;
  };
  // DS pixels the pointer moves, while held, before a press is a drag.
  static constexpr int kDragDistance = 4;

  // A press of the left button. `confirms`: it was taken for the menu
  // (MenuWheel::clicks() gave kA); `at`: where on the touch screen (none:
  // off it); `on_element`: there is one of the game's elements there.
  // Pressed on an element (or not taken for the menu), it is the stylus at
  // once; else it waits to be let go (A) or moved (a drag).
  // `aim`: where on the element the touch goes (its centre), as long as
  // the pointer stays within kDragDistance of where it was pressed.
  void press(bool confirms, std::optional<Point> at, bool on_element, std::optional<Point> aim = std::nullopt);

  // What the game is to be given, each time the mouse is looked at: whether
  // the stylus touches and where, and whether A is to be pressed (once, as
  // a click that waited is let go without moving).
  struct Given {
    bool touching = false;
    Point at;
    bool confirm = false;
  };
  Given sample(bool held, std::optional<Point> at);

  bool waiting() const { return state_ == State::Waiting; }
  bool dragging() const { return state_ == State::Dragging; }

 private:
  enum class State { Stylus, Waiting, Dragging };
  State state_ = State::Stylus;
  std::optional<Point> start_, aim_;
};

}  // namespace bd::game
