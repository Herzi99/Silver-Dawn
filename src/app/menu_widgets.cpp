#include "app/menu_widgets.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

#include "core/i18n.h"
#include "imgui_internal.h"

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

ImVec4 lighter(const ImVec4& c, float by) {
  return ImVec4(std::min(c.x + by, 1.0f), std::min(c.y + by, 1.0f), std::min(c.z + by, 1.0f), c.w);
}

float edge_width() { return std::max(2.0f, std::floor(ImGui::GetFontSize() / 8)); }

// A rounded button in ImGui's own way (keys, controller and mouse), in the
// look's colours.
bool pill(const char* label, ImVec2 size, const ImVec4& fill, const ImVec4& border, const ImVec4& text, ImFont* font,
          ImVec2 padding) {
  ImGui::PushStyleColor(ImGuiCol_Button, fill);
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, fill.w == 0.0f ? ImVec4(1, 1, 1, 0.10f) : lighter(fill, 0.06f));
  ImGui::PushStyleColor(ImGuiCol_ButtonActive, fill.w == 0.0f ? ImVec4(1, 1, 1, 0.16f) : lighter(fill, -0.05f));
  ImGui::PushStyleColor(ImGuiCol_Border, border);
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
  return pill(label, size, chosen ? colour::kBrightGold : colour::kPaperLight, chosen ? colour::kGold : colour::kPaperLine,
              colour::kInk, chosen ? look->gui->outlined_font() : look->gui->plain_font(), ImVec2(em * 0.75f, em * 0.28f));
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
  const ImVec2 min = ImGui::GetCursorScreenPos();
  const bool clicked = ImGui::InvisibleButton(label, size, ImGuiButtonFlags_EnableNav);
  const bool hovered = ImGui::IsItemHovered();
  const ImVec2 max(min.x + size.x, min.y + size.y);
  ImDrawList* list = ImGui::GetWindowDrawList();
  const float edge = edge_width();
  const ImVec4 fill = chosen ? colour::kBlue : colour::kNavy;
  list->AddRectFilled(min, max, u32(hovered ? lighter(fill, 0.05f) : fill), size.y / 2);
  list->AddRect(ImVec2(min.x + edge / 2, min.y + edge / 2), ImVec2(max.x - edge / 2, max.y - edge / 2),
                u32(chosen ? colour::kBrightGold : colour::kNavyEdge), size.y / 2, 0, edge);
  const float y = std::floor(min.y + (size.y - text.y) / 2);
  float x = std::floor(min.x + (size.x - text.x) / 2);
  if (mark) {
    diamond(list, ImVec2(min.x + em * 1.05f, min.y + size.y / 2), em * 0.32f,
            u32(chosen ? colour::kBrightGold : colour::kNavyText));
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
  ImGui::RenderNavCursor(ImRect(min, max), ImGui::GetItemID());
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
  const ImVec2 max(min.x + size.x, min.y + size.y);
  ImDrawList* list = ImGui::GetWindowDrawList();
  const float edge = edge_width();
  const ImVec4 fill = chosen ? ImVec4(0.992f, 0.925f, 0.690f, 1.0f) : hovered ? ImVec4(1.0f, 0.98f, 0.92f, 1.0f) : colour::kPaperLight;
  const ImVec4 border = chosen ? colour::kBrightGold : hovered ? colour::kPaperEdge : colour::kPaperLine;
  list->AddRectFilled(min, max, u32(fill), em * 0.5f);
  list->AddRect(ImVec2(min.x + edge / 2, min.y + edge / 2), ImVec2(max.x - edge / 2, max.y - edge / 2), u32(border), em * 0.5f, 0, edge);
  list->AddText(font, em, ImVec2(min.x + pad.x, min.y + pad.y), u32(colour::kInk), label.c_str(), nullptr, wrap);
  if (!detail.empty())
    list->AddText(soft, small, ImVec2(max.x - pad.x - (detail_width - em * 0.8f), min.y + pad.y + (em - small) / 2),
                  u32(colour::kInkSoft), detail.c_str());
  ImGui::RenderNavCursor(ImRect(min, max), ImGui::GetItemID());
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

}  // namespace bd::app::menu
