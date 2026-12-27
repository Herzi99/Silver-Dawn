#include "app/menu_widgets.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "core/i18n.h"
#include "imgui_internal.h"
#include "ui/motion.h"

namespace bd::app::menu {
namespace {

// A card begun and not ended yet: its widgets go in front, its card, once
// its size is known, behind them. Cards in cards stack their splitters.
struct OpenCard {
  Card card;
  std::unique_ptr<ImDrawListSplitter> splitter;
  float left, right;  // Across this, in screen pixels.
  ImVec2 pad;
  // The window's right edges before the card took its padding off them.
  float work_right, content_right;
};
std::vector<OpenCard>& open_cards() {
  static std::vector<OpenCard> cards;
  return cards;
}

// What the widgets just drawn lie on: wood, the blue card, or parchment.
enum class Ground { Wood, Blue, Paper };
Ground ground() {
  const std::vector<OpenCard>& cards = open_cards();
  if (cards.empty()) return Ground::Wood;
  return cards.back().card == Card::Blue ? Ground::Blue : Ground::Paper;
}

ImU32 u32(const ImVec4& c) { return ImGui::GetColorU32(c); }

ImU32 with_alpha(ImU32 c, float alpha) {
  const float a = static_cast<float>((c >> IM_COL32_A_SHIFT) & 0xFF) * std::clamp(alpha, 0.0f, 1.0f);
  return (c & ~IM_COL32_A_MASK) | (static_cast<ImU32>(a + 0.5f) << IM_COL32_A_SHIFT);
}

ImU32 mix_colour(ImU32 a, ImU32 b, float t) {
  t = std::clamp(t, 0.0f, 1.0f);
  ImU32 out = 0;
  for (int shift = 0; shift < 32; shift += 8) {
    const float x = static_cast<float>((a >> shift) & 0xFF), y = static_cast<float>((b >> shift) & 0xFF);
    out |= static_cast<ImU32>(ui::motion::mix(x, y, t) + 0.5f) << shift;
  }
  return out;
}

ImVec4 lighter(const ImVec4& c, float by) {
  return ImVec4(std::min(c.x + by, 1.0f), std::min(c.y + by, 1.0f), std::min(c.z + by, 1.0f), c.w);
}

float edge_width() { return std::max(2.0f, std::floor(ImGui::GetFontSize() / 8)); }

namespace motion = ui::motion;

// The time now, for the states of the movements: ImGui's, which counts
// every frame begun, however many a picture has.
double now() { return ImGui::GetTime(); }

// A glide begun and not ended yet (begin_glide): its widgets draw their
// pills in channel 0 of its splitter and their text in channel 2; the
// chosen one's pill, where it is on its way, goes between, in channel 1:
// every label and ◆ stays above it.
struct OpenGlide {
  bool active = false;
  bool toggle = false;
  ImGuiID id = 0;
  ImDrawList* list = nullptr;
  std::unique_ptr<ImDrawListSplitter> splitter;
  ImVec2 origin{};  // The cursor at begin_glide: the pill is kept from it, so that it scrolls along.
  // The chosen one, as drawn this frame: where, and its pill.
  bool found = false;
  ImGuiID chosen_id = 0;
  ImRect chosen;
  ImU32 fill = 0, border = 0;
  float rounding = 0.0f, inset = 0.0f, thick = 0.0f;
  // Where the gliding pill was drawn in the frame before, if it was: a
  // ribbon's ◆ turns gold as far as the pill is over it.
  bool has_last = false;
  ImRect last;
};
std::vector<OpenGlide>& open_glides() {
  static std::vector<OpenGlide> glides;
  return glides;
}
// Where each glide's pill was drawn last, from where the glide begins.
std::unordered_map<ImGuiID, ImRect>& last_pills() {
  static std::unordered_map<ImGuiID, ImRect> pills;
  return pills;
}
// How much of `r` the glide's pill covered in the frame before, 0 to 1.
float covered(const OpenGlide& g, const ImRect& r) {
  if (!g.has_last) return 0.0f;
  const float w = std::min(r.Max.x, g.last.Max.x) - std::max(r.Min.x, g.last.Min.x);
  const float h = std::min(r.Max.y, g.last.Max.y) - std::max(r.Min.y, g.last.Min.y);
  if (w <= 0.0f || h <= 0.0f) return 0.0f;
  return std::clamp(w * h / std::max(1.0f, r.GetWidth() * r.GetHeight()), 0.0f, 1.0f);
}

// The glide the widget about to be drawn is part of, if any.
OpenGlide* glide_here() {
  std::vector<OpenGlide>& glides = open_glides();
  if (glides.empty() || !glides.back().active || glides.back().list != ImGui::GetWindowDrawList()) return nullptr;
  return &glides.back();
}
struct GlideState {
  motion::Tween x0, y0, x1, y1;
  bool placed = false;
  ImGuiID chosen = 0;  // Which one it stands at,
  ImU32 fill = 0, border = 0;  // and its pill, as last drawn.
  float rounding = 0.0f, inset = 0.0f, thick = 0.0f;
  int missing = 0;  // Frames in a row without one chosen.
};
motion::States<GlideState>& glide_states() {
  static motion::States<GlideState> states;
  return states;
}

// Every button's feel: it lights up under the pointer, and is pressed in a
// little while it is held (motion::kHover, kPress). Kept by its id.
struct TouchState {
  motion::Tween hover, press;
};
struct Touch {
  float hover = 0.0f, press = 0.0f;  // As they are this frame.
  TouchState* state = nullptr;
  float dt = 0.0f;
  // After the button is drawn: where it goes next.
  void follow(bool hovered, bool held) {
    state->hover.go(hovered || held ? 1.0f : 0.0f, motion::fade(motion::kHover));
    state->press.go(held ? 1.0f : 0.0f, motion::travel(motion::kPress));
    state->hover.step(dt);
    state->press.step(dt);
  }
  // How large it is drawn while pressed in.
  float scale() const { return motion::mix(1.0f, 0.97f, press); }
};
Touch touch_of(ImGuiID id) {
  static motion::States<TouchState> states;
  Touch t;
  bool fresh = false;
  t.state = &states.at(id, now(), ImGui::GetFrameCount(), t.dt, fresh);
  t.hover = t.state->hover.value();
  t.press = t.state->press.value();
  return t;
}
ImVec4 mix4(const ImVec4& a, const ImVec4& b, float t) {
  return ImVec4(motion::mix(a.x, b.x, t), motion::mix(a.y, b.y, t), motion::mix(a.z, b.z, t), motion::mix(a.w, b.w, t));
}
// The item just drawn, from `mark` on, pressed in around its middle.
void press_in(ImDrawList* list, const Ghost::Mark& mark, float scale) {
  if (scale >= 1.0f) return;
  const ImVec2 min = ImGui::GetItemRectMin(), max = ImGui::GetItemRectMax();
  transform(list, mark, ImVec2((min.x + max.x) / 2, (min.y + max.y) / 2), scale, 1.0f);
}
// gold_button draws its marks after the pill: the pill is pressed in with
// them, by gold_button.
bool g_press_later = false;
float g_press_scale = 1.0f;

// How a pill in a glide is drawn: the chosen one with the colours of the
// others where it stands, its own colours on the gliding pill.
struct GlideItem {
  OpenGlide* glide = nullptr;
  bool chosen = false;
  ImVec4 rest_fill, rest_border;
};

// A rounded button in ImGui's own way (keys, controller and mouse), in the
// look's colours.
ImVec4 hovered_fill(const ImVec4& fill) { return fill.w == 0.0f ? ImVec4(1, 1, 1, 0.14f) : lighter(fill, 0.09f); }
ImVec4 active_fill(const ImVec4& fill) { return fill.w == 0.0f ? ImVec4(1, 1, 1, 0.16f) : lighter(fill, -0.05f); }

// A pill of a glide, just drawn as ImGui's button with only its text: its
// fill and frame behind it, as the button would have drawn them, and the
// chosen one's for the gliding pill.
void glide_frame(const GlideItem& item, const ImVec4& fill, const ImVec4& border, float rounding, float hover) {
  OpenGlide& g = *item.glide;
  const ImVec2 min = ImGui::GetItemRectMin(), max = ImGui::GetItemRectMax();
  const bool active = ImGui::IsItemActive();
  const auto shade = [&](const ImVec4& c) { return active ? active_fill(c) : mix4(c, hovered_fill(c), hover); };
  const float edge = edge_width();
  g.splitter->SetCurrentChannel(g.list, 0);
  const ImVec4 rest = item.chosen ? item.rest_fill : fill;
  g.list->AddRectFilled(min, max, u32(shade(rest)), rounding);
  g.list->AddRect(min, max, u32(item.chosen ? item.rest_border : border), rounding, 0, edge);
  g.splitter->SetCurrentChannel(g.list, 2);
  if (!item.chosen) return;
  g.found = true;
  g.chosen_id = ImGui::GetItemID();
  g.chosen = ImRect(min, max);
  g.fill = u32(shade(fill));
  g.border = u32(border);
  g.rounding = rounding;
  g.inset = 0.0f;
  g.thick = edge;
}

bool pill(const char* label, ImVec2 size, const ImVec4& fill, const ImVec4& border, const ImVec4& text, ImFont* font,
          ImVec2 padding, const GlideItem* glide = nullptr) {
  OpenGlide* g = glide != nullptr ? glide->glide : nullptr;
  Touch touch = touch_of(ImGui::GetID(label));
  ImDrawList* drawn = ImGui::GetWindowDrawList();
  if (g != nullptr) {
    // ImGui's button draws only the text; its pill goes behind (below).
    const ImVec4 clear(0, 0, 0, 0);
    for (ImGuiCol c : {ImGuiCol_Button, ImGuiCol_ButtonHovered, ImGuiCol_ButtonActive, ImGuiCol_Border})
      ImGui::PushStyleColor(c, clear);
    g->splitter->SetCurrentChannel(g->list, 2);
  } else {
    // Lit up as far as the pointer has been on it.
    const ImVec4 lit = mix4(fill, hovered_fill(fill), touch.hover);
    ImGui::PushStyleColor(ImGuiCol_Button, lit);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, lit);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, active_fill(fill));
    ImGui::PushStyleColor(ImGuiCol_Border, border);
  }
  const Ghost::Mark mark = Ghost::mark(drawn);
  ImGui::PushStyleColor(ImGuiCol_Text, text);
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, edge_width());
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, ImGui::GetFontSize() * 4);
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, padding);
  ImGui::PushFont(font, 0.0f);
  // Where the width given leaves too little room for the label (a longer
  // language, a narrow column), it wraps to more lines and the button grows.
  const char* end = ImGui::FindRenderedTextEnd(label);
  const ImVec2 measured = ImGui::CalcTextSize(label, end);
  const float width = ImGui::CalcItemSize(size, measured.x + padding.x * 2, 0.0f).x;
  bool clicked;
  if (size.x != 0.0f && measured.x > width - padding.x * 2 && width > padding.x * 2 + ImGui::GetFontSize() * 2) {
    const float wrap = width - padding.x * 2;
    // A word longer than a line: the text a little smaller, rather than
    // the word broken.
    float longest = 0.0f;
    for (const char* word = label; word < end;) {
      const char* stop = word;
      while (stop < end && *stop != ' ') ++stop;
      longest = std::max(longest, ImGui::CalcTextSize(word, stop).x);
      word = stop < end ? stop + 1 : end;
    }
    ImGui::PushFont(nullptr, longest > wrap ? ImGui::GetFontSize() * std::max(0.7f, wrap / longest) : 0.0f);
    const ImVec2 wrapped = ImGui::CalcTextSize(label, end, false, wrap);
    const float height = std::max(size.y, wrapped.y + padding.y * 2);
    // Rounded less, as a pill of two lines would look like a lozenge.
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, ImGui::GetFontSize() * 0.9f);
    clicked = ImGui::Button((std::string("##") + label).c_str(), ImVec2(width, height));
    ImGui::PopStyleVar();
    if (g != nullptr) glide_frame(*glide, fill, border, ImGui::GetFontSize() * 0.9f, touch.hover);
    const ImVec2 min = ImGui::GetItemRectMin();
    ImDrawList* list = ImGui::GetWindowDrawList();
    // Each line in the middle.
    float y = min.y + (height - wrapped.y) / 2;
    for (const char* line = label; line < end;) {
      const char* stop = ImGui::GetFont()->CalcWordWrapPosition(ImGui::GetFontSize(), line, end, wrap);
      if (stop == line) stop = line + 1;
      const float w = ImGui::CalcTextSize(line, stop).x;
      list->AddText(ImVec2(std::floor(min.x + (width - w) / 2), std::floor(y)), ImGui::GetColorU32(ImGuiCol_Text), line, stop);
      y += ImGui::GetTextLineHeight();
      line = stop;
      while (line < end && (*line == ' ' || *line == '\n')) ++line;
    }
    ImGui::PopFont();
  } else {
    clicked = ImGui::Button(label, size);
    if (g != nullptr) glide_frame(*glide, fill, border, ImGui::GetStyle().FrameRounding, touch.hover);
  }
  touch.follow(ImGui::IsItemHovered(), ImGui::IsItemActive());
  // Pressed in, but not in a glide (its pill is drawn in another channel,
  // and the gliding pill is its answer).
  if (g == nullptr) {
    if (g_press_later) g_press_scale = touch.scale();
    else press_in(drawn, mark, touch.scale());
  }
  ImGui::PopFont();
  ImGui::PopStyleVar(3);
  ImGui::PopStyleColor(5);
  return clicked;
}

