// Controller glyphs: which layout a controller has, and how its buttons are
// shown (input/pad_glyphs.h).
#include "input/pad_glyphs.h"
#include "test.h"

using bd::input::Glyph;
using bd::input::pad_button_name;
using bd::input::pad_glyph;
using bd::input::pad_style;
using bd::input::PadStyle;

TEST(pad_styles_follow_the_controller_type) {
  CHECK(pad_style("xboxone") == PadStyle::Xbox);
  CHECK(pad_style("xbox360") == PadStyle::Xbox);
  CHECK(pad_style("standard") == PadStyle::Xbox);  // Unknown ones copy the Xbox layout.
  CHECK(pad_style("") == PadStyle::Xbox);
  CHECK(pad_style("ps4") == PadStyle::PlayStation && pad_style("ps5") == PadStyle::PlayStation &&
        pad_style("PS3") == PadStyle::PlayStation);
  CHECK(pad_style("switchpro") == PadStyle::Nintendo && pad_style("joyconpair") == PadStyle::Nintendo);
  // The Steam Deck's own controls: Valve's vendor and the Deck's product,
  // or the name, whatever type SDL gives them.
  CHECK(pad_style("xbox360", 0x28DE, 0x1205) == PadStyle::SteamDeck);
  CHECK(pad_style("standard", 0, 0, "Steam Deck Controller") == PadStyle::SteamDeck);
  CHECK(pad_style("xbox360", 0x28DE, 0x1102) == PadStyle::Xbox);  // Another Valve controller.
  // As SDL sees the Deck through Steam Input (Game Mode): the real
  // controls' vendor and product and the name "Steam Deck", given by Steam.
  CHECK(pad_style("xbox360", 0x28DE, 0x1205, "Steam Deck") == PadStyle::SteamDeck);
  // Steam Input's virtual controller without them: the Deck's on a Steam
  // Deck, else (a controller elsewhere through Steam) the Xbox layout.
  CHECK(pad_style("xbox360", 0x28DE, 0x11FF, "Steam Virtual Gamepad", true) == PadStyle::SteamDeck);
  CHECK(pad_style("xbox360", 0x28DE, 0x11FF, "Steam Virtual Gamepad") == PadStyle::Xbox);
  // A PlayStation controller plugged into a Deck stays one.
  CHECK(pad_style("ps5", 0x054C, 0x0CE6, "DualSense Wireless Controller", true) == PadStyle::PlayStation);
}

TEST(pad_glyphs_show_the_buttons_as_printed) {
  // The bottom button: A on Xbox (green) and the Deck, the cross on
  // PlayStation, B on Nintendo.
  CHECK(pad_glyph("a", PadStyle::Xbox).shape == Glyph::Shape::Face && pad_glyph("a", PadStyle::Xbox).text == "A" &&
        pad_glyph("a", PadStyle::Xbox).colour != 0);
  CHECK(pad_glyph("a", PadStyle::SteamDeck).text == "A");
  CHECK(pad_glyph("a", PadStyle::PlayStation).shape == Glyph::Shape::Cross);
  CHECK(pad_glyph("b", PadStyle::PlayStation).shape == Glyph::Shape::Circle);
  CHECK(pad_glyph("x", PadStyle::PlayStation).shape == Glyph::Shape::Square);
  CHECK(pad_glyph("y", PadStyle::PlayStation).shape == Glyph::Shape::Triangle);
  CHECK(pad_glyph("a", PadStyle::Nintendo).text == "B" && pad_glyph("b", PadStyle::Nintendo).text == "A");
  CHECK(pad_glyph("x", PadStyle::Nintendo).text == "Y" && pad_glyph("y", PadStyle::Nintendo).text == "X");
  // Shoulders, sticks and the small buttons.
  CHECK(pad_glyph("leftshoulder", PadStyle::Xbox).text == "LB");
  CHECK(pad_glyph("leftshoulder", PadStyle::PlayStation).text == "L1");
  CHECK(pad_glyph("leftshoulder", PadStyle::Nintendo).text == "L");
  CHECK(pad_glyph("lefttrigger", PadStyle::Nintendo).text == "ZL");
  CHECK(pad_glyph("rightstick", PadStyle::SteamDeck).text == "R3");
  CHECK(pad_glyph("start", PadStyle::Xbox).text == "Menu" && pad_glyph("start", PadStyle::PlayStation).text == "Options" &&
        pad_glyph("start", PadStyle::Nintendo).text == "+");
  CHECK(pad_glyph("back", PadStyle::Nintendo).text == "-");
  CHECK(pad_glyph("paddle2", PadStyle::SteamDeck).text == "L4");
  CHECK(pad_glyph("paddle1", PadStyle::SteamDeck).text == "R4" && pad_glyph("paddle3", PadStyle::SteamDeck).text == "R5" &&
        pad_glyph("paddle4", PadStyle::SteamDeck).text == "L5");
  CHECK(pad_glyph("guide", PadStyle::SteamDeck).text == "Steam" && pad_glyph("misc1", PadStyle::SteamDeck).text == "...");
  CHECK(pad_glyph("leftshoulder", PadStyle::SteamDeck).text == "L1" &&
        pad_glyph("lefttrigger", PadStyle::SteamDeck).text == "L2");
  CHECK(pad_glyph("start", PadStyle::SteamDeck).text == "Menu" && pad_glyph("back", PadStyle::SteamDeck).text == "View");
  CHECK(pad_glyph("dpup", PadStyle::Xbox).shape == Glyph::Shape::DpadUp);
  CHECK(pad_glyph("something", PadStyle::Xbox).shape == Glyph::Shape::Plain);
  // Their names, for text.
  CHECK(pad_button_name("a", PadStyle::PlayStation) == "Cross");
  CHECK(pad_button_name("dpleft", PadStyle::Nintendo) == "D-pad left");
  CHECK(pad_button_name("b", PadStyle::Xbox) == "B");
  // The default bindings each have a glyph of their own kind.
  for (const char* b : {"a", "b", "x", "y", "leftshoulder", "rightshoulder", "start", "back", "dpup", "dpdown", "dpleft",
                        "dpright"})
    for (const PadStyle s : {PadStyle::Xbox, PadStyle::PlayStation, PadStyle::Nintendo, PadStyle::SteamDeck})
      CHECK(pad_glyph(b, s).shape != Glyph::Shape::Plain);
}
