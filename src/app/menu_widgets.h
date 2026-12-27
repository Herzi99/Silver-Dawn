// Widgets in the launcher's look, as Silver Dusk's mod kit has it: wooden
// planks behind, cards of parchment in a brown frame, with small capitals
// over what they hold; blue buttons in a gold frame for what does
// something, pills for a choice (the one taken yellow), blue ribbons for the
// pages and the chapters, and a large gold button for Play. Text on wood and
// on the blue cards is light, on parchment dark ink. For the launcher and
// the settings book; without a look (null) they are ImGui's own.
#pragma once

#include <SDL3/SDL.h>

#include <string>
#include <vector>

#include "app/gui.h"
#include "app/menu_skin.h"
#include "imgui.h"

namespace bd::app::menu {

// What drawing in the launcher's look needs. Without it (null), the widgets
// below fall back to ImGui's own.
struct Look {
  MenuSkin* skin = nullptr;
  SDL_Renderer* renderer = nullptr;
  Gui* gui = nullptr;
};

// The look's colours, as the mod kit's.
namespace colour {
inline const ImVec4 kWood(0.478f, 0.306f, 0.165f, 1.0f);       // The planks,
inline const ImVec4 kWoodGap(0.420f, 0.267f, 0.137f, 1.0f);    // and the lines between them.
inline const ImVec4 kDarkWood(0.290f, 0.184f, 0.090f, 1.0f);   // The column of pages, the message bar.
inline const ImVec4 kGold(0.788f, 0.635f, 0.290f, 1.0f);       // Frames.
inline const ImVec4 kBrightGold(0.949f, 0.788f, 0.298f, 1.0f); // The choice taken, Play, the chosen page's frame.
inline const ImVec4 kPaper(0.957f, 0.910f, 0.800f, 1.0f);      // Cards,
inline const ImVec4 kPaperLight(0.984f, 0.953f, 0.875f, 1.0f); // lines in them, choices not taken,
inline const ImVec4 kPaperEdge(0.776f, 0.541f, 0.388f, 1.0f);  // their frame,
inline const ImVec4 kPaperLine(0.886f, 0.749f, 0.639f, 1.0f);  // and the thin line inside it.
inline const ImVec4 kInk(0.227f, 0.165f, 0.110f, 1.0f);        // Text on parchment,
inline const ImVec4 kInkSoft(0.478f, 0.353f, 0.251f, 1.0f);    // a few words under it,
inline const ImVec4 kTitle(0.604f, 0.420f, 0.298f, 1.0f);      // and a card's small capitals.
inline const ImVec4 kLight(0.965f, 0.906f, 0.741f, 1.0f);      // Text on wood.
inline const ImVec4 kLightSoft(0.749f, 0.682f, 0.525f, 1.0f);  // A few words on wood.
inline const ImVec4 kBlue(0.184f, 0.427f, 0.722f, 1.0f);       // Buttons, the chosen ribbon.
inline const ImVec4 kNavy(0.114f, 0.247f, 0.451f, 1.0f);       // Ribbons, the card of the game chosen,
inline const ImVec4 kNavyEdge(0.247f, 0.373f, 0.580f, 1.0f);   // their frame,
inline const ImVec4 kNavyText(0.541f, 0.643f, 0.812f, 1.0f);   // and what is pale on them.
inline const ImVec4 kGood(0.184f, 0.353f, 0.133f, 1.0f);       // Good news: green on light green,
inline const ImVec4 kGoodFill(0.910f, 0.949f, 0.863f, 1.0f);
inline const ImVec4 kGoodEdge(0.357f, 0.604f, 0.290f, 1.0f);
inline const ImVec4 kBad(0.600f, 0.137f, 0.086f, 1.0f);        // bad news: red on light red.
inline const ImVec4 kBadFill(0.984f, 0.886f, 0.851f, 1.0f);
inline const ImVec4 kBadEdge(0.776f, 0.290f, 0.204f, 1.0f);
}  // namespace colour

// What a card is: one of parchment, the blue one of the game chosen, a line
// in a list on a card (`ListChosen`: the one chosen, in gold), a line of the
// settings, or good or bad news in a box of its own. `Inside`: nothing is
// drawn, what is in it lies on parchment the caller has drawn.
enum class Card { Paper, Blue, List, ListChosen, Setting, Good, Bad, Inside };

// Labels and texts are shown in the program's language (i18n::tr).
// A choice: true when clicked.
bool choice_button(const Look* look, const char* label, bool chosen, ImVec2 size = ImVec2(0, 0));
// A page or a chapter, on a ribbon: true when clicked. `mark`: a ◆ before
// the name, as the pages have; a width of 0 fits the name. `detail`, if
// any, at its right in smaller text (already in the program's language):
// how far along it is.
bool ribbon_button(const Look* look, const char* label, bool chosen, ImVec2 size = ImVec2(0, 0), bool mark = false,
                   const char* detail = nullptr);
// A button that does something: true when clicked. On the blue card, in a
// gold frame only.
bool action_button(const Look* look, const char* label, ImVec2 size = ImVec2(0, 0));
// The gold button of what matters most: Play, Update now. `mark`: a ◆ at
// each side, as Play has; `refresh`: the arrows of an update before it.
bool gold_button(const Look* look, const char* label, ImVec2 size, bool mark, bool refresh = false);
// Text in bold: dark on parchment, light on wood and on the blue card.
void label(const Look* look, const char* text);
// A few words in smaller, softer text.
void small_text(const Look* look, const char* text);
// The small capitals over what a card holds ("YOUR SAVE").
void title(const Look* look, const char* text);
// A bar of how far something is, 0 to 1; below 0, a bar that only moves.
void progress(const Look* look, float fraction, float height);
// A ◆ at `centre`.
void diamond(ImDrawList* list, ImVec2 centre, float radius, ImU32 colour);

// A controller's button as printed on it (input/pad_glyphs.h), drawn from
// simple shapes `height` high with its left edge at `at` (its top). Returns
// its width; pad_glyph_width() gives it without drawing.
float pad_glyph(ImDrawList* list, ImVec2 at, float height, const input::Glyph& glyph);
float pad_glyph_width(float height, const input::Glyph& glyph);

// A line of a list on a card, across its width, that can be clicked: in
// gold when `chosen`. `detail`, if any, at its right in softer text. The
// label is shown as it is given (already in the program's language).
bool list_button(const Look* look, const char* id, const std::string& label, bool chosen, const std::string& detail = {});
// A page's title in small capitals, larger, in the middle of the card (or
// the wood) it is on.
void heading(const Look* look, const char* text);
// A thin line across a card, between what is above and below it.
void rule(const Look* look);
// A board of dark wood in a gold frame across `where`, as the game's menu
// stands on over the game; with `planks`, the launcher's planks on it.
void draw_board(ImDrawList* list, const ImRect& where, bool planks);

// A card: what is drawn between begin_card and end_card lies on one, across
// the width of the window it is in. Returns whether it is hovered.
void begin_card(const Look* look, Card card);
bool end_card(const Look* look);
// A line of the settings: a card of its own.
void begin_strip(const Look* look);
bool end_strip(const Look* look);
// Good or bad news, in a box of its own (in the look) or coloured.
void result(const Look* look, bool good, const std::string& text);

// The planks across `where`.
void draw_wood(ImDrawList* list, const ImRect& where);
// The message bar in `where`, with `text` (wrapped) on it.
void message_bar(const Look* look, ImDrawList* list, const ImRect& where, const std::string& text);


// Movements (ui/motion.h), the same in every widget, each kept by its ImGui
// id. With Reduce animations, nothing slides, grows or shakes: what changes
// does at once, or fades.

// A row or column of choices or ribbons of which one is chosen (the pages,
// the settings' chapters, a setting's values): the chosen one's pill glides
// to the one chosen next. With `toggle` (a setting's On and Off), the pill
// is a knob that squashes and stretches as it slides. Between begin_glide
// and end_glide, choice_button and ribbon_button are part of it; other
// widgets are drawn as always. Without a look, nothing changes.
void begin_glide(const Look* look, const char* id, bool toggle = false);
void end_glide();

// For what cannot be undone (bindings back to their defaults, say): a
// button that is held to confirm, with a fill that grows for
// motion::kHold. Let go earlier, nothing happens and it says "Hold to
// confirm" for a moment. The mouse, Enter and a controller's A hold it
// alike. True the frame it fires.
bool hold_button(const Look* look, const char* label, ImVec2 size = ImVec2(0, 0));

// What a long action's button shows while it runs: how far it is (0 to 1;
// below 0, a bar that only moves) and, if given, a few words on the bar in
// place of the share done (already in the program's language). `failed`:
// once it stops, whether it went wrong.
struct Running {
  bool running = false;
  float fraction = -1.0f;
  bool failed = false;
  std::string text;
};
enum class ButtonKind { Action, Gold };
// A button that becomes its own bar while what it started runs (the same
// place; `busy_width`, if not 0, the bar's width then, as an ImGui width:
// below 0, the room left less that), then for a moment a tick, or a shake
// when it failed, and the button again. True when clicked (only as a
// button).
bool progress_button(const Look* look, const char* label, ImVec2 size, const Running& run, float busy_width = 0.0f,
                     ButtonKind kind = ButtonKind::Action, bool refresh = false);

// Placeholders for what is still being fetched: while not `ready`, `lines`
// lines of pale bars where its text will be (false: draw nothing else);
// once ready, what is drawn until end_handoff() fades in over them (true:
// draw it). end_handoff() follows either way.
bool begin_handoff(const Look* look, const char* id, bool ready, int lines);
void end_handoff();

// Popups that grow from what opened them and shrink back into it when they
// close. open_popup opens `id` (ImGui::OpenPopup) from the item just drawn,
// or from `origin`; begin_popup and begin_popup_modal are ImGui's, and when
// they return true, end_popup ends it. A popup that has just closed is
// drawn shrinking for a moment by begin_popup itself.
void open_popup(const char* id);
void open_popup(const char* id, const ImRect& origin);
bool begin_popup(const char* id, ImGuiWindowFlags flags = 0);
bool begin_popup_modal(const char* name, bool* open, ImGuiWindowFlags flags = 0);
void end_popup();
// For a popup whose begin_popup is not called while it is closed: what
// begin_popup would do then (it shrinks away once).
void popup_closed(const char* id);

// The current window (between Begin and End, called just before End) grows
// from `origin` when it appears. For windows without child windows.
void grow_window(ImVec2 origin);
// A window that has children fades in instead: the alpha to push before its
// Begin, for the window `key` (1 when shown for a while).
float appear(const char* key);

// For a row of tabs drawn by other means (the trackers' elements): where
// the chosen one's pill is now, on its way to `target` (motion::kGlide);
// there at once the first time.
ImRect glide_rect(const char* id, const ImRect& target);

// What a part of a window shows, `value` (a page, a chapter): how far it has
// come in since it changed, 0 to 1, for it to fade in (motion::kFade) and
// come from the side of what was chosen. `order`: where what was chosen
// stands among the others (a page's place in the column); `from` is then
// -1 when it stands before the one shown before, 1 after, 0 the same.
float switched(const char* id, int value, int order, int* from = nullptr);
// How far from its place, in pixels, what switched() gives `shown` and
// `from` for is drawn now: along `along` (the way the choices are lined up,
// 0 or 1 each), and a little in from `in` (towards the content, likewise):
// none with fewer animations.
ImVec2 switched_offset(float shown, int from, ImVec2 along, ImVec2 in);

// A setting that is on or off, in ImGui's own look: a switch whose knob
// squashes as it slides. As ImGui::Checkbox: true when clicked, `on` turned.
bool toggle_switch(const char* label, bool* on);

// What was drawn in a draw list from a mark on, kept to be drawn again
// shrinking away once it is gone (the Psynergy wheel let go of, a popup
// closed).
class Ghost {
 public:
  struct Mark {
    int cmd = 0;
    unsigned idx = 0, vtx = 0;
  };
  static Mark mark(const ImDrawList* list);
  // What `list` holds from `from` on, to shrink towards `anchor`.
  void capture(const ImDrawList* list, Mark from, ImVec2 anchor);
  // From now on it goes.
  void start();
  // Draws it into `to` as it is now; false once it is gone.
  bool draw(ImDrawList* to);
  bool active() const { return going_; }

 private:
  struct Part {
    ImTextureRef texture;
    ImVec4 clip;
    std::vector<ImDrawVert> vertices;  // Triangles, three to each.
  };
  std::vector<Part> parts_;
  ImVec2 anchor_{};
  float time_ = 0.0f;
  double drawn_at_ = -1.0;  // ImGui's time when it was drawn last (below 0: not yet).
  bool going_ = false;
};
// What was drawn into `list` from `from` on, `scale` times as large around
// `anchor`, and `alpha` times as opaque.
void transform(ImDrawList* list, Ghost::Mark from, ImVec2 anchor, float scale, float alpha);

}  // namespace bd::app::menu
