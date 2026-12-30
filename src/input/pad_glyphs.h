// What a controller's buttons look like, so that the launcher, the settings
// and the hints can show a button as it is printed on the player's own
// controller: A, B, X and Y in their colours on an Xbox controller (and
// on most others), the four shapes on a PlayStation one, the letters in
// Nintendo's places (A on the right, B at the bottom), and the Steam Deck's
// letters and back buttons.
//
// A button is named as SDL names it (SDL_GetGamepadStringForButton: "a" is
// the button at the bottom of the four, "b" the right one, "x" the left one,
// "y" the top one, whatever is printed on them). The glyphs are drawn by the
// program itself from simple shapes (app/menu_widgets.h): no maker's art.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace bd::input {

enum class PadStyle { Xbox, PlayStation, Nintendo, SteamDeck };

// The style of a controller: from SDL's name for its type
// (SDL_GetGamepadStringForType: "xbox360", "xboxone", "ps3", "ps4", "ps5",
// "switchpro", "joyconleft", "joyconright", "joyconpair", "gamecube"...),
// its USB vendor and product, and its name. A Steam Deck's own controls are
// known by Valve's vendor and the Deck's product (or by name); anything
// unknown has the Xbox layout, which most controllers copy. On a Steam
// Deck (`on_steam_deck`: Steam says so, SteamDeck=1), Steam Input's virtual
// controller is taken to be the Deck's own controls too.
PadStyle pad_style(std::string_view type_name, std::uint16_t vendor = 0, std::uint16_t product = 0,
                   std::string_view name = {}, bool on_steam_deck = false);

// How a button is drawn.
struct Glyph {
  enum class Shape {
    Face,       // A round button with a letter (`text`) in `colour`.
    Cross,      // PlayStation's four shapes, drawn in `colour`.
    Circle,
    Square,
    Triangle,
    DpadUp,     // The direction pad with one arm marked.
    DpadDown,
    DpadLeft,
    DpadRight,
    Shoulder,   // A rounded bar with `text` (LB, L1, ZL...).
    Stick,      // A ring with `text` (LS, L3...).
    Small,      // A small round button with `text` (Menu, Options, +...).
    Plain,      // Only `text`: a button of no known kind.
  };
  Shape shape = Shape::Plain;
  std::string text;
  // The colour of the letter or shape (0xRRGGBB); 0 for the usual light one.
  std::uint32_t colour = 0;
};

// The glyph of the button SDL names `button` on a controller of `style`.
Glyph pad_glyph(std::string_view button, PadStyle style);

// The button's name as printed on such a controller, for text ("A",
// "Cross", "ZL", "Options", "D-pad up"): in English; the caller translates
// the words of it that are not letters.
std::string pad_button_name(std::string_view button, PadStyle style);

}  // namespace bd::input
