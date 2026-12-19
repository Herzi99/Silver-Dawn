// The side column's panel as a menu of the game's own (Silver Dawn): the
// party, each with the game's face picture, a name plate of its windows, the
// name in its font and bars for HP and PP, on the parchment of its speech
// windows. Everything drawn is read from the player's ROM; the numbers come
// from the game's memory (ui/party_view.h) each frame.
//
// It is drawn into a picture of kWidth by kHeight pixels, twice the DS's
// pixels across and down for the panel's size (the faces at their own 64 by
// 64), then shown in the panel as the screens are.
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "assets/font.h"
#include "assets/screen_picture.h"
#include "rom/rom.h"
#include "ui/party_view.h"

namespace bd::app {

class SideMenu {
 public:
  static constexpr int kWidth = 204, kHeight = 278;
  // Below the party: the Djinn and treasure trackers' lines, plates to click.
  static constexpr int kDjinnY = 228, kDjinnH = 20;
  static constexpr int kTreasureY = 252, kTreasureH = 20;

  // Reads the pieces from the ROM; false (and why) when one is missing.
  bool load(const rom::Rom& rom, std::string& why);
  bool loaded() const { return loaded_; }

  // Draws the party into `rgba` (kWidth by kHeight, four bytes a pixel),
  // and below it the Djinn found of `djinn_most` and the chests opened of
  // `chests_most`, named `chests_name` (none for -1). True when it changed
  // since the last call.
  bool draw(const std::vector<ui::PartyMember>& party, int djinn, int djinn_most, int chests, int chests_most,
            const std::string& chests_name, std::vector<std::uint8_t>& rgba);

  // The face for each of the eight playable characters, by their number.
  static constexpr int kCharacters = 8;

 private:
  struct Canvas;
  void draw_window(Canvas& c, int x, int y, int w, int h) const;
  void draw_plate(Canvas& c, int x, int y, int w) const;
  void draw_box(Canvas& c, int x, int y, int w, int h) const;
  int text_width(const std::string& text) const;
  void draw_text(Canvas& c, const std::string& text, int x, int y, std::uint32_t colour, std::uint32_t outline) const;

  bool loaded_ = false;
  std::array<std::optional<assets::Picture>, kCharacters> faces_;
  assets::Picture window_, plates_, boxes_;
  std::optional<assets::Font> font_;
  std::string last_;  // What was drawn last, to tell a change.
};

}  // namespace bd::app