// Text with a thin dark outline, as the ribbons' names are.
void outlined_text(ImDrawList* list, ImFont* font, float size, ImVec2 at, ImU32 colour, ImU32 outline, const char* text) {
  const float o = std::max(1.0f, std::floor(size / 16));
  for (const ImVec2 d : {ImVec2(-o, 0), ImVec2(o, 0), ImVec2(0, -o), ImVec2(0, o)})
    list->AddText(font, size, ImVec2(at.x + d.x, at.y + d.y), outline, text);
  list->AddText(font, size, at, colour, text);
}

// Two arrows round in a circle: an update.
void refresh_mark(ImDrawList* list, ImVec2 centre, float radius, ImU32 colour) {
  const float thick = std::max(1.5f, radius / 3.5f);
  for (int half = 0; half < 2; ++half) {
    const float start = IM_PI * (half == 0 ? -0.15f : 0.85f), end = start + IM_PI * 0.8f;
    list->PathArcTo(centre, radius, start, end, 10);
    list->PathStroke(colour, 0, thick);
    const ImVec2 tip(centre.x + std::cos(end) * radius, centre.y + std::sin(end) * radius);
    // The arrow's head, along the circle.
    const ImVec2 along(-std::sin(end), std::cos(end)), out(std::cos(end), std::sin(end));
    const float h = radius * 0.55f;
    list->AddTriangleFilled(ImVec2(tip.x + along.x * h, tip.y + along.y * h),
                            ImVec2(tip.x + out.x * h * 0.7f, tip.y + out.y * h * 0.7f),
                            ImVec2(tip.x - out.x * h * 0.7f, tip.y - out.y * h * 0.7f), colour);
  }
}

std::string upper(const char* text) {
  std::string s(text);
  for (std::size_t i = 0; i < s.size(); ++i) {
    const unsigned char c = static_cast<unsigned char>(s[i]);
    if (c >= 'a' && c <= 'z') {
      s[i] = static_cast<char>(c - 'a' + 'A');
    } else if (c == 0xC3 && i + 1 < s.size()) {
      // Latin-1's small letters with accents (ä, ö, ü, à, è, é, ...); not
      // ß and ÷.
      const unsigned char n = static_cast<unsigned char>(s[i + 1]);
      if (n >= 0xA0 && n <= 0xBE && n != 0xB7) s[i + 1] = static_cast<char>(n - 0x20);
      ++i;
    }
  }
  return s;
}

}  // namespace

bool choice_button(const Look* look, const char* label, bool chosen, ImVec2 size) {
  label = i18n::tr(label);
  if (look == nullptr) return ImGui::RadioButton(label, chosen);
  const float em = ImGui::GetFontSize();
  GlideItem item{glide_here(), chosen, colour::kPaperLight, colour::kPaperLine};
  return pill(label, size, chosen ? colour::kBrightGold : colour::kPaperLight, chosen ? colour::kGold : colour::kPaperLine,
              colour::kInk, chosen ? look->gui->outlined_font() : look->gui->plain_font(), ImVec2(em * 0.75f, em * 0.28f),
              item.glide != nullptr ? &item : nullptr);
}

bool ribbon_button(const Look* look, const char* label, bool chosen, ImVec2 size, bool mark, const char* detail) {
  label = i18n::tr(label);
  if (look == nullptr) {
    if (detail == nullptr) return ImGui::Selectable(label, chosen);
    return ImGui::Selectable((std::string(label) + "   " + detail + "###" + label).c_str(), chosen);
  }
  const float em = ImGui::GetFontSize();
  ImFont* font = look->gui->outlined_font();
  float text_size = em * 1.0f;
  const char* end = ImGui::FindRenderedTextEnd(label);
  ImVec2 text = font->CalcTextSizeA(text_size, FLT_MAX, 0.0f, label, end);
  const float mark_room = mark ? em * 1.25f : 0.0f;
  // Below 0: as wide as there is room for, less that (-1: all of it).
  if (size.x < 0.0f) size.x = std::max(1.0f, ImGui::GetContentRegionAvail().x + size.x + 1.0f);
  else if (size.x == 0.0f) size.x = text.x + mark_room + em * 2.0f;
  // A name longer than its ribbon (a longer language): a little smaller,
  // rather than cut off.
  if (detail == nullptr) {
    const float room = size.x - mark_room - (mark ? em * 1.25f : em * 1.4f);
    if (text.x > room && room > 0.0f) {
      text_size *= std::max(0.7f, room / text.x);
      text = font->CalcTextSizeA(text_size, FLT_MAX, 0.0f, label, end);
    }
  }
  if (size.y <= 0.0f) size.y = em * 2.2f;
  ImVec2 min = ImGui::GetCursorScreenPos();
  const bool clicked = ImGui::InvisibleButton(label, size, ImGuiButtonFlags_EnableNav);
  const bool hovered = ImGui::IsItemHovered();
  Touch touch = touch_of(ImGui::GetItemID());
  touch.follow(hovered, ImGui::IsItemActive());
  // Lighter under the pointer, by degrees, its ◆ a little to the right;
  // pressed in while held: drawn smaller about its middle.
  const float lit = touch.hover * 0.10f;
  const float nudge = std::round(touch.hover * std::max(2.0f, em * 0.18f));
  {
    const float s = touch.scale();
    const ImVec2 c(min.x + size.x / 2, min.y + size.y / 2);
    min.x = c.x - size.x * s / 2, min.y = c.y - size.y * s / 2;
    size.x *= s, size.y *= s;
  }
  const ImVec2 max(min.x + size.x, min.y + size.y);
  ImDrawList* list = ImGui::GetWindowDrawList();
  const float edge = edge_width();
  const ImVec4 fill = chosen ? colour::kBlue : colour::kNavy;
  const float mark_dx = em * 1.05f + nudge, mark_r = em * 0.32f;
  OpenGlide* g = glide_here();
  if (g != nullptr) {
    // In a glide: every ribbon as one not chosen; the chosen one's blue and
    // gold frame are the gliding pill, one layer above their fills and
    // below every label; a ◆ turns gold as far as the pill is over it.
    g->splitter->SetCurrentChannel(list, 0);
    list->AddRectFilled(min, max, u32(lighter(colour::kNavy, lit)), size.y / 2);
    list->AddRect(ImVec2(min.x + edge / 2, min.y + edge / 2), ImVec2(max.x - edge / 2, max.y - edge / 2),
                  u32(colour::kNavyEdge), size.y / 2, 0, edge);
    g->splitter->SetCurrentChannel(list, 2);
    if (chosen) {
      g->found = true;
      g->chosen_id = ImGui::GetItemID();
      g->chosen = ImRect(min, max);
      g->fill = u32(lighter(fill, lit));
      g->border = u32(colour::kBrightGold);
      g->rounding = size.y / 2;
      g->inset = edge / 2;
      g->thick = edge;
    }
  } else {
    list->AddRectFilled(min, max, u32(lighter(fill, lit)), size.y / 2);
    list->AddRect(ImVec2(min.x + edge / 2, min.y + edge / 2), ImVec2(max.x - edge / 2, max.y - edge / 2),
                  u32(chosen ? colour::kBrightGold : colour::kNavyEdge), size.y / 2, 0, edge);
  }
  const float y = std::floor(min.y + (size.y - text.y) / 2);
  float x = std::floor(min.x + (size.x - text.x) / 2);
  if (mark) {
    diamond(list, ImVec2(min.x + mark_dx, min.y + size.y / 2), mark_r,
            g == nullptr ? u32(chosen ? colour::kBrightGold : colour::kNavyText)
                         : mix_colour(u32(colour::kNavyText), u32(colour::kBrightGold), covered(*g, ImRect(min, max))));
    x = std::floor(min.x + em * 0.75f + mark_room);
  }
  float right = max.x;
  if (detail != nullptr && detail[0] != '\0') {
    const float detail_size = std::floor(em * 0.85f);
    const ImVec2 d = font->CalcTextSizeA(detail_size, FLT_MAX, 0.0f, detail);
    right = max.x - em * 0.9f - d.x;
    outlined_text(list, font, detail_size, ImVec2(std::floor(right), std::floor(min.y + (size.y - d.y) / 2)),
                  IM_COL32(255, 255, 255, 255), IM_COL32(13, 42, 82, 255), detail);
    right -= em * 0.5f;
  }
  list->PushClipRect(min, ImVec2(std::max(min.x, right), max.y), true);
  outlined_text(list, font, text_size, ImVec2(x, y), IM_COL32(255, 255, 255, 255), IM_COL32(13, 42, 82, 255), label);
  list->PopClipRect();
  ImGui::RenderNavCursor(ImRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax()), ImGui::GetItemID());
  return clicked;
}

