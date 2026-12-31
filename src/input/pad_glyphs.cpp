#include "input/pad_glyphs.h"

#include <cctype>

namespace bd::input {
namespace {

// Valve's USB vendor, and the Steam Deck's built-in controls.
constexpr std::uint16_t kValve = 0x28DE;
constexpr std::uint16_t kSteamDeck = 0x1205;
// The virtual controller Steam Input puts in place of the real one (on a
// Steam Deck in Game Mode, the Deck's own controls). SDL usually reads the
// real one's vendor, product and name from Steam; when Steam does not give
// them, only this is seen.
constexpr std::uint16_t kSteamVirtualGamepad = 0x11FF;

// The face buttons' colours, as printed on the controllers that colour
// them: a plain colour each, no maker's art.
constexpr std::uint32_t kGreen = 0x5DBB4B, kRed = 0xE2483D, kBlue = 0x3D8BE2, kYellow = 0xF0C02F;
constexpr std::uint32_t kPink = 0xE07FB8, kTeal = 0x3FC0A6;

std::string lower(std::string_view text) {
  std::string out(text);
  for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return out;
}

}  // namespace

PadStyle pad_style(std::string_view type_name, std::uint16_t vendor, std::uint16_t product, std::string_view name,
                   bool on_steam_deck) {
  if ((vendor == kValve && product == kSteamDeck) || lower(name).find("steam deck") != std::string::npos)
    return PadStyle::SteamDeck;
  if (on_steam_deck && vendor == kValve && product == kSteamVirtualGamepad) return PadStyle::SteamDeck;
  const std::string type = lower(type_name);
  if (type.rfind("ps", 0) == 0) return PadStyle::PlayStation;
  if (type.find("switch") != std::string::npos || type.find("joycon") != std::string::npos ||
      type.find("gamecube") != std::string::npos)
    return PadStyle::Nintendo;
  return PadStyle::Xbox;
}

Glyph pad_glyph(std::string_view button, PadStyle style) {
  using Shape = Glyph::Shape;
  const bool ps = style == PadStyle::PlayStation, nintendo = style == PadStyle::Nintendo, deck = style == PadStyle::SteamDeck;
  // The four face buttons, by their place: bottom, right, left, top.
  const auto face = [&](int place) -> Glyph {
    if (ps) {
      static const Glyph kShapes[] = {{Shape::Cross, "", kBlue}, {Shape::Circle, "", kRed},
                                      {Shape::Square, "", kPink}, {Shape::Triangle, "", kTeal}};
      return kShapes[place];
    }
    // Nintendo prints B at the bottom, A on the right, Y on the left, X on
    // top; the others A, B, X, Y there. Only the Xbox layout colours them.
    static const char* const kNintendo[] = {"B", "A", "Y", "X"};
    static const char* const kOthers[] = {"A", "B", "X", "Y"};
    static const std::uint32_t kColours[] = {kGreen, kRed, kBlue, kYellow};
    return {Shape::Face, nintendo ? kNintendo[place] : kOthers[place], style == PadStyle::Xbox ? kColours[place] : 0};
  };
  if (button == "a") return face(0);
  if (button == "b") return face(1);
  if (button == "x") return face(2);
  if (button == "y") return face(3);
  if (button == "dpup") return {Shape::DpadUp, "", 0};
  if (button == "dpdown") return {Shape::DpadDown, "", 0};
  if (button == "dpleft") return {Shape::DpadLeft, "", 0};
  if (button == "dpright") return {Shape::DpadRight, "", 0};
  if (button == "leftshoulder") return {Shape::Shoulder, ps || deck ? "L1" : nintendo ? "L" : "LB", 0};
  if (button == "rightshoulder") return {Shape::Shoulder, ps || deck ? "R1" : nintendo ? "R" : "RB", 0};
  if (button == "lefttrigger") return {Shape::Shoulder, ps || deck ? "L2" : nintendo ? "ZL" : "LT", 0};
  if (button == "righttrigger") return {Shape::Shoulder, ps || deck ? "R2" : nintendo ? "ZR" : "RT", 0};
  if (button == "leftstick") return {Shape::Stick, ps || deck ? "L3" : "LS", 0};
  if (button == "rightstick") return {Shape::Stick, ps || deck ? "R3" : "RS", 0};
  if (button == "start") return {Shape::Small, ps ? "Options" : nintendo ? "+" : "Menu", 0};
  if (button == "back") return {Shape::Small, ps ? "Share" : nintendo ? "-" : "View", 0};
  if (button == "guide") return {Shape::Small, ps ? "PS" : nintendo ? "Home" : deck ? "Steam" : "Guide", 0};
  if (button == "touchpad") return {Shape::Small, "Touchpad", 0};
  // The Steam Deck's back buttons; other controllers' paddles by number.
  if (button == "paddle1") return {Shape::Shoulder, deck ? "R4" : "P1", 0};
  if (button == "paddle2") return {Shape::Shoulder, deck ? "L4" : "P2", 0};
  if (button == "paddle3") return {Shape::Shoulder, deck ? "R5" : "P3", 0};
  if (button == "paddle4") return {Shape::Shoulder, deck ? "L5" : "P4", 0};
  if (button == "misc1") return {Shape::Small, deck ? "..." : nintendo ? "Capture" : "Share", 0};
  return {Shape::Plain, std::string(button), 0};
}

std::string pad_button_name(std::string_view button, PadStyle style) {
  const Glyph g = pad_glyph(button, style);
  switch (g.shape) {
    case Glyph::Shape::Cross: return "Cross";
    case Glyph::Shape::Circle: return "Circle";
    case Glyph::Shape::Square: return "Square";
    case Glyph::Shape::Triangle: return "Triangle";
    case Glyph::Shape::DpadUp: return "D-pad up";
    case Glyph::Shape::DpadDown: return "D-pad down";
    case Glyph::Shape::DpadLeft: return "D-pad left";
    case Glyph::Shape::DpadRight: return "D-pad right";
    default: return g.text;
  }
}

}  // namespace bd::input
