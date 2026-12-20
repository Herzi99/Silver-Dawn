#include "app/tracker_look.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <string>

#include "imgui_internal.h"

namespace bd::app::seal {

namespace {

constexpr float kPi = 3.14159265f;

float radians(float degrees) { return degrees * kPi / 180; }

// The letter after the one at `s`, in UTF-8.
const char* next_letter(const char* s, const char* end) {
  unsigned int c = 0;
  return s + ImTextCharFromUtf8(&c, s, end);
}

}  // namespace

ImU32 faded(ImU32 colour, float alpha) {
  const ImU32 a = static_cast<ImU32>(std::clamp(alpha, 0.0f, 1.0f) * static_cast<float>((colour >> IM_COL32_A_SHIFT) & 0xFF));
  return (colour & ~IM_COL32_A_MASK) | (a << IM_COL32_A_SHIFT);
}

ImU32 mixed(ImU32 colour, ImU32 under, float alpha) {
  const auto part = [&](int shift) {
    const float a = static_cast<float>((colour >> shift) & 0xFF), b = static_cast<float>((under >> shift) & 0xFF);
    return static_cast<ImU32>(b + (a - b) * alpha + 0.5f) << shift;
  };
  return part(IM_COL32_R_SHIFT) | part(IM_COL32_G_SHIFT) | part(IM_COL32_B_SHIFT) | IM_COL32_A_MASK;
}

Look board(ImDrawList* draw, ImVec2 origin, ImVec2 size) {
  Look look{origin, size.x / 768};
  const ImVec2 end(origin.x + size.x, origin.y + size.y);
  // Framed as the rest of the menu is: a board of dark wood in a gold
  // frame (app/menu_widgets.h), the blue board on it.
  draw->AddRectFilled(origin, end, kWood, look.s(18));
  draw->AddRect(ImVec2(origin.x + look.s(1.5f), origin.y + look.s(1.5f)), ImVec2(end.x - look.s(1.5f), end.y - look.s(1.5f)), kGold,
                look.s(18), 0, look.s(3));
  draw->AddRectFilled(look.at(11, 11), look.at(757, 565), kBoard, look.s(12));
  // The gold frame 18 units in, and a thin darker line inside it, as an
  // inlay.
  draw->AddRect(look.at(19, 19), look.at(749, 557), kGold, look.s(12), 0, look.s(2));
  draw->AddRect(look.at(24.5f, 24.5f), look.at(743.5f, 551.5f), kDarkGold, look.s(8), 0, std::max(1.0f, look.s(1)));
  return look;
}

void text(ImDrawList* draw, const Look& look, ImVec2 at, float size, ImU32 colour, std::string_view s, bool bold, float spacing) {
  ImFont* font = ImGui::GetFont();
  const float px = look.s(size);
  const float thick = bold ? std::max(1.0f, look.s(0.6f)) : 0;
  if (spacing == 0) {
    draw->AddText(font, px, at, colour, s.data(), s.data() + s.size());
    if (bold) draw->AddText(font, px, ImVec2(at.x + thick, at.y), colour, s.data(), s.data() + s.size());
    return;
  }
  const char* end = s.data() + s.size();
  for (const char* c = s.data(); c < end;) {
    const char* n = next_letter(c, end);
    draw->AddText(font, px, at, colour, c, n);
    if (bold) draw->AddText(font, px, ImVec2(at.x + thick, at.y), colour, c, n);
    at.x += font->CalcTextSizeA(px, FLT_MAX, 0, c, n).x + look.s(spacing);
    c = n;
  }
}

ImVec2 text_size(const Look& look, float size, std::string_view s, bool bold, float spacing) {
  ImFont* font = ImGui::GetFont();
  const float px = look.s(size);
  ImVec2 out = font->CalcTextSizeA(px, FLT_MAX, 0, s.data(), s.data() + s.size());
  if (bold) out.x += std::max(1.0f, look.s(0.6f));
  if (spacing != 0) {
    int letters = 0;
    const char* end = s.data() + s.size();
    for (const char* c = s.data(); c < end; c = next_letter(c, end)) ++letters;
    out.x += look.s(spacing) * static_cast<float>(std::max(0, letters - 1));
  }
  return out;
}

float wrapped(ImDrawList* draw, const Look& look, ImVec2 at, float width, float size, ImU32 colour, std::string_view s) {
  ImFont* font = ImGui::GetFont();
  const float px = look.s(size);
  draw->AddText(font, px, at, colour, s.data(), s.data() + s.size(), look.s(width));
  return font->CalcTextSizeA(px, FLT_MAX, look.s(width), s.data(), s.data() + s.size()).y / look.u;
}

void arc(ImDrawList* draw, ImVec2 centre, float radius, float from, float to, ImU32 colour, float thickness) {
  const float a0 = radians(from), a1 = radians(to);
  if (std::abs(to - from) > 0.01f) {
    draw->PathArcTo(centre, radius, a0, a1, std::max(8, static_cast<int>(std::abs(to - from) / 3)));
    draw->PathStroke(colour, 0, thickness);
  }
  // Round ends, as an SVG stroke with round line caps.
  for (const float a : {a0, a1})
    draw->AddCircleFilled(ImVec2(centre.x + radius * std::cos(a), centre.y + radius * std::sin(a)), thickness / 2, colour, 16);
}

void dashed_circle(ImDrawList* draw, ImVec2 centre, float radius, float dash, float gap, ImU32 colour, float thickness) {
  const float round = 2 * kPi * radius;
  const int dashes = std::max(1, static_cast<int>(round / (dash + gap)));
  const float step = 2 * kPi / static_cast<float>(dashes), part = step * dash / (dash + gap);
  for (int i = 0; i < dashes; ++i) {
    const float a = step * static_cast<float>(i);
    draw->PathArcTo(centre, radius, a, a + part, 3);
    draw->PathStroke(colour, 0, thickness);
  }
}

void tick(ImDrawList* draw, ImVec2 min, ImVec2 max, ImU32 colour, float thickness) {
  const float w = max.x - min.x, h = max.y - min.y;
  const ImVec2 points[] = {ImVec2(min.x + w * 0.12f, min.y + h * 0.55f), ImVec2(min.x + w * 0.4f, min.y + h * 0.82f),
                           ImVec2(min.x + w * 0.9f, min.y + h * 0.2f)};
  draw->AddPolyline(points, 3, colour, 0, thickness);
}

void star(ImDrawList* draw, ImVec2 centre, float radius, ImU32 colour) {
  // A star as five triangles about a pentagon, which ImGui fills (it fills
  // only convex shapes).
  ImVec2 outer[5], inner[5];
  for (int i = 0; i < 5; ++i) {
    const float a = radians(-90.0f + 72.0f * static_cast<float>(i));
    const float b = radians(-90.0f + 36.0f + 72.0f * static_cast<float>(i));
    outer[i] = ImVec2(centre.x + radius * std::cos(a), centre.y + radius * std::sin(a));
    inner[i] = ImVec2(centre.x + radius * 0.42f * std::cos(b), centre.y + radius * 0.42f * std::sin(b));
  }
  draw->AddConvexPolyFilled(inner, 5, colour);
  for (int i = 0; i < 5; ++i) draw->AddTriangleFilled(inner[(i + 4) % 5], outer[i], inner[i], colour);
}

void chest(ImDrawList* draw, ImVec2 min, ImVec2 max, bool open) {
  // Drawn on a grid of 32 by 28, as the design's picture of it.
  const float k = std::min((max.x - min.x) / 32, (max.y - min.y) / 28);
  const auto p = [&](float x, float y) { return ImVec2(min.x + x * k, min.y + y * k); };
  const ImU32 edge = IM_COL32(0x3b, 0x24, 0x12, 255);
  const float line = std::max(1.0f, 1.5f * k);
  if (open) {
    // The lid thrown up, and a glint of what is inside.
    draw->AddCircleFilled(p(16, 7), 3 * k, IM_COL32(0xff, 0xe6, 0x8a, 255), 12);
    const ImVec2 lid[] = {p(4, 10), p(6, 3), p(26, 3), p(28, 10)};
    draw->AddConvexPolyFilled(lid, 4, IM_COL32(0x8a, 0x4f, 0x1e, 255));
    draw->AddPolyline(lid, 4, edge, ImDrawFlags_Closed, line);
  } else {
    draw->PathLineTo(p(4, 13));
    draw->PathBezierQuadraticCurveTo(p(16, 5), p(28, 13), 12);
    draw->PathFillConvex(IM_COL32(0x8a, 0x4f, 0x1e, 255));
    draw->PathLineTo(p(4, 13));
    draw->PathBezierQuadraticCurveTo(p(16, 5), p(28, 13), 12);
    draw->PathStroke(edge, ImDrawFlags_Closed, line);
  }
  draw->AddRectFilled(p(4, 12), p(28, 25), open ? IM_COL32(0xc9, 0x8a, 0x3a, 255) : IM_COL32(0xa8, 0x66, 0x2c, 255), 2 * k);
  draw->AddRect(p(4, 12), p(28, 25), edge, 2 * k, 0, line);
  draw->AddRectFilled(p(4, 16), p(28, 19), IM_COL32(0xe1, 0xb0, 0x4a, 255));
  draw->AddRect(p(4, 16), p(28, 19), edge, 0, 0, std::max(1.0f, k));
  draw->AddRectFilled(p(14, 15), p(18, 21), kBright);
  draw->AddRect(p(14, 15), p(18, 21), edge, 0, 0, std::max(1.0f, k));
}

bool pill(const Look& look, const char* id, ImVec2 min, ImVec2 max, std::string_view label, float size, ImU32 edge,
          ImU32 fill, ImU32 ink) {
  ImGui::SetCursorScreenPos(min);
  const bool pressed = ImGui::InvisibleButton(id, ImVec2(max.x - min.x, max.y - min.y));
  const bool hovered = ImGui::IsItemHovered() || ImGui::IsItemFocused();
  ImDrawList* draw = ImGui::GetWindowDrawList();
  const float round = (max.y - min.y) / 2;
  if (fill != 0) draw->AddRectFilled(min, max, fill, round);
  else if (hovered) draw->AddRectFilled(min, max, faded(edge, 0.18f), round);
  draw->AddRect(min, max, hovered ? kStrong : edge, round, 0, look.s(2));
  const ImVec2 t = text_size(look, size, label, true);
  text(draw, look, ImVec2((min.x + max.x - t.x) / 2, (min.y + max.y - t.y) / 2), size, ink, label, true);
  return pressed;
}

}  // namespace bd::app::seal
