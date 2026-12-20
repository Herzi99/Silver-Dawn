// The look of the in-game menu's Djinn and treasure trackers, "Psynergy
// seal": a dark blue board in a gold frame, a round seal of the progress at
// the left, and lists of rounded plates at the right, in the colours of the
// four elements. Everything is drawn with Dear ImGui's draw lists, in units
// of the design's 768 by 576 board (Look::u), so that it keeps its shape at
// any window size.
#pragma once

#include <string_view>

#include "imgui.h"

namespace bd::app::seal {

// The board's colours.
inline constexpr ImU32 kWood = IM_COL32(0x4a, 0x2f, 0x17, 255);     // The wood it lies on,
inline constexpr ImU32 kBoard = IM_COL32(0x13, 0x1c, 0x35, 255);    // the board.
inline constexpr ImU32 kPanel = IM_COL32(0x1b, 0x27, 0x48, 255);    // Panels on it.
inline constexpr ImU32 kPanelEdge = IM_COL32(0x3a, 0x47, 0x72, 255);
inline constexpr ImU32 kChosen = IM_COL32(0x2a, 0x3a, 0x66, 255);   // A chosen line.
inline constexpr ImU32 kGold = IM_COL32(0xc9, 0xa2, 0x4a, 255);     // The frame.
inline constexpr ImU32 kDarkGold = IM_COL32(0x6e, 0x5a, 0x2c, 255);  // Its inner line, rules.
inline constexpr ImU32 kBright = IM_COL32(0xf2, 0xc9, 0x4c, 255);   // Titles, progress.
inline constexpr ImU32 kRing = IM_COL32(0xf0, 0xb7, 0x2f, 255);     // Around what is chosen.
inline constexpr ImU32 kText = IM_COL32(0xe9, 0xdd, 0xc4, 255);
inline constexpr ImU32 kStrong = IM_COL32(0xf6, 0xe7, 0xbd, 255);   // Numbers.
inline constexpr ImU32 kQuiet = IM_COL32(0xbf, 0xae, 0x86, 255);    // Notes.
inline constexpr ImU32 kUnknown = IM_COL32(0xa8, 0x95, 0x7f, 255);  // What is still to find.
inline constexpr ImU32 kTick = IM_COL32(0x8f, 0xd1, 0x7f, 255);
// Venus, Mercury, Mars, Jupiter.
inline constexpr ImU32 kElements[4] = {IM_COL32(0xd9, 0xa2, 0x3a, 255), IM_COL32(0x3b, 0x8f, 0xd6, 255),
                                       IM_COL32(0xdc, 0x55, 0x30, 255), IM_COL32(0x93, 0x61, 0xc9, 255)};

// `colour` with its alpha times `alpha` (0 to 1).
ImU32 faded(ImU32 colour, float alpha);
// `colour` laid over `under` at `alpha`, as one solid colour: shapes of it
// that overlap do not show darker where they do.
ImU32 mixed(ImU32 colour, ImU32 under, float alpha);

// Where the board is in the window, and the size of a unit of the design.
struct Look {
  ImVec2 origin;
  float u = 1;
  ImVec2 at(float x, float y) const { return ImVec2(origin.x + x * u, origin.y + y * u); }
  float s(float v) const { return v * u; }
};

// The board for a window of `size` at `origin`: its background, its gold
// frame and the thin line inside it.
Look board(ImDrawList* draw, ImVec2 origin, ImVec2 size);

// Text of `size` units; bold is drawn twice, a little apart (the font has
// no bold). `spacing` is the room between letters, in units.
void text(ImDrawList* draw, const Look& look, ImVec2 at, float size, ImU32 colour, std::string_view s, bool bold = false,
          float spacing = 0);
ImVec2 text_size(const Look& look, float size, std::string_view s, bool bold = false, float spacing = 0);
// Wrapped to `width` units; returns its height, in units.
float wrapped(ImDrawList* draw, const Look& look, ImVec2 at, float width, float size, ImU32 colour, std::string_view s);

// An arc of a circle, `from` to `to` degrees (0 is right, 90 down), with
// round ends.
void arc(ImDrawList* draw, ImVec2 centre, float radius, float from, float to, ImU32 colour, float thickness);
// A circle of dashes `dash` long with `gap` between, in pixels.
void dashed_circle(ImDrawList* draw, ImVec2 centre, float radius, float dash, float gap, ImU32 colour, float thickness);

// A tick, a five-pointed star and a chest (open or shut) in the box from
// `min` to `max`.
void tick(ImDrawList* draw, ImVec2 min, ImVec2 max, ImU32 colour, float thickness);
void star(ImDrawList* draw, ImVec2 centre, float radius, ImU32 colour);
void chest(ImDrawList* draw, ImVec2 min, ImVec2 max, bool open);

// A rounded button with an outline, as a pill when its height allows; true
// when it was pressed. `fill` 0 leaves it clear. It can be reached with the
// keyboard and a controller, as other buttons.
bool pill(const Look& look, const char* id, ImVec2 min, ImVec2 max, std::string_view label, float size, ImU32 edge,
          ImU32 fill, ImU32 ink);

}  // namespace bd::app::seal