bool action_button(const Look* look, const char* label, ImVec2 size) {
  label = i18n::tr(label);
  if (look == nullptr) return ImGui::Button(label, size);
  const float em = ImGui::GetFontSize();
  const ImVec2 padding(em * 0.95f, em * 0.42f);
  if (ground() == Ground::Blue)
    return pill(label, size, ImVec4(0, 0, 0, 0), colour::kGold, colour::kLight, look->gui->outlined_font(), padding);
  return pill(label, size, colour::kBlue, colour::kBrightGold, ImVec4(1, 1, 1, 1), look->gui->outlined_font(), padding);
}

bool gold_button(const Look* look, const char* label, ImVec2 size, bool mark, bool refresh) {
  label = i18n::tr(label);
  if (look == nullptr) return ImGui::Button(label, size);
  const float em = ImGui::GetFontSize();
  const bool big = mark;
  ImFont* font = look->gui->outlined_font();
  ImGui::PushFont(font, big ? em * 1.35f : 0.0f);
  const float text_em = ImGui::GetFontSize();
  const ImVec2 text = ImGui::CalcTextSize(label, nullptr, true);
  const float extra = mark ? text_em * 2.6f : refresh ? text_em * 1.4f : 0.0f;
  if (size.x == 0.0f) size.x = text.x + extra + em * 2.0f;
  ImDrawList* drawn = ImGui::GetWindowDrawList();
  const Ghost::Mark from = Ghost::mark(drawn);
  g_press_later = true;
  g_press_scale = 1.0f;
  const bool clicked = pill(refresh ? (std::string("    ") + label).c_str() : label, size, colour::kBrightGold,
                            colour::kGold, colour::kInk, font, ImVec2(mark ? em : em * 0.6f, em * 0.45f));
  ImGui::PopFont();
  const ImVec2 min = ImGui::GetItemRectMin(), max = ImGui::GetItemRectMax();
  const ImVec2 centre((min.x + max.x) / 2, (min.y + max.y) / 2);
  ImDrawList* list = ImGui::GetWindowDrawList();
  const ImU32 ink = ImGui::GetColorU32(colour::kInk);
  if (mark) {
    const float apart = text.x / 2 + text_em * 0.9f;
    diamond(list, ImVec2(centre.x - apart, centre.y), text_em * 0.3f, ink);
    diamond(list, ImVec2(centre.x + apart, centre.y), text_em * 0.3f, ink);
  }
  if (refresh) {
    const float spaces = ImGui::CalcTextSize("    ").x;
    const float width = std::min(max.x - min.x, text.x + spaces);
    refresh_mark(list, ImVec2(centre.x - width / 2 + spaces * 0.4f, centre.y), text_em * 0.36f, ink);
  }
  // Pressed in with its marks.
  g_press_later = false;
  press_in(drawn, from, g_press_scale);
  return clicked;
}

void label(const Look* look, const char* text) {
  text = i18n::tr(text);
  if (look == nullptr) {
    ImGui::TextUnformatted(text);
    return;
  }
  const Ground g = ground();
  ImGui::PushFont(look->gui->outlined_font(), 0.0f);
  ImGui::PushStyleColor(ImGuiCol_Text, g == Ground::Paper ? colour::kInk : g == Ground::Blue ? ImVec4(1, 1, 1, 1) : colour::kLight);
  ImGui::TextUnformatted(text);
  ImGui::PopStyleColor();
  ImGui::PopFont();
}

void small_text(const Look* look, const char* text) {
  text = i18n::tr(text);
  if (look == nullptr) {
    ImGui::TextDisabled("%s", text);
    return;
  }
  const Ground g = ground();
  ImGui::PushFont(look->gui->plain_font(), ImGui::GetFontSize() * 0.86f);
  ImGui::PushStyleColor(ImGuiCol_Text, g == Ground::Paper ? colour::kInkSoft : colour::kLightSoft);
  ImGui::TextUnformatted(text);
  ImGui::PopStyleColor();
  ImGui::PopFont();
}

void title(const Look* look, const char* text) {
  text = i18n::tr(text);
  if (look == nullptr) {
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_CheckMark));
    ImGui::TextUnformatted(text);
    ImGui::PopStyleColor();
    return;
  }
  const Ground g = ground();
  const std::string shown = upper(text);
  ImGui::PushFont(look->gui->outlined_font(), ImGui::GetFontSize() * 0.8f);
  ImGui::PushStyleColor(ImGuiCol_Text, g == Ground::Paper ? colour::kTitle : g == Ground::Blue ? colour::kBrightGold : colour::kLightSoft);
  ImGui::TextUnformatted(shown.c_str());
  ImGui::PopStyleColor();
  ImGui::PopFont();
}

void progress(const Look* look, float fraction, float height) {
  if (look == nullptr) {
    ImGui::ProgressBar(fraction < 0.0f ? -0.3f * static_cast<float>(ImGui::GetTime()) : fraction, ImVec2(-1.0f, height), "");
    return;
  }
  const ImVec2 min = ImGui::GetCursorScreenPos();
  const float width = std::max(1.0f, ImGui::GetContentRegionAvail().x);
  ImGui::Dummy(ImVec2(width, height));
  ImDrawList* list = ImGui::GetWindowDrawList();
  const ImVec2 max(min.x + width, min.y + height);
  list->AddRectFilled(min, max, u32(ground() == Ground::Blue ? colour::kNavyEdge : colour::kPaperLine), height / 2);
  float from = 0.0f, to = std::clamp(fraction, 0.0f, 1.0f);
  if (fraction < 0.0f) {
    // A third of the bar, going across again and again.
    const float t = static_cast<float>(std::fmod(ImGui::GetTime() * 0.6, 1.0));
    from = std::max(0.0f, t * 1.3f - 0.3f);
    to = std::min(1.0f, t * 1.3f);
  }
  if (to - from > 0.0f)
    list->AddRectFilled(ImVec2(min.x + width * from, min.y), ImVec2(min.x + std::max(width * to, width * from + height), max.y),
                        u32(colour::kBlue), height / 2);
}

void diamond(ImDrawList* list, ImVec2 c, float r, ImU32 colour) {
  list->AddQuadFilled(ImVec2(c.x, c.y - r), ImVec2(c.x + r, c.y), ImVec2(c.x, c.y + r), ImVec2(c.x - r, c.y), colour);
}

