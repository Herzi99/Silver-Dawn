// The R shortcut taken out of the game's menu (Silver Dawn): on the field R
// is the quick heal (game/quick_heal.h), so the player has no Psynergy
// shortcut on R. The menu's screen of a member's Psynergy (Psynergy, then a
// member) shows the shortcuts as a bar across the top of the touch screen,
// "Link with L or R", with L's tab and box at its left end and R's at its
// right; there R's tab and box are left out, the bar says "Link with L" (in
// every language), R puts nothing on R, and R's shortcut is kept empty
// whenever the menu is shown, so that no icon of an old one is drawn where
// its box was.
//
// Golden Sun: Dark Dawn (Europe, BO5P, and USA, BO5E, version 0; the
// same in both):
//   - the bar's tabs and boxes are flat polygons of the 3D picture (on the
//     touch screen), each with a texture of its own, as these texture words
//     (format, size and address in texture memory) name them: L's tab
//     kTabL (at x 0 to 36, y 32 to 64 once the bar has slid in), R's tab
//     kTabR (x 219 to 256), L's box 0x31230E80 (x 8 to 40, y 36 to 68),
//     R's box kBoxR (x 216 to 248). The same in every language and for
//     every member, as the screen's 3D was seen in a house; in an area
//     outside (the town before Patcher's Place) every one of these
//     textures lies 0x40000 bytes further on in texture memory (the words
//     0x8000 higher), which nds::GeometryEngine::LeftOut allows for. The bar itself, its text
//     (sprites) and the icon of L's Psynergy are drawn apart from them;
//   - the bar's text is text kBarText of data/msg/msg_field.dat<n> (one
//     file a language: game_text.h; the American release has English in
//     .dat1 and Spanish in .dat5, the others one text each; the button's picture is the control
//     0xF017 and '2' for L, '3' for R), and text kHelpText tells of the
//     shortcuts too. The game draws the bar's text from its left end; its
//     German has spaces in front to stand in the middle of the bar, and the
//     new texts here have as many as do that (the bar runs from x 36 to
//     220; a space is 4 pixels, a button's picture about 18, a letter of
//     kiaro1212 one more than it advances);
//   - R's shortcut: game::GameAddresses::shortcut_r().
// The texts are changed in the files the cartridge gives the game
// (cartridge_changes()): each file compressed again (rom::lz40_compress),
// which makes it a little smaller, and put in its own place in the ROM (the
// rest of its place 0), so that the file allocation table and everything
// else stay as they are; only a text exactly as the release has it is
// changed.
#pragma once

#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

#include "core/bytes.h"
#include "rom/rom.h"

namespace bd::game {

class RShortcut {
 public:
  static constexpr std::uint32_t kTabL = 0x31330C80, kTabR = 0x31330D80, kBoxR = 0x31230F00;
  static constexpr std::size_t kBarText = 273, kHelpText = 337;
  static constexpr int kFiles = 7;  // msg_field.dat1 to .dat7.

  struct TextChange {
    std::size_t text = 0;
    std::u16string_view from, to;
  };
  static std::span<const TextChange> text_changes();

  // `file`, a message file as decompressed (32-bit offsets, one a text, then
  // the texts, UTF-16 ending in 0), with each text that is exactly a
  // change's `from` made its `to`; the texts after it moved, and their
  // offsets with them. How many texts changed.
  static std::size_t change_texts(std::vector<std::uint8_t>& file);

  // What the cartridge is to read in place of the ROM's (nds::Cartridge::
  // change), for the texts: nothing for another release than the European
  // or the American.
  struct CartridgeChange {
    std::uint32_t offset = 0;
    std::vector<std::uint8_t> bytes;
  };
  static std::vector<CartridgeChange> cartridge_changes(const rom::Rom& rom);
};

}  // namespace bd::game
