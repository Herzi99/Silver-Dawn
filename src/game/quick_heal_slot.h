// The quick heal's slot on the field's touch screen (Silver Dawn): the R
// shortcut at the top right shows the quick heal's icon instead of the
// Psynergy put on R, and without R's grey tab.
//
// What the game draws there (Golden Sun: Dark Dawn, BO5P), as sprites of the
// main engine (on the touch screen), 256 colours, mapped one-dimensionally:
//  - the frame: one sprite of 64 by 32 at about (219, -8). In it, rows 8 to
//    31: the square, kSquareWidth columns from its left edge (column 0, a
//    dark outer column; the interior from column 2, row 10: 21 by 18), whose
//    right column (kDivider) is the divider it shares with the tab right of
//    it, which bears the letter R and ends at the element's right edge; the
//    two rows under the frame (from row kShadowFrom) are its shadow;
//  - the Psynergy's icon: one sprite of 32 by 32 three pixels left of the
//    frame and four lower (none drawn when R has no Psynergy). Hidden, and
//    its tiles emptied as well, so that it never shows, whenever in a frame
//    the game writes its sprites.
// These were seen in the sprite attribute and video memory on the field.
//
// Each frame on the field, the frame's tiles are drawn anew, from the game's
// own pixels as it made them: the square alone, its right half the mirror
// of its left half (so that its right side is an outer edge, as its left
// is; the shadow rows go on to the new right end), moved right so that its
// right edge is where the tab's was, the icon in its interior; and the
// Psynergy's icon sprite is hidden. The icon is the game's own for Cure:
// while the quick heal is on, R is Cure for the game on the field
// (game::GameAddresses::shortcut_r()), so the game draws Cure's icon there, which
// is kept as it was drawn (and from one start to the next, by the program).
// Until then, Silver Dawn's own picture is shown (in colours of the sprite
// palette's free entries, kFirstColour on: free while they are 0 or what
// this wrote there; greyed, Cure's icon is drawn with grey copies of its
// colours there). The game
// still sees its own sprites: only what they show changes, so the slot
// scales, moves (the widescreen HUD) and fades with the game's picture. The
// tiles are written only when the game's change (it draws them anew when R
// changes), and what was written is known again, so that it is not taken for
// the game's. Greyed: the icon's colours as greys, when no one can heal.
#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "game/opening_skip.h"

namespace bd::game {

class QuickHealSlot {
 public:
  static constexpr std::uint32_t kDisplayControl = 0x04000000;
  static constexpr std::uint32_t kSprites = 0x07000000, kSpriteCount = 128;
  static constexpr std::uint32_t kSpriteTiles = 0x06400000;
  static constexpr std::uint32_t kSpritePalette = 0x05000200;

  static constexpr int kFrameWidth = 64, kFrameHeight = 32;
  static constexpr int kSquareWidth = 25, kDivider = kSquareWidth - 1, kMiddle = kDivider / 2;
  static constexpr int kInteriorX = 2, kInteriorY = 2;
  static constexpr int kShadowFrom = 17;  // Rows below this whose column 0 is empty are the shadow.
  // Where the frame sprite is looked for (from where it rests to the
  // screen's edge: it slides in from the right as the field comes back),
  // and the icon's from it (it slides in with it, up to kIconSlack
  // pixels apart).
  static constexpr int kLeastX = 200, kMostX = 256, kLeastY = -16, kMostY = 0;
  static constexpr int kIconDx = -3, kIconDy = 4, kIconSlack = 16;

  // The icon: kIconWidth by kIconHeight, a colour number each (0: none, 1
  // to kColours), and its colours (BGR 555).
  static constexpr int kIconWidth = 20, kIconHeight = 18, kColours = 9;
  static constexpr unsigned kFirstColour = 224;
  static const std::array<const char*, kIconHeight> kIcon;
  static const std::array<std::uint16_t, kColours> kIconColours;
  static std::uint16_t grey(std::uint16_t colour);

  // The frame as a picture of palette entries (0: none), row by row.
  using Picture = std::array<std::uint8_t, kFrameWidth * kFrameHeight>;
  // The game's own Psynergy icon (the icon sprite's pixels, row by row): the
  // quick heal shows the game's icon for Cure when it has it.
  using IconPicture = std::array<std::uint8_t, 32 * 32>;
  static constexpr unsigned kMostIconColours = 16;  // Entries from kFirstColour the slot may use.
  // The game's frame made into the quick heal's, with `icon` (its entries
  // through `remap`, if given) in the square's interior as the game places
  // it, or else Silver Dawn's own (in colours from kFirstColour); false if
  // it does not look like the R slot's.
  static bool compose(const Picture& game, Picture& out, const IconPicture* icon = nullptr,
                      const std::array<std::uint8_t, 256>* remap = nullptr);