namespace {

ImU32 glyph_colour(std::uint32_t rgb, ImU32 otherwise) {
  if (rgb == 0) return otherwise;
  return IM_COL32((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF, 255);
}

}  // namespace

float pad_glyph_width(float h, const input::Glyph& g) {
  using Shape = input::Glyph::Shape;
  ImFont* font = ImGui::GetFont();
  const float text = g.text.empty() ? 0.0f : font->CalcTextSizeA(h * 0.62f, FLT_MAX, 0.0f, g.text.c_str()).x;
  switch (g.shape) {
    case Shape::Shoulder:
    case Shape::Small: return std::max(h * 1.5f, text + h * 0.8f);
    case Shape::Plain: return font->CalcTextSizeA(h * 0.8f, FLT_MAX, 0.0f, g.text.c_str()).x;
    case Shape::Stick: return std::max(h, text + h * 0.4f);
    default: return h;
  }
}

float pad_glyph(ImDrawList* list, ImVec2 at, float h, const input::Glyph& g) {
  using Shape = input::Glyph::Shape;
  const float w = pad_glyph_width(h, g);
  const ImVec2 c(at.x + w / 2, at.y + h / 2);
  const ImU32 body = IM_COL32(48, 44, 52, 255), light = IM_COL32(240, 236, 228, 255), soft = IM_COL32(120, 114, 124, 255);
  const float line = std::max(1.5f, h / 12);
  ImFont* font = ImGui::GetFont();
  const auto centred = [&](float size, ImU32 colour) {
    const ImVec2 t = font->CalcTextSizeA(size, FLT_MAX, 0.0f, g.text.c_str());
    list->AddText(font, size, ImVec2(std::floor(c.x - t.x / 2), std::floor(c.y - t.y / 2)), colour, g.text.c_str());
  };
  const float r = h * 0.48f, s = h * 0.24f;  // The button's radius, and its shape's.
  switch (g.shape) {
    case Shape::Face:
      list->AddCircleFilled(c, r, body);
      centred(h * 0.66f, glyph_colour(g.colour, light));
      break;
    case Shape::Cross:
      list->AddCircleFilled(c, r, body);
      list->AddLine(ImVec2(c.x - s, c.y - s), ImVec2(c.x + s, c.y + s), glyph_colour(g.colour, light), line * 1.4f);
      list->AddLine(ImVec2(c.x - s, c.y + s), ImVec2(c.x + s, c.y - s), glyph_colour(g.colour, light), line * 1.4f);
      break;
    case Shape::Circle:
      list->AddCircleFilled(c, r, body);
      list->AddCircle(c, s * 1.05f, glyph_colour(g.colour, light), 0, line * 1.4f);
      break;
    case Shape::Square:
      list->AddCircleFilled(c, r, body);
      list->AddRect(ImVec2(c.x - s, c.y - s), ImVec2(c.x + s, c.y + s), glyph_colour(g.colour, light), 0.0f, 0, line * 1.4f);
      break;
    case Shape::Triangle:
      list->AddCircleFilled(c, r, body);
      list->AddTriangle(ImVec2(c.x, c.y - s * 1.15f), ImVec2(c.x + s * 1.1f, c.y + s * 0.8f), ImVec2(c.x - s * 1.1f, c.y + s * 0.8f),
                        glyph_colour(g.colour, light), line * 1.4f);
      break;
    case Shape::DpadUp:
    case Shape::DpadDown:
    case Shape::DpadLeft:
    case Shape::DpadRight: {
      // A cross of two bars; the arm meant in the light colour.
      const float a = h * 0.17f, b = h * 0.48f;
      list->AddRectFilled(ImVec2(c.x - a, c.y - b), ImVec2(c.x + a, c.y + b), body, a * 0.4f);
      list->AddRectFilled(ImVec2(c.x - b, c.y - a), ImVec2(c.x + b, c.y + a), body, a * 0.4f);
      const float k = a * 0.7f;
      ImVec2 p0, p1;
      if (g.shape == Shape::DpadUp) p0 = ImVec2(c.x - k, c.y - b + a * 0.4f), p1 = ImVec2(c.x + k, c.y - a);
      if (g.shape == Shape::DpadDown) p0 = ImVec2(c.x - k, c.y + a), p1 = ImVec2(c.x + k, c.y + b - a * 0.4f);
      if (g.shape == Shape::DpadLeft) p0 = ImVec2(c.x - b + a * 0.4f, c.y - k), p1 = ImVec2(c.x - a, c.y + k);
      if (g.shape == Shape::DpadRight) p0 = ImVec2(c.x + a, c.y - k), p1 = ImVec2(c.x + b - a * 0.4f, c.y + k);
      list->AddRectFilled(p0, p1, light, a * 0.3f);
      break;
    }
    case Shape::Shoulder:
      list->AddRectFilled(ImVec2(at.x, at.y + h * 0.12f), ImVec2(at.x + w, at.y + h * 0.88f), body, h * 0.3f);
      centred(h * 0.56f, light);
      break;
    case Shape::Stick:
      list->AddCircleFilled(c, r, body);
      list->AddCircle(c, r * 0.78f, soft, 0, line);
      centred(h * 0.46f, light);
      break;
    case Shape::Small:
      list->AddRectFilled(ImVec2(at.x, at.y + h * 0.18f), ImVec2(at.x + w, at.y + h * 0.82f), body, h * 0.32f);
      centred(h * 0.5f, light);
      break;
    case Shape::Plain:
      list->AddText(font, h * 0.8f, ImVec2(at.x, at.y + h * 0.1f), ImGui::GetColorU32(ImGuiCol_Text), g.text.c_str());
      break;
  }
  return w;
}

bool list_button(const Look* look, const char* id, const std::string& label, bool chosen, const std::string& detail) {
  if (look == nullptr)
    return ImGui::Selectable((label + (detail.empty() ? std::string() : "   " + detail) + id).c_str(), chosen);
  const float em = ImGui::GetFontSize();
  ImFont* font = chosen ? look->gui->outlined_font() : look->gui->plain_font();
  ImFont* soft = look->gui->plain_font();
  const float small = std::floor(em * 0.86f);
  const ImVec2 pad(std::floor(em * 0.7f), std::floor(em * 0.4f));
  const float width = std::max(1.0f, ImGui::GetContentRegionAvail().x);
  // The detail keeps its room at the right; the label wraps in what is left.
  const float detail_width = detail.empty() ? 0.0f : soft->CalcTextSizeA(small, FLT_MAX, 0.0f, detail.c_str()).x + em * 0.8f;
  const float wrap = std::max(em * 4, width - pad.x * 2 - detail_width);
  const ImVec2 text = font->CalcTextSizeA(em, FLT_MAX, wrap, label.c_str());
  const ImVec2 min = ImGui::GetCursorScreenPos();
  const ImVec2 size(width, std::floor(std::max(text.y, em) + pad.y * 2));
  const bool clicked = ImGui::InvisibleButton(id, size, ImGuiButtonFlags_EnableNav);
  const bool hovered = ImGui::IsItemHovered();
  Touch touch = touch_of(ImGui::GetItemID());
  touch.follow(hovered, ImGui::IsItemActive());
  const Ghost::Mark mark_at = Ghost::mark(ImGui::GetWindowDrawList());
  const ImVec2 max(min.x + size.x, min.y + size.y);
  ImDrawList* list = ImGui::GetWindowDrawList();
  const float edge = edge_width();
  const ImVec4 fill = chosen ? ImVec4(0.992f, 0.925f, 0.690f, 1.0f)
                             : mix4(colour::kPaperLight, ImVec4(1.0f, 0.98f, 0.92f, 1.0f), touch.hover);
  const ImVec4 border = chosen ? colour::kBrightGold : hovered ? colour::kPaperEdge : colour::kPaperLine;
  list->AddRectFilled(min, max, u32(fill), em * 0.5f);
  list->AddRect(ImVec2(min.x + edge / 2, min.y + edge / 2), ImVec2(max.x - edge / 2, max.y - edge / 2), u32(border), em * 0.5f, 0, edge);
  list->AddText(font, em, ImVec2(min.x + pad.x, min.y + pad.y), u32(colour::kInk), label.c_str(), nullptr, wrap);
  if (!detail.empty())
    list->AddText(soft, small, ImVec2(max.x - pad.x - (detail_width - em * 0.8f), min.y + pad.y + (em - small) / 2),
                  u32(colour::kInkSoft), detail.c_str());
  ImGui::RenderNavCursor(ImRect(min, max), ImGui::GetItemID());
  press_in(list, mark_at, touch.scale());
  return clicked;
}

void heading(const Look* look, const char* text) {
  text = i18n::tr(text);
  if (look == nullptr) {
    ImGui::TextUnformatted(text);
    return;
  }
  const std::string shown = upper(text);
  ImGui::PushFont(look->gui->outlined_font(), ImGui::GetFontSize() * 1.3f);
  const float width = ImGui::CalcTextSize(shown.c_str()).x, room = ImGui::GetContentRegionAvail().x;
  if (width < room) ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::floor((room - width) / 2));
  ImGui::PushStyleColor(ImGuiCol_Text, ground() == Ground::Paper ? colour::kTitle : colour::kLight);
  ImGui::TextUnformatted(shown.c_str());
  ImGui::PopStyleColor();
  ImGui::PopFont();
}

void rule(const Look* look) {
  if (look == nullptr) {
    ImGui::Separator();
    return;
  }
  const float em = ImGui::GetFontSize();
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const float width = std::max(1.0f, ImGui::GetContentRegionAvail().x);
  ImGui::Dummy(ImVec2(width, std::floor(em * 0.35f)));
  const float y = std::floor(at.y + em * 0.175f);
  ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(at.x, y), ImVec2(at.x + width, y + edge_width()),
                                            u32(ground() == Ground::Paper ? colour::kPaperLine : colour::kGold));
}

void draw_board(ImDrawList* list, const ImRect& where, bool planks) {
  const float em = ImGui::GetFontSize();
  const float edge = std::max(2.0f, std::floor(em / 6));
  const float round = std::floor(em * 1.1f);
  list->AddRectFilled(where.Min, where.Max, u32(planks ? colour::kWood : colour::kDarkWood), round);
  if (planks) {
    // The lines between the planks, clear of the rounded corners.
    const float plank = std::floor(em * 2.6f), gap = std::max(2.0f, std::floor(em / 9));
    for (float y = where.Min.y + plank; y + gap < where.Max.y - round; y += plank)
      if (y > where.Min.y + round)
        list->AddRectFilled(ImVec2(where.Min.x + edge, y), ImVec2(where.Max.x - edge, y + gap), u32(colour::kWoodGap));
  }
  list->AddRect(ImVec2(where.Min.x + edge / 2, where.Min.y + edge / 2), ImVec2(where.Max.x - edge / 2, where.Max.y - edge / 2),
                u32(colour::kGold), round, 0, edge);
}

void begin_card(const Look* look, Card card) {
  if (look == nullptr) {
    ImGui::BeginGroup();
    return;
  }
  const float em = ImGui::GetFontSize();
  std::vector<OpenCard>& cards = open_cards();
  const ImVec2 pad = card == Card::Inside                       ? ImVec2(0.0f, 0.0f)
                     : card == Card::Paper || card == Card::Blue ? ImVec2(em * 1.1f, em * 0.85f)
                     : card == Card::Setting                     ? ImVec2(em * 0.75f, em * 0.4f)
                                                                 : ImVec2(em * 0.7f, em * 0.45f);
  const float left = ImGui::GetCursorScreenPos().x;
  const float right = cards.empty() ? ImGui::GetCurrentWindow()->WorkRect.Max.x : cards.back().right - cards.back().pad.x;
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  OpenCard open{card, std::make_unique<ImDrawListSplitter>(), left, right, pad, window->WorkRect.Max.x,
                window->ContentRegionRect.Max.x};
  // What fills the width (a button of width -FLT_MIN, wrapped text) stops
  // at the card's padding.
  window->WorkRect.Max.x = window->ContentRegionRect.Max.x = right - pad.x;
  open.splitter->Split(ImGui::GetWindowDrawList(), 2);
  open.splitter->SetCurrentChannel(ImGui::GetWindowDrawList(), 1);
  cards.push_back(std::move(open));
  if (card != Card::Inside) ImGui::Dummy(ImVec2(0, pad.y - ImGui::GetStyle().ItemSpacing.y));
  if (pad.x > 0.0f) ImGui::Indent(pad.x);
  ImGui::BeginGroup();
  // Text wraps at the card's edge.
  ImGui::PushTextWrapPos(right - pad.x - ImGui::GetWindowPos().x + ImGui::GetScrollX());
}

bool end_card(const Look* look) {
  if (look == nullptr) {
    ImGui::EndGroup();
    return ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
  }
  ImGui::PopTextWrapPos();
  ImGui::EndGroup();
  std::vector<OpenCard>& cards = open_cards();
  if (cards.empty()) return false;
  OpenCard open = std::move(cards.back());
  cards.pop_back();
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  window->WorkRect.Max.x = open.work_right;
  window->ContentRegionRect.Max.x = open.content_right;
  const ImVec2 group_max = ImGui::GetItemRectMax();
  const ImVec2 group_min = ImGui::GetItemRectMin();
  if (open.pad.x > 0.0f) ImGui::Unindent(open.pad.x);
  const float top = group_min.y - open.pad.y;
  if (open.card != Card::Inside) ImGui::Dummy(ImVec2(0, open.pad.y - ImGui::GetStyle().ItemSpacing.y));
  const ImVec2 min(open.left, top), max(std::max(open.right, group_max.x + open.pad.x), group_max.y + open.pad.y);
  ImDrawList* list = ImGui::GetWindowDrawList();
  const bool hovered = ImGui::IsMouseHoveringRect(min, max, true) && ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows);
  open.splitter->SetCurrentChannel(list, 0);
  const float em = ImGui::GetFontSize();
  const float edge = edge_width();
  const auto frame = [&](const ImVec4& fill, const ImVec4& border, float rounding, float thick) {
    list->AddRectFilled(min, max, u32(fill), rounding);
    list->AddRect(ImVec2(min.x + thick / 2, min.y + thick / 2), ImVec2(max.x - thick / 2, max.y - thick / 2), u32(border),
                  rounding, 0, thick);
  };
  switch (open.card) {
    case Card::Paper: {
      const float thick = std::max(2.0f, std::floor(em / 6));
      frame(colour::kPaper, colour::kPaperEdge, em * 0.8f, thick);
      // The thin second line inside the frame.
      const float in = thick * 2.0f;
      list->AddRect(ImVec2(min.x + in, min.y + in), ImVec2(max.x - in, max.y - in), u32(colour::kPaperLine), em * 0.65f, 0,
                    std::max(1.0f, thick / 2));
      break;
    }
    case Card::Blue: frame(colour::kNavy, colour::kNavyEdge, em * 0.7f, edge); break;
    case Card::List: frame(colour::kPaperLight, colour::kPaperLine, em * 0.5f, edge); break;
    case Card::ListChosen: frame(colour::kPaperLight, colour::kBrightGold, em * 0.5f, edge); break;
    case Card::Setting: frame(colour::kPaper, colour::kPaperEdge, em * 0.6f, edge); break;
    case Card::Good: frame(colour::kGoodFill, colour::kGoodEdge, em * 0.5f, edge); break;
    case Card::Bad: frame(colour::kBadFill, colour::kBadEdge, em * 0.5f, edge); break;
    case Card::Inside: break;
  }
  open.splitter->Merge(list);
  return hovered;
}

void begin_strip(const Look* look) { begin_card(look, Card::Setting); }
bool end_strip(const Look* look) { return end_card(look); }

void result(const Look* look, bool good, const std::string& text) {
  if (look == nullptr) {
    ImGui::PushStyleColor(ImGuiCol_Text, good ? ImVec4(0.55f, 0.82f, 0.45f, 1.0f) : ImVec4(0.93f, 0.45f, 0.38f, 1.0f));
    ImGui::TextWrapped("%s", i18n::tr(text.c_str()));
    ImGui::PopStyleColor();
    return;
  }
  begin_card(look, good ? Card::Good : Card::Bad);
  const float em = ImGui::GetFontSize();
  // A tick or a cross before the text.
  const ImVec2 at = ImGui::GetCursorScreenPos();
  ImDrawList* list = ImGui::GetWindowDrawList();
  const ImU32 ink = u32(good ? colour::kGood : colour::kBad);
  const float s = em * 0.32f, cy = at.y + ImGui::GetTextLineHeight() / 2, cx = at.x + em * 0.4f;
  const float thick = std::max(2.0f, em / 7);
  if (good) {
    list->AddLine(ImVec2(cx - s, cy), ImVec2(cx - s * 0.25f, cy + s * 0.75f), ink, thick);
    list->AddLine(ImVec2(cx - s * 0.25f, cy + s * 0.75f), ImVec2(cx + s, cy - s * 0.8f), ink, thick);
  } else {
    list->AddLine(ImVec2(cx - s * 0.8f, cy - s * 0.8f), ImVec2(cx + s * 0.8f, cy + s * 0.8f), ink, thick);
    list->AddLine(ImVec2(cx - s * 0.8f, cy + s * 0.8f), ImVec2(cx + s * 0.8f, cy - s * 0.8f), ink, thick);
  }
  ImGui::Indent(em * 1.2f);
  ImGui::PushFont(look->gui->outlined_font(), 0.0f);
  ImGui::PushStyleColor(ImGuiCol_Text, good ? colour::kGood : colour::kBad);
  ImGui::TextUnformatted(i18n::tr(text.c_str()));
  ImGui::PopStyleColor();
  ImGui::PopFont();
  ImGui::Unindent(em * 1.2f);
  end_card(look);
}

void draw_wood(ImDrawList* list, const ImRect& where) {
  const float em = ImGui::GetFontSize();
  list->AddRectFilled(where.Min, where.Max, u32(colour::kWood));
  const float plank = std::floor(em * 2.6f), gap = std::max(2.0f, std::floor(em / 9));
  for (float y = where.Min.y + plank; y < where.Max.y; y += plank)
    list->AddRectFilled(ImVec2(where.Min.x, y), ImVec2(where.Max.x, y + gap), u32(colour::kWoodGap));
}

void message_bar(const Look* look, ImDrawList* list, const ImRect& where, const std::string& text) {
  if (look == nullptr || where.GetWidth() <= 0 || where.GetHeight() <= 0) return;
  const float em = ImGui::GetFontSize();
  const float edge = edge_width();
  list->AddRectFilled(where.Min, where.Max, u32(colour::kDarkWood), em * 0.5f);
  list->AddRect(ImVec2(where.Min.x + edge / 2, where.Min.y + edge / 2), ImVec2(where.Max.x - edge / 2, where.Max.y - edge / 2),
                u32(colour::kGold), em * 0.5f, 0, edge);
  if (text.empty()) return;
  ImFont* font = look->gui->plain_font();
  const float size = em * 0.92f;
  const float margin = em * 0.8f;
  const float wrap = where.GetWidth() - 2 * margin;
  const ImVec2 measured = font->CalcTextSizeA(size, FLT_MAX, wrap, text.c_str());
  const ImVec2 at(where.Min.x + margin, where.Min.y + std::max(edge, (where.GetHeight() - measured.y) / 2));
  list->PushClipRect(where.Min, where.Max, true);
  list->AddText(font, size, at, u32(colour::kPaper), text.c_str(), nullptr, wrap);
  list->PopClipRect();
}


// Movements.

namespace {

// The state of `id` and the time since it was last drawn.
template <class State>
State& state_of(motion::States<State>& states, ImGuiID id, float& dt, bool& fresh) {
  return states.at(id, now(), ImGui::GetFrameCount(), dt, fresh);
}

}  // namespace

void begin_glide(const Look* look, const char* id, bool toggle) {
  std::vector<OpenGlide>& glides = open_glides();
  OpenGlide g;
  g.active = look != nullptr;
  g.toggle = toggle;
  if (g.active) {
    g.id = ImGui::GetID(id);
    g.list = ImGui::GetWindowDrawList();
    g.origin = ImGui::GetCursorScreenPos();
    g.splitter = std::make_unique<ImDrawListSplitter>();
    g.splitter->Split(g.list, 3);
    g.splitter->SetCurrentChannel(g.list, 2);
    if (const auto found = last_pills().find(g.id); found != last_pills().end()) {
      g.has_last = true;
      g.last = ImRect(found->second.Min.x + g.origin.x, found->second.Min.y + g.origin.y, found->second.Max.x + g.origin.x,
                      found->second.Max.y + g.origin.y);
    }
  }
  glides.push_back(std::move(g));
}

void end_glide() {
  std::vector<OpenGlide>& glides = open_glides();
  if (glides.empty()) return;
  OpenGlide g = std::move(glides.back());
  glides.pop_back();
  if (!g.active) return;
  float dt = 0.0f;
  bool fresh = false;
  GlideState& st = state_of(glide_states(), g.id, dt, fresh);
  if (fresh) st.placed = false;
  if (g.found) {
    // Kept from where the glide begins, so that it scrolls with the page.
    const float x0 = g.chosen.Min.x - g.origin.x, y0 = g.chosen.Min.y - g.origin.y;
    const float x1 = g.chosen.Max.x - g.origin.x, y1 = g.chosen.Max.y - g.origin.y;
    // Only a new choice glides; the same one moved (a longer translation,
    // the window's width) is where it is at once.
    if (!st.placed || (g.chosen_id == st.chosen && !st.x0.moving())) {
      st.x0.snap(x0), st.y0.snap(y0), st.x1.snap(x1), st.y1.snap(y1);
    } else {
      const float time = motion::travel(g.toggle ? motion::kToggle : motion::kGlide);
      st.x0.go(x0, time), st.y0.go(y0, time), st.x1.go(x1, time), st.y1.go(y1, time);
    }
    st.placed = true;
    st.missing = 0;
    st.chosen = g.chosen_id;
    st.fill = g.fill, st.border = g.border;
    st.rounding = g.rounding, st.inset = g.inset, st.thick = g.thick;
  }
  // None chosen this frame (the choice changed while the glide was drawn:
  // the one chosen before was drawn as chosen, the new one not yet): the
  // pill goes on where it is. None chosen for longer: none shown.
  if (!g.found && ++st.missing > 2) st.placed = false;
  if (st.placed) {
    st.x0.step(dt), st.y0.step(dt), st.x1.step(dt), st.y1.step(dt);
    float a = st.x0.value() + g.origin.x, b = st.y0.value() + g.origin.y;
    float c = st.x1.value() + g.origin.x, d = st.y1.value() + g.origin.y;
    if (g.toggle && st.x0.moving()) {
      // The knob stretched along its way and squashed across it, most
      // half-way.
      const float k = motion::squash(st.x0.progress());
      const float cx = (a + c) / 2, cy = (b + d) / 2, w = (c - a) * (1.0f + 0.22f * k) / 2, h = (d - b) * (1.0f - 0.14f * k) / 2;
      a = cx - w, c = cx + w, b = cy - h, d = cy + h;
    }
    g.splitter->SetCurrentChannel(g.list, 1);
    const float rounding = std::min(st.rounding, (d - b) / 2);
    // Under every label: a little see-through while it moves, so that the
    // ribbons it passes over read through it.
    g.list->AddRectFilled(ImVec2(a, b), ImVec2(c, d), st.x0.moving() || st.y0.moving() ? with_alpha(st.fill, 0.8f) : st.fill,
                          rounding);
    g.list->AddRect(ImVec2(a + st.inset, b + st.inset), ImVec2(c - st.inset, d - st.inset), st.border, rounding, 0, st.thick);
    last_pills()[g.id] = ImRect(a - g.origin.x, b - g.origin.y, c - g.origin.x, d - g.origin.y);
  } else {
    last_pills().erase(g.id);
  }
  g.splitter->Merge(g.list);
}