  // Once a frame on the field (`shown`: the slot is to show the quick heal;
  // `usable`: someone can heal, else greyed). Returns whether the slot was
  // found and shows it. With `shown` false, what was changed is put back.
  // `cure`: the game's R shortcut is Cure now (game::QuickHeal::kCureShortcut),
  // so that the icon it draws in the slot is Cure's, to keep and show.
  bool frame(GuestMemory& video, bool shown, bool usable, bool cure = false);
  bool has_cure_icon() const { return have_cure_; }
  // Cure's icon kept from an earlier start (the game draws its R slot once
  // as the field is first shown, before R can be made Cure), with the
  // colours of the entries it uses: used only while the palette still has
  // them (bit 15 set for each entry it uses). And as now kept, with those
  // colours (false if none, or only the one loaded).
  void load_cure_icon(const IconPicture& icon, const std::array<std::uint16_t, 256>& colours);
  bool cure_icon(const GuestMemory& video, IconPicture& icon, std::array<std::uint16_t, 256>& colours) const;
  // Whether the slot showed the quick heal in the last frame() (and where,
  // on the DS's touch screen: x0 up to x1, y0 up to y1).
  bool showing() const { return showing_; }
  // Whether the game shows its field shortcuts now (R's frame at the top
  // right, as frame() looks for it): the player is free to act on the
  // field. Whatever the quick heal does.
  bool shortcuts_shown(const GuestMemory& video) const {
    Found found;
    return find(video, found);
  }
  // Where the game's R element is on the touch screen now (its frame
  // sprite, kFrameWidth by kFrameHeight, as far as it is on the screen):
  // x0 up to x1, y0 up to y1; false while it is not shown. A touch there
  // is the game's R shortcut for the game (it takes touches where its own
  // square was too, left of the square as moved here), so that while R is
  // Cure for it none may reach it: the game cannot cast Cure from a
  // shortcut, and goes wrong (it jumps to where there is no code).
  bool element(const GuestMemory& video, int& x0, int& y0, int& x1, int& y1) const;
  int x0() const { return box_[0]; }
  int y0() const { return box_[1]; }
  int x1() const { return box_[2]; }
  int y1() const { return box_[3]; }

  // A sprite's pixels as palette entries (256 colours, one-dimensional).
  static void read_picture(const GuestMemory& video, std::uint32_t tiles, Picture& out);
  static void write_picture(GuestMemory& video, std::uint32_t tiles, const Picture& picture);

 private:
  struct Found {
    int frame = -1, icon = -1;
    int x = 0, y = 0;
    std::uint32_t tiles = 0;  // Address of the frame's tiles.
    std::uint32_t icon_tiles = 0;  // And of the icon's.
  };
  bool find(const GuestMemory& video, Found& found) const;
  void put_back(GuestMemory& video);
  bool palette_free(const GuestMemory& video) const;

  bool showing_ = false;
  int box_[4] = {};
  // What was written: the frame's tiles (where, and the game's before), the
  // icon sprite's first attribute word (which, the game's, and ours), the
  // colours.
  std::uint32_t written_at_ = 0;
  Picture written_{}, games_{};
  int icon_sprite_ = -1;
  std::uint32_t icon_word_ = 0, icon_hidden_ = 0;
  // The icon's tiles, emptied (the game may draw its sprite again at any
  // time of a frame): where, and the game's.
  static constexpr std::uint32_t kIconBytes = 32 * 32;
  std::uint32_t icon_tiles_ = 0;
  std::vector<std::uint32_t> icon_games_;
  bool colours_written_ = false;
  std::array<std::uint16_t, kMostIconColours> colours_{};  // What was written there.
  // Cure's icon as the game drew it, and how the frame was last made (0
  // Silver Dawn's icon, 1 Cure's, 2 Cure's greyed).
  IconPicture cure_icon_{};
  bool have_cure_ = false;
  bool cure_loaded_ = false;  // From an earlier start, not yet seen drawn.
  std::array<std::uint16_t, 256> cure_colours_{};
  int made_as_ = -1;
};

}  // namespace bd::game