namespace {

struct HoldState {
  motion::Hold hold;
  float hint = 0.0f;  // "Hold to confirm" shown for so much longer.
};
motion::States<HoldState>& hold_states() {
  static motion::States<HoldState> states;
  return states;
}

}  // namespace

bool hold_button(const Look* look, const char* label, ImVec2 size) {
  const char* shown = i18n::tr(label);
  const char* hint = i18n::tr("Hold to confirm");
  float dt = 0.0f;
  bool fresh = false;
  HoldState& st = state_of(hold_states(), ImGui::GetID(label), dt, fresh);
  st.hint = std::max(0.0f, st.hint - dt);
  // As wide as the longer of its two texts, so that it does not change
  // size when the hint shows.
  const float em = ImGui::GetFontSize();
  const ImVec2 padding = look != nullptr ? ImVec2(em * 0.95f, em * 0.42f) : ImGui::GetStyle().FramePadding;
  if (size.x == 0.0f) {
    if (look != nullptr) ImGui::PushFont(look->gui->outlined_font(), 0.0f);
    size.x = std::max(ImGui::CalcTextSize(shown, nullptr, true).x, ImGui::CalcTextSize(hint).x) + padding.x * 2;
    if (look != nullptr) ImGui::PopFont();
  }
  // Its id stays that of `label` whichever text it shows.
  const std::string text = std::string(st.hint > 0.0f ? hint : shown) + "###" + label;
  if (look != nullptr) action_button(look, text.c_str(), size);
  else ImGui::Button(text.c_str(), size);
  // Held: by the mouse, Space or a controller's A (ImGui keeps the button
  // active while they are down), or by Enter while it has the keys' focus
  // (ImGui only presses on Enter, it does not hold).
  const bool entered = ImGui::IsItemFocused() && GImGui->NavCursorVisible &&
                       (ImGui::IsKeyDown(ImGuiKey_Enter) || ImGui::IsKeyDown(ImGuiKey_KeypadEnter));
  const bool fires = st.hold.step(ImGui::IsItemActive() || entered, dt);
  if (st.hold.let_go_early()) st.hint = motion::kHoldHint;
  if (st.hint > 0.0f) motion::note_moving();
  const float fill = st.hold.fill();
  if (fill > 0.0f) {
    const ImVec2 min = ImGui::GetItemRectMin(), max = ImGui::GetItemRectMax();
    ImDrawList* list = ImGui::GetWindowDrawList();
    list->PushClipRect(min, ImVec2(min.x + (max.x - min.x) * fill, max.y), true);
    // Red, as what it does cannot be undone, inside the button's frame.
    const ImU32 colour = look != nullptr ? with_alpha(u32(colour::kBadEdge), 0.92f)
                                         : with_alpha(ImGui::GetColorU32(ImGuiCol_PlotHistogram), 0.6f);
    const float in = look != nullptr ? edge_width() : 0.0f;
    list->AddRectFilled(ImVec2(min.x + in, min.y + in), ImVec2(max.x - in, max.y - in), colour, (max.y - min.y) / 2 - in);
    // Its words again, light, over the fill.
    const char* words = st.hint > 0.0f ? hint : shown;
    const char* end = ImGui::FindRenderedTextEnd(words);
    ImFont* font = look != nullptr ? look->gui->outlined_font() : ImGui::GetFont();
    const ImVec2 t = font->CalcTextSizeA(ImGui::GetFontSize(), FLT_MAX, 0.0f, words, end);
    list->AddText(font, ImGui::GetFontSize(),
                  ImVec2(std::floor((min.x + max.x - t.x) / 2), std::floor((min.y + max.y - t.y) / 2)),
                  IM_COL32(255, 255, 255, 255), words, end);
    list->PopClipRect();
  }
  return fires;
}

namespace {

struct ProgressState {
  motion::Outcome outcome;
  ImVec2 size{0.0f, 0.0f};  // The button's, as last drawn.
};
motion::States<ProgressState>& progress_states() {
  static motion::States<ProgressState> states;
  return states;
}

// A tick at `centre`, `s` across.
void tick(ImDrawList* list, ImVec2 c, float s, ImU32 colour, float thick) {
  list->AddLine(ImVec2(c.x - s, c.y), ImVec2(c.x - s * 0.25f, c.y + s * 0.75f), colour, thick);
  list->AddLine(ImVec2(c.x - s * 0.25f, c.y + s * 0.75f), ImVec2(c.x + s, c.y - s * 0.8f), colour, thick);
}

}  // namespace

bool progress_button(const Look* look, const char* label, ImVec2 size, const Running& run, float busy_width,
                     ButtonKind kind, bool refresh) {
  float dt = 0.0f;
  bool fresh = false;
  ProgressState& st = state_of(progress_states(), ImGui::GetID(label), dt, fresh);
  if (fresh) st.outcome.settle(run.running);
  st.outcome.step(run.running, run.failed, dt);
  using Shown = motion::Outcome::Shown;
  const float morph = st.outcome.bar();
  if (morph <= 0.0f && st.outcome.shown() == Shown::Idle) {
    const bool clicked = kind == ButtonKind::Gold ? gold_button(look, label, size, false, refresh)
                         : look != nullptr        ? action_button(look, label, size)
                                                  : ImGui::Button(i18n::tr(label), size);
    st.size = ImGui::GetItemRectSize();
    return clicked;
  }
  const float em = ImGui::GetFontSize();
  const char* shown = i18n::tr(label);
  const float room = std::max(1.0f, ImGui::GetContentRegionAvail().x);
  ImVec2 from = st.size;
  if (from.x <= 0.0f) {
    // Never drawn as a button: as large as it would be.
    from.x = size.x > 0.0f ? size.x : size.x < 0.0f ? room + size.x : ImGui::CalcTextSize(shown, nullptr, true).x + em * 2.0f;
    from.y = size.y > 0.0f ? size.y : ImGui::GetFrameHeight();
  }
  from.x = std::min(from.x, room);
  // As wide as asked while it runs; else as the button, or as its words on
  // the bar, if they are longer.
  float to = busy_width > 0.0f ? busy_width : busy_width < 0.0f ? std::max(from.x, room + busy_width) : from.x;
  if (busy_width == 0.0f && !run.text.empty())
    to = std::min(room, std::max(to, ImGui::CalcTextSize(run.text.c_str()).x + em * 2.0f));
  const float width = std::floor(motion::mix(from.x, to, morph)), height = from.y;
  ImVec2 min = ImGui::GetCursorScreenPos();
  ImGui::Dummy(ImVec2(width, height));
  if (st.outcome.shown() == Shown::Failure && !motion::reduced())
    min.x += std::floor(motion::shake(st.outcome.progress()) * em * 0.45f);
  const ImVec2 max(min.x + width, min.y + height);
  ImDrawList* list = ImGui::GetWindowDrawList();
  const float round = height / 2, edge = edge_width();
  const bool blue = look != nullptr && ground() == Ground::Blue;
  // The button's colours, turning into the bar's.
  ImU32 button_fill, button_border, button_text, track, track_border, bar;
  if (look == nullptr) {
    button_fill = ImGui::GetColorU32(ImGuiCol_Button);
    button_border = ImGui::GetColorU32(ImGuiCol_Border);
    button_text = ImGui::GetColorU32(ImGuiCol_Text);
    track = ImGui::GetColorU32(ImGuiCol_FrameBg);
    track_border = ImGui::GetColorU32(ImGuiCol_Border);
    bar = ImGui::GetColorU32(ImGuiCol_PlotHistogram);
  } else if (kind == ButtonKind::Gold) {
    button_fill = u32(colour::kBrightGold), button_border = u32(colour::kGold), button_text = u32(colour::kInk);
    track = u32(blue ? colour::kNavyEdge : colour::kPaperLine), track_border = u32(colour::kGold), bar = u32(colour::kBlue);
  } else {
    button_fill = blue ? u32(ImVec4(0, 0, 0, 0)) : u32(colour::kBlue);
    button_border = u32(blue ? colour::kGold : colour::kBrightGold);
    button_text = u32(blue ? colour::kLight : ImVec4(1, 1, 1, 1));
    track = u32(blue ? colour::kNavyEdge : colour::kPaperLine), track_border = button_border, bar = u32(colour::kBlue);
  }
  list->AddRectFilled(min, max, mix_colour(button_fill, track, morph), round);
  // What is done of it.
  float from_x = 0.0f, to_x = 0.0f;
  ImU32 fill_colour = bar;
  const Shown state = st.outcome.shown();
  if (state == Shown::Running) {
    if (run.fraction >= 0.0f) {
      to_x = std::clamp(run.fraction, 0.0f, 1.0f);
    } else {
      // A third of the bar, going across again and again.
      const float t = static_cast<float>(std::fmod(now() * 0.6, 1.0));
      from_x = std::max(0.0f, t * 1.3f - 0.3f);
      to_x = std::min(1.0f, t * 1.3f);
      motion::note_moving();
    }
  } else {
    // The tick or the shake, and after them, going back to a button, the
    // bar full in the colour of how it went, fading.
    const bool good = state == Shown::Success || (state == Shown::Idle && !run.failed);
    to_x = 1.0f;
    fill_colour = look != nullptr ? u32(good ? colour::kGoodEdge : colour::kBadEdge)
                                  : (good ? IM_COL32(92, 154, 74, 255) : IM_COL32(198, 74, 52, 255));
  }
  if (to_x > from_x) {
    list->PushClipRect(ImVec2(min.x + width * from_x, min.y), ImVec2(min.x + width * to_x, max.y), true);
    list->AddRectFilled(min, max, with_alpha(fill_colour, morph), round);
    list->PopClipRect();
  }
  list->AddRect(ImVec2(min.x + edge / 2, min.y + edge / 2), ImVec2(max.x - edge / 2, max.y - edge / 2),
                mix_colour(button_border, track_border, morph), round, 0, edge);
  ImFont* font = look != nullptr ? look->gui->outlined_font() : ImGui::GetFont();
  const float text_size = ImGui::GetFontSize();
  // The button's text fading out, the bar's in.
  if (morph < 1.0f) {
    const char* end = ImGui::FindRenderedTextEnd(shown);
    const ImVec2 t = font->CalcTextSizeA(text_size, FLT_MAX, 0.0f, shown, end);
    list->PushClipRect(min, max, true);
    list->AddText(font, text_size, ImVec2(std::floor((min.x + max.x - t.x) / 2), std::floor((min.y + max.y - t.y) / 2)),
                  with_alpha(button_text, std::max(0.0f, 1.0f - morph * 2.0f)), shown, end);
    list->PopClipRect();
  }
  const ImVec2 centre((min.x + max.x) / 2, (min.y + max.y) / 2);
  // The button's words go in the first half of the change, the bar's come in
  // the second, so that the two are never read over each other.
  const float words_alpha = std::clamp(morph * 2.0f - 1.0f, 0.0f, 1.0f);
  if (state == Shown::Running) {
    std::string words = run.text;
    if (words.empty() && run.fraction >= 0.0f) words = std::to_string(static_cast<int>(run.fraction * 100.0f + 0.5f)) + " %";
    if (!words.empty()) {
      const ImVec2 t = font->CalcTextSizeA(text_size, FLT_MAX, 0.0f, words.c_str());
      const ImVec2 at(std::floor(centre.x - t.x / 2), std::floor(centre.y - t.y / 2));
      list->PushClipRect(min, max, true);
      if (look != nullptr)
        outlined_text(list, font, text_size, at, with_alpha(IM_COL32(255, 255, 255, 255), words_alpha),
                      with_alpha(IM_COL32(13, 42, 82, 255), words_alpha), words.c_str());
      else
        list->AddText(font, text_size, at, with_alpha(ImGui::GetColorU32(ImGuiCol_Text), words_alpha), words.c_str());
      list->PopClipRect();
    }
  } else if (state == Shown::Success || (state == Shown::Idle && !run.failed)) {
    // The tick springs up, then stays until the button comes back.
    const float pop = motion::reduced() || state == Shown::Idle ? 1.0f : motion::spring(std::min(1.0f, st.outcome.progress() * 3.0f));
    tick(list, centre, height * 0.28f * pop, with_alpha(IM_COL32(255, 255, 255, 255), words_alpha), std::max(2.0f, em / 6));
  } else {
    const float s = height * 0.22f, thick = std::max(2.0f, em / 6);
    const ImU32 white = with_alpha(IM_COL32(255, 255, 255, 255), words_alpha);
    list->AddLine(ImVec2(centre.x - s, centre.y - s), ImVec2(centre.x + s, centre.y + s), white, thick);
    list->AddLine(ImVec2(centre.x - s, centre.y + s), ImVec2(centre.x + s, centre.y - s), white, thick);
  }
  return false;
}

namespace {

struct HandoffState {
  motion::Tween shown{1.0f};  // What it stood for: how opaque.
  bool waited = false;        // The placeholders were shown.
  ImRect placeholders;        // Where, last.
  int lines = 0;
};
motion::States<HandoffState>& handoff_states() {
  static motion::States<HandoffState> states;
  return states;
}
struct OpenHandoff {
  HandoffState* state;
  bool ready;
  float alpha;
  const Look* look;
};
std::vector<OpenHandoff>& open_handoffs() {
  static std::vector<OpenHandoff> handoffs;
  return handoffs;
}

// The pale bars of placeholders: `lines` of them from `at`, `width` wide,
// a light going over them slowly.
void draw_placeholders(const Look* look, ImDrawList* list, ImVec2 at, float width, int lines, float alpha) {
  const float pitch = ImGui::GetTextLineHeightWithSpacing(), em = ImGui::GetFontSize();
  const float height = std::floor(em * 0.62f);
  ImU32 base;
  if (look == nullptr) base = ImGui::GetColorU32(ImGuiCol_FrameBg);
  else base = u32(ground() == Ground::Paper ? colour::kPaperLine : ground() == Ground::Blue ? colour::kNavyEdge : colour::kWoodGap);
  const ImU32 light = look == nullptr ? ImGui::GetColorU32(ImGuiCol_FrameBgHovered)
                                      : u32(lighter(ImGui::ColorConvertU32ToFloat4(base), 0.07f));
  static constexpr float kWidths[] = {0.92f, 0.68f, 0.84f, 0.55f, 0.76f};
  for (int i = 0; i < lines; ++i) {
    const float w = std::floor(width * kWidths[i % 5]);
    const float y = std::floor(at.y + pitch * static_cast<float>(i) + (pitch - height) / 2);
    float k = 0.0f;
    if (!motion::reduced())
      k = 0.5f + 0.5f * std::sin(static_cast<float>(now()) * 2.0f * IM_PI / motion::kShimmer - static_cast<float>(i) * 0.7f);
    list->AddRectFilled(ImVec2(at.x, y), ImVec2(at.x + w, y + height), with_alpha(mix_colour(base, light, k), alpha), height / 2);
  }
}

}  // namespace

bool begin_handoff(const Look* look, const char* id, bool ready, int lines) {
  ImGui::PushID(id);
  float dt = 0.0f;
  bool fresh = false;
  HandoffState& st = state_of(handoff_states(), ImGui::GetID("##handoff"), dt, fresh);
  if (!ready) {
    st.waited = true;
    st.shown.snap(0.0f);
    st.lines = std::max(1, lines);
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float width = std::max(1.0f, ImGui::GetContentRegionAvail().x);
    const float height = ImGui::GetTextLineHeightWithSpacing() * static_cast<float>(st.lines) - ImGui::GetStyle().ItemSpacing.y;
    ImGui::Dummy(ImVec2(width, height));
    st.placeholders = ImRect(at, ImVec2(at.x + width, at.y + height));
    draw_placeholders(look, ImGui::GetWindowDrawList(), at, width, st.lines, 1.0f);
    motion::note_moving();
    open_handoffs().push_back({&st, false, 1.0f, look});
    return false;
  }
  if (fresh) {
    st.shown.snap(1.0f);
    st.waited = false;
  } else if (st.waited) {
    st.waited = false;
    st.shown.go(1.0f, motion::fade(motion::kFade));
  }
  st.shown.step(dt);
  const float alpha = st.shown.value();
  if (alpha < 1.0f) ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * alpha);
  ImGui::BeginGroup();
  open_handoffs().push_back({&st, true, alpha, look});
  return true;
}

void end_handoff() {
  std::vector<OpenHandoff>& handoffs = open_handoffs();
  if (handoffs.empty()) return;
  const OpenHandoff open = handoffs.back();
  handoffs.pop_back();
  if (open.ready) {
    ImGui::EndGroup();
    if (open.alpha < 1.0f) {
      ImGui::PopStyleVar();
      // The placeholders fading out where they were, over what came.
      const ImRect& r = open.state->placeholders;
      draw_placeholders(open.look, ImGui::GetWindowDrawList(), r.Min, r.GetWidth(), open.state->lines, 1.0f - open.alpha);
    }
  }
  ImGui::PopID();
}

// Popups and windows that grow.

Ghost::Mark Ghost::mark(const ImDrawList* list) {
  return Mark{std::max(0, list->CmdBuffer.Size - 1), static_cast<unsigned>(list->IdxBuffer.Size),
              static_cast<unsigned>(list->VtxBuffer.Size)};
}

void Ghost::capture(const ImDrawList* list, Mark from, ImVec2 anchor) {
  parts_.clear();
  anchor_ = anchor;
  going_ = false;
  for (int i = from.cmd; i < list->CmdBuffer.Size; ++i) {
    const ImDrawCmd& cmd = list->CmdBuffer[i];
    if (cmd.UserCallback != nullptr) continue;
    const unsigned first = std::max(cmd.IdxOffset, from.idx), end = cmd.IdxOffset + cmd.ElemCount;
    if (end <= first) continue;
    Part part{cmd.TexRef, cmd.ClipRect, {}};
    part.vertices.reserve(end - first);
    for (unsigned k = first; k < end && k < static_cast<unsigned>(list->IdxBuffer.Size); ++k) {
      const unsigned v = list->IdxBuffer[static_cast<int>(k)] + cmd.VtxOffset;
      if (v < static_cast<unsigned>(list->VtxBuffer.Size)) part.vertices.push_back(list->VtxBuffer[static_cast<int>(v)]);
    }
    part.vertices.resize(part.vertices.size() / 3 * 3);
    if (!part.vertices.empty()) parts_.push_back(std::move(part));
  }
}

void Ghost::start() {
  going_ = !parts_.empty();
  time_ = 0.0f;
  drawn_at_ = -1.0;
}

bool Ghost::draw(ImDrawList* to) {
  if (!going_) return false;
  // By ImGui's time, which counts every frame begun: the game begins more
  // than one a picture.
  const double when = now();
  if (drawn_at_ >= 0.0) time_ += static_cast<float>(std::clamp(when - drawn_at_, 0.0, static_cast<double>(motion::kLongestStep)));
  drawn_at_ = when;
  const float duration = motion::fade(motion::kMenuClose);
  if (time_ >= duration) {
    going_ = false;
    parts_.clear();
    return false;
  }
  motion::note_moving();
  const float t = motion::ease(time_ / duration);
  const float scale = motion::reduced() ? 1.0f : motion::mix(1.0f, 0.9f, t), alpha = 1.0f - t;
  for (const Part& part : parts_) {
    to->PushClipRect(ImVec2(part.clip.x, part.clip.y), ImVec2(part.clip.z, part.clip.w), false);
    to->PushTexture(part.texture);
    // In pieces, each well within what 16-bit indices reach.
    for (std::size_t at = 0; at < part.vertices.size(); at += 3 * 10000) {
      const int count = static_cast<int>(std::min<std::size_t>(3 * 10000, part.vertices.size() - at));
      to->PrimReserve(count, count);
      for (int k = 0; k < count; ++k) {
        const ImDrawVert& v = part.vertices[at + static_cast<std::size_t>(k)];
        const ImDrawIdx index = static_cast<ImDrawIdx>(to->_VtxCurrentIdx);
        to->PrimWriteVtx(ImVec2(anchor_.x + (v.pos.x - anchor_.x) * scale, anchor_.y + (v.pos.y - anchor_.y) * scale), v.uv,
                         with_alpha(v.col, alpha));
        to->PrimWriteIdx(index);
      }
    }
    to->PopTexture();
    to->PopClipRect();
  }
  return true;
}

void transform(ImDrawList* list, Ghost::Mark from, ImVec2 anchor, float scale, float alpha) {
  if (scale == 1.0f && alpha >= 1.0f) return;
  for (int i = static_cast<int>(from.vtx); i < list->VtxBuffer.Size; ++i) {
    ImDrawVert& v = list->VtxBuffer[i];
    v.pos = ImVec2(anchor.x + (v.pos.x - anchor.x) * scale, anchor.y + (v.pos.y - anchor.y) * scale);
    v.col = with_alpha(v.col, alpha);
  }
}

namespace {

struct PopupState {
  bool has_origin = false;
  ImRect origin;
  motion::Tween grown{1.0f};
  double grown_at = -1.0;  // ImGui's time when it was drawn last.
  bool open = false;  // Drawn last frame.
  Ghost ghost;
};
motion::States<PopupState>& popup_states() {
  static motion::States<PopupState> states;
  return states;
}
struct OpenPopup {
  PopupState* state;
};
std::vector<OpenPopup>& open_popups() {
  static std::vector<OpenPopup> popups;
  return popups;
}

// Where in `window` a popup grows from: the point of it nearest the middle
// of what opened it (its middle, without one).
ImVec2 anchor_in(const ImGuiWindow* window, const PopupState& st) {
  const ImVec2 min = window->Pos, max(window->Pos.x + window->Size.x, window->Pos.y + window->Size.y);
  if (!st.has_origin) return ImVec2((min.x + max.x) / 2, (min.y + max.y) / 2);
  const ImVec2 c = st.origin.GetCenter();
  return ImVec2(std::clamp(c.x, min.x, max.x), std::clamp(c.y, min.y, max.y));
}

PopupState& popup_state(const char* id) {
  float dt = 0.0f;
  bool fresh = false;
  return state_of(popup_states(), ImGui::GetID(id), dt, fresh);
}

// After BeginPopup: true, the state put on the stack for end_popup; false,
// a popup that closed since the last frame shrinks away.
bool popup_begun(PopupState& st, bool open) {
  if (open) {
    if (ImGui::IsWindowAppearing() || !st.open) {
      st.grown.snap(0.0f);
      st.grown.go(1.0f, motion::fade(motion::kMenuOpen));
      st.grown_at = -1.0;
    }
    st.open = true;
    open_popups().push_back({&st});
    return true;
  }
  if (st.open) st.ghost.start();
  st.open = false;
  if (st.ghost.active()) st.ghost.draw(ImGui::GetForegroundDrawList());
  return false;
}

}  // namespace

void open_popup(const char* id) { open_popup(id, ImRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax())); }

void open_popup(const char* id, const ImRect& origin) {
  PopupState& st = popup_state(id);
  st.has_origin = true;
  st.origin = origin;
  ImGui::OpenPopup(id);
}

bool begin_popup(const char* id, ImGuiWindowFlags flags) {
  PopupState& st = popup_state(id);
  return popup_begun(st, ImGui::BeginPopup(id, flags));
}

bool begin_popup_modal(const char* name, bool* open, ImGuiWindowFlags flags) {
  PopupState& st = popup_state(name);
  return popup_begun(st, ImGui::BeginPopupModal(name, open, flags));
}

void popup_closed(const char* id) { popup_begun(popup_state(id), false); }

void end_popup() {
  std::vector<OpenPopup>& popups = open_popups();
  if (!popups.empty()) {
    PopupState& st = *popups.back().state;
    popups.pop_back();
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    const ImVec2 anchor = anchor_in(window, st);
    // Kept as it is, to shrink away when it closes; then grown as far as it is.
    st.ghost.capture(window->DrawList, Ghost::Mark{}, anchor);
    const double t_now = now();
    if (st.grown_at >= 0.0) st.grown.step(static_cast<float>(std::min(t_now - st.grown_at, static_cast<double>(motion::kLongestStep))));
    st.grown_at = t_now;
    const float t = st.grown.value();
    transform(window->DrawList, Ghost::Mark{}, anchor, motion::reduced() ? 1.0f : motion::mix(0.88f, 1.0f, t), t);
  }
  ImGui::EndPopup();
}

namespace {

struct GrowState {
  motion::Tween grown{1.0f};
};
motion::States<GrowState>& grow_states() {
  static motion::States<GrowState> states;
  return states;
}

}  // namespace

void grow_window(ImVec2 origin) {
  ImGuiWindow* window = ImGui::GetCurrentWindow();
  float dt = 0.0f;
  bool fresh = false;
  GrowState& st = state_of(grow_states(), window->ID, dt, fresh);
  if (fresh || ImGui::IsWindowAppearing()) {
    st.grown.snap(0.0f);
    st.grown.go(1.0f, motion::fade(motion::kMenuOpen));
    dt = 0.0f;
  }
  st.grown.step(dt);
  const float t = st.grown.value();
  const ImVec2 min = window->Pos, max(window->Pos.x + window->Size.x, window->Pos.y + window->Size.y);
  const ImVec2 anchor(std::clamp(origin.x, min.x, max.x), std::clamp(origin.y, min.y, max.y));
  transform(window->DrawList, Ghost::Mark{}, anchor, motion::reduced() ? 1.0f : motion::mix(0.9f, 1.0f, t), t);
}

float appear(const char* key) {
  // When each was last asked for: one not asked for a moment is new again.
  static std::unordered_map<ImGuiID, std::pair<double, motion::Tween>> shown;
  const ImGuiID id = ImHashStr(key);
  const double t = now();
  auto found = shown.find(id);
  if (found == shown.end() || t - found->second.first > 0.25) {
    if (shown.size() > 64) shown.clear();
    found = shown.insert_or_assign(id, std::make_pair(t, motion::Tween(0.0f))).first;
    found->second.second.go(1.0f, motion::fade(motion::kFade));
  }
  const float dt = static_cast<float>(std::min(t - found->second.first, static_cast<double>(motion::kLongestStep)));
  found->second.first = t;
  found->second.second.step(dt);
  return found->second.second.value();
}

namespace {

struct SwitchedState {
  int value = 0, order = 0, from = 0;
  bool known = false;
  motion::Tween shown{1.0f};
};

}  // namespace

ImRect glide_rect(const char* id, const ImRect& target) {
  struct RectState {
    motion::Tween x0, y0, x1, y1;
    bool placed = false;
  };
  static motion::States<RectState> states;
  float dt = 0.0f;
  bool fresh = false;
  RectState& st = state_of(states, ImGui::GetID(id), dt, fresh);
  if (!st.placed) {
    st.x0.snap(target.Min.x), st.y0.snap(target.Min.y), st.x1.snap(target.Max.x), st.y1.snap(target.Max.y);
    st.placed = true;
  } else {
    const float time = motion::travel(motion::kGlide);
    st.x0.go(target.Min.x, time), st.y0.go(target.Min.y, time), st.x1.go(target.Max.x, time), st.y1.go(target.Max.y, time);
  }
  st.x0.step(dt), st.y0.step(dt), st.x1.step(dt), st.y1.step(dt);
  return ImRect(st.x0.value(), st.y0.value(), st.x1.value(), st.y1.value());
}

float switched(const char* id, int value, int order, int* from) {
  static motion::States<SwitchedState> states;
  float dt = 0.0f;
  bool fresh = false;
  SwitchedState& st = state_of(states, ImGui::GetID(id), dt, fresh);
  if (!st.known) {
    st.known = true;
    st.value = value;
    st.order = order;
  } else if (st.value != value) {
    st.from = order < st.order ? -1 : order > st.order ? 1 : 0;
    st.value = value;
    st.order = order;
    st.shown.snap(0.0f);
    st.shown.go(1.0f, motion::fade(motion::kFade * 1.25f));
    dt = 0.0f;
  }
  st.shown.step(dt);
  if (from != nullptr) *from = st.from;
  return st.shown.value();
}

ImVec2 switched_offset(float shown, int from, ImVec2 along, ImVec2 in) {
  if (motion::reduced() || shown >= 1.0f) return ImVec2(0.0f, 0.0f);
  const float away = (1.0f - shown) * ImGui::GetFontSize();
  // From the side of what was chosen: from below when it is further down
  // (or right), from above when further up; and in from the choices' side.
  const float f = static_cast<float>(from) * 0.8f;
  return ImVec2(std::floor(away * (along.x * f - in.x * 1.2f)), std::floor(away * (along.y * f - in.y * 1.2f)));
}

namespace {

motion::States<motion::Tween>& switch_states() {
  static motion::States<motion::Tween> states;
  return states;
}

}  // namespace

bool toggle_switch(const char* label, bool* on) {
  const ImGuiStyle& style = ImGui::GetStyle();
  const float h = ImGui::GetFrameHeight(), w = std::floor(h * 1.8f);
  const char* end = ImGui::FindRenderedTextEnd(label);
  const ImVec2 text = ImGui::CalcTextSize(label, end);
  const ImVec2 min = ImGui::GetCursorScreenPos();
  const ImVec2 size(w + (text.x > 0.0f ? style.ItemInnerSpacing.x + text.x : 0.0f), h);
  const bool clicked = ImGui::InvisibleButton(label, size, ImGuiButtonFlags_EnableNav);
  if (clicked) *on = !*on;
  const bool hovered = ImGui::IsItemHovered();
  float dt = 0.0f;
  bool fresh = false;
  motion::Tween& knob = state_of(switch_states(), ImGui::GetItemID(), dt, fresh);
  if (fresh) knob.snap(*on ? 1.0f : 0.0f);
  knob.go(*on ? 1.0f : 0.0f, motion::travel(motion::kToggle));
  knob.step(dt);
  const float v = knob.value();
  ImDrawList* list = ImGui::GetWindowDrawList();
  const ImU32 off_colour = ImGui::GetColorU32(hovered ? ImGuiCol_FrameBgHovered : ImGuiCol_FrameBg);
  const ImU32 on_colour = ImGui::GetColorU32(hovered ? ImGuiCol_ButtonHovered : ImGuiCol_ButtonActive);
  list->AddRectFilled(min, ImVec2(min.x + w, min.y + h), mix_colour(off_colour, on_colour, v), h / 2);
  const float r = h / 2 - std::max(2.0f, std::floor(h / 10));
  const float k = knob.moving() ? motion::squash(knob.progress()) : 0.0f;
  const ImVec2 centre(motion::mix(min.x + h / 2, min.x + w - h / 2, v), min.y + h / 2);
  list->AddEllipseFilled(centre, ImVec2(r * (1.0f + 0.25f * k), r * (1.0f - 0.15f * k)), ImGui::GetColorU32(ImGuiCol_Text));
  if (text.x > 0.0f)
    list->AddText(ImVec2(min.x + w + style.ItemInnerSpacing.x, min.y + style.FramePadding.y), ImGui::GetColorU32(ImGuiCol_Text),
                  label, end);
  ImGui::RenderNavCursor(ImRect(min, ImVec2(min.x + size.x, min.y + size.y)), ImGui::GetItemID());
  return clicked;
}

}  // namespace bd::app::menu
