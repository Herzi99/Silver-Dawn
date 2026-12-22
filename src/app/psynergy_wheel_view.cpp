#include "app/psynergy_wheel_view.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "core/i18n.h"
#include "core/log.h"
#include "rom/rom.h"

namespace bd::app {

namespace {

constexpr int kIconSize = 24;
constexpr const char* kIconFolder = "data/icon/energy_icon/";
constexpr const char* kPalette = "data/stdpalet.bin";

// The elements' colours (light, dark), by the game's numbers: Venus,
// Mercury, Mars, Jupiter, none.
constexpr std::array<ImU32, 5> kLight{IM_COL32(232, 172, 60, 255), IM_COL32(80, 168, 236, 255),
                                      IM_COL32(232, 88, 60, 255), IM_COL32(172, 120, 228, 255),
                                      IM_COL32(200, 200, 200, 255)};
constexpr std::array<ImU32, 5> kDark{IM_COL32(122, 79, 18, 255), IM_COL32(20, 69, 122, 255),
                                     IM_COL32(122, 29, 16, 255), IM_COL32(74, 37, 128, 255),
                                     IM_COL32(80, 80, 80, 255)};
constexpr std::array<const char*, 5> kElementNames{"Venus", "Mercury", "Mars", "Jupiter", ""};
constexpr ImU32 kGold = IM_COL32(222, 178, 72, 255), kGoldLight = IM_COL32(255, 226, 140, 255);
constexpr ImU32 kTile = IM_COL32(30, 30, 92, 240), kTileLit = IM_COL32(52, 52, 140, 250);
constexpr ImU32 kParchment = IM_COL32(246, 228, 178, 250), kInk = IM_COL32(52, 30, 12, 255);
constexpr ImU32 kGrey = IM_COL32(110, 110, 110, 255);

std::size_t element_index(int element) { return element >= 0 && element < 5 ? static_cast<std::size_t>(element) : 4; }

// Text with a dark outline, as the game's own.
void outlined(ImDrawList* d, ImFont* font, float size, ImVec2 at, ImU32 colour, const std::string& text) {
  const float o = std::max(1.0f, size / 14.0f);
  for (const ImVec2 off : {ImVec2(-o, 0), ImVec2(o, 0), ImVec2(0, -o), ImVec2(0, o)})
    d->AddText(font, size, ImVec2(at.x + off.x, at.y + off.y), IM_COL32(16, 12, 30, 230), text.c_str());
  d->AddText(font, size, at, colour, text.c_str());
}

}  // namespace

PsynergyWheelView::~PsynergyWheelView() { release(); }

void PsynergyWheelView::release() {
  for (auto& [file, t] : textures_)
    if (t != nullptr) SDL_DestroyTexture(t);
  textures_.clear();
}

void PsynergyWheelView::load(const rom::Rom& rom) {
  icons_.clear();
  release();
  const rom::NamedFile* palette = rom.fs().find(kPalette);
  if (palette == nullptr) {
    log::warning("game", std::string("the Psynergy wheel has no icons: no ") + kPalette);
    return;
  }
  auto colours = rom.file(palette->file_id);
  if (!colours) return;
  const std::string folder = kIconFolder;
  for (const rom::NamedFile& f : rom.fs().named_files()) {
    if (f.path.compare(0, folder.size(), folder) != 0) continue;
    auto file = rom.file(f.file_id);
    if (!file) continue;
    auto picture = assets::decode_paletted_picture(file.value(), colours.value(), kIconSize, kIconSize, true);
    if (picture) icons_.emplace(f.file_id, std::move(picture.value()));
  }
  log::info("game", "the Psynergy wheel has " + std::to_string(icons_.size()) + " icons of the game's");
}

SDL_Texture* PsynergyWheelView::texture(SDL_Renderer* renderer, int file) {
  if (const auto t = textures_.find(file); t != textures_.end()) return t->second;
  SDL_Texture* made = nullptr;
  if (const auto icon = icons_.find(file); icon != icons_.end()) {
    made = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, kIconSize, kIconSize);
    if (made != nullptr) {
      SDL_SetTextureBlendMode(made, SDL_BLENDMODE_BLEND);
      SDL_SetTextureScaleMode(made, SDL_SCALEMODE_NEAREST);  // The icons' pixels, sharp.
      SDL_UpdateTexture(made, nullptr, icon->second.rgba.data(), kIconSize * 4);
    }
  }
  textures_.emplace(file, made);
  return made;
}

void PsynergyWheelView::open(ImVec2 centre) {
  open_ = true;
  centre_ = centre;
  grown_.snap(0.0f);
  grown_.go(1.0f, ui::motion::fade(ui::motion::kMenuOpen));
  drawn_at_ = 0.0;
  turns_ = 0;
  chosen_ = 0;
  picked_ = -1;
  by_wheel_ = false;
  last_mouse_ = centre;
}

void PsynergyWheelView::draw(SDL_Renderer* renderer, ImFont* font, const std::vector<game::WheelPsynergy>& list,
                             const std::vector<std::string>& spell_names, const std::array<std::string, 8>& members,
                             ImVec2 mouse, float window_height) {
  chosen_ = 0;
  if (!open_) return;
  ImDrawList* d = ImGui::GetForegroundDrawList();
  const menu::Ghost::Mark start = menu::Ghost::mark(d);
  mark_ = start;
  drawn_centre_ = centre_;
  draw_wheel(renderer, font, list, spell_names, members, mouse, window_height);
  // Kept as it is now, to shrink away when let go of; then grown as far as
  // it is, the dimming faded in with it.
  ghost_.capture(d, mark_, drawn_centre_);
  const double now = ImGui::GetTime();
  grown_.step(drawn_at_ == 0.0 ? 0.0f : static_cast<float>(std::min(now - drawn_at_, 0.1)));
  drawn_at_ = now;
  const float t = grown_.value();
  menu::transform(d, start, drawn_centre_, 1.0f, t);
  menu::transform(d, mark_, drawn_centre_, ui::motion::reduced() ? 1.0f : ui::motion::mix(0.82f, 1.0f, t), 1.0f);
}

void PsynergyWheelView::draw_closing() {
  if (!ghost_.active()) return;
  ghost_.draw(ImGui::GetForegroundDrawList(), ImGui::GetIO().DeltaTime);
}

void PsynergyWheelView::draw_wheel(SDL_Renderer* renderer, ImFont* font, const std::vector<game::WheelPsynergy>& list,
                                   const std::vector<std::string>& spell_names, const std::array<std::string, 8>& members,
                                   ImVec2 mouse, float window_height) {
  chosen_ = 0;
  if (!open_) return;
  ImDrawList* d = ImGui::GetForegroundDrawList();
  const ImGuiViewport* view = ImGui::GetMainViewport();
  // Sizes with the window: as drawn for a window 768 high.
  const float u = std::max(0.6f, window_height / 768.0f);
  const float tile = 64 * u, inner = 74 * u, outer = 176 * u, dead = 26 * u;
  // Kept inside the window.
  const float reach = outer + tile;
  ImVec2 c = centre_;
  c.x = std::clamp(c.x, view->Pos.x + reach, std::max(view->Pos.x + reach, view->Pos.x + view->Size.x - reach));
  c.y = std::clamp(c.y, view->Pos.y + reach, std::max(view->Pos.y + reach, view->Pos.y + view->Size.y - reach - 60 * u));
  d->AddRectFilled(view->Pos, ImVec2(view->Pos.x + view->Size.x, view->Pos.y + view->Size.y), IM_COL32(11, 15, 36, 150));
  // The wheel itself from here on: it grows and shrinks around its centre.
  mark_ = menu::Ghost::mark(d);
  drawn_centre_ = c;

  // The elements the party has, in the list's order.
  std::vector<int> elements;
  for (const game::WheelPsynergy& p : list)
    if (std::find(elements.begin(), elements.end(), p.element) == elements.end()) elements.push_back(p.element);
  if (elements.empty()) {
    const std::string none = i18n::tr("No Psynergy to use here");
    const ImVec2 t = font->CalcTextSizeA(20 * u, 1e9f, 0, none.c_str());
    outlined(d, font, 20 * u, ImVec2(c.x - t.x / 2, c.y - t.y / 2), IM_COL32_WHITE, none);
    return;
  }
  const int n = static_cast<int>(elements.size());
  const float pi = std::numbers::pi_v<float>;
  // The inner ring: element k at the top and on round, clockwise.
  const auto element_angle = [&](int k) { return -pi / 2 + 2 * pi * static_cast<float>(k) / static_cast<float>(n); };
  const float dx = mouse.x - c.x, dy = mouse.y - c.y, dist = std::sqrt(dx * dx + dy * dy);
  const float angle = std::atan2(dy, dx);
  const auto apart = [&](float a, float b) {
    float x = std::fmod(a - b, 2 * pi);
    if (x > pi) x -= 2 * pi;
    if (x < -pi) x += 2 * pi;
    return x;
  };
  if (element_ < 0 || element_ >= n) element_ = 0;
  // The mouse wheel steps through all the Psynergy, element after element,
  // until the mouse is moved again.
  if (std::abs(mouse.x - last_mouse_.x) + std::abs(mouse.y - last_mouse_.y) > 4) {
    by_wheel_ = false;
    last_mouse_ = mouse;
  }
  if (turns_ != 0) {
    std::vector<std::pair<int, int>> order;  // (element index, tile) of every Psynergy, in the wheel's order.
    for (int k = 0; k < n; ++k) {
      int i = 0;
      for (const game::WheelPsynergy& p : list)
        if (p.element == elements[static_cast<std::size_t>(k)]) order.emplace_back(k, i++);
    }
    int at = 0;
    for (std::size_t j = 0; j < order.size(); ++j)
      if (order[j] == std::make_pair(element_, std::max(0, picked_))) at = static_cast<int>(j);
    if (by_wheel_ || picked_ >= 0) at += turns_;
    else at = turns_ > 0 ? 0 : static_cast<int>(order.size()) - 1;
    const int size = static_cast<int>(order.size());
    at = ((at % size) + size) % size;
    element_ = order[static_cast<std::size_t>(at)].first;
    picked_ = order[static_cast<std::size_t>(at)].second;
    by_wheel_ = true;
    last_mouse_ = mouse;
    turns_ = 0;
  }
  // The direction picks the element, until the mouse is out at the tiles:
  // there the element stays and the tiles are chosen.
  const bool out_at_tiles = dist > (inner + outer) / 2;
  const auto by_direction = [&] {
    int best = 0;
    for (int k = 1; k < n; ++k)
      if (std::abs(apart(angle, element_angle(k))) < std::abs(apart(angle, element_angle(best)))) best = k;
    return best;
  };
  if (dist > dead && !out_at_tiles && !by_wheel_) element_ = by_direction();
  const float step = tile * 1.25f / outer;
  std::vector<const game::WheelPsynergy*> spells;
  int count = 0, hover = -1;
  float base = 0;
  const auto tile_angle = [&](int i) { return base + step * (static_cast<float>(i) - static_cast<float>(count - 1) / 2); };
  // The outer ring: the tiles along an arc centred on the element's
  // direction, a tile and a quarter apart. Out there, past the tiles of the
  // element shown, the direction picks the element again (a quick move
  // straight out).
  for (int pass = 0; pass < 2; ++pass) {
    spells.clear();
    for (const game::WheelPsynergy& p : list)
      if (p.element == elements[static_cast<std::size_t>(element_)]) spells.push_back(&p);
    count = static_cast<int>(spells.size());
    base = element_angle(element_);
    hover = -1;
    if (by_wheel_) {
      hover = std::clamp(picked_, 0, count - 1);
      break;
    }
    if (out_at_tiles) {
      float best = 1e9f;
      for (int i = 0; i < count; ++i)
        if (const float a = std::abs(apart(angle, tile_angle(i))); a < best && a < step * 0.9f) {
          best = a;
          hover = i;
        }
    }
    if (!out_at_tiles || hover >= 0 || pass == 1 || by_direction() == element_) break;
    element_ = by_direction();
  }
  if (!by_wheel_) picked_ = hover;
  const int shown = elements[static_cast<std::size_t>(element_)];
  // The gold bar, a little past the first and the last tile.
  {
    const float from = tile_angle(0) - step * 0.6f, to = tile_angle(count - 1) + step * 0.6f;
    d->PathClear();
    d->PathArcTo(c, outer, from, to, 32);
    d->PathStroke(IM_COL32(60, 36, 8, 220), 0, 7 * u);
    d->PathArcTo(c, outer, from, to, 32);
    d->PathStroke(kGold, 0, 3.5f * u);
  }
  // The element gems.
  for (int k = 0; k < n; ++k) {
    const std::size_t e = element_index(elements[static_cast<std::size_t>(k)]);
    const float a = element_angle(k);
    const ImVec2 at(c.x + std::cos(a) * inner, c.y + std::sin(a) * inner);
    const bool on = k == element_;
    const float r = (on ? 17.0f : 12.0f) * u;
    if (on) d->AddCircleFilled(at, r * 1.6f, (kLight[e] & 0x00FFFFFF) | 0x50000000, 32);
    d->AddCircleFilled(at, r, kDark[e], 32);
    d->AddCircleFilled(ImVec2(at.x - r * 0.12f, at.y - r * 0.12f), r * 0.78f, kLight[e], 32);
    d->AddCircleFilled(ImVec2(at.x - r * 0.35f, at.y - r * 0.38f), r * 0.22f, IM_COL32(255, 255, 255, 170), 16);
    d->AddCircle(at, r, on ? kGoldLight : kGold, 32, (on ? 2.5f : 1.5f) * u);
  }
  // The tiles.
  for (int i = 0; i < count; ++i) {
    const game::WheelPsynergy& p = *spells[static_cast<std::size_t>(i)];
    const float a = tile_angle(i);
    const bool on = i == hover;
    const float half = tile * (on ? 0.58f : 0.5f);
    const ImVec2 mid(c.x + std::cos(a) * outer, c.y + std::sin(a) * outer);
    const ImVec2 lo(mid.x - half, mid.y - half), hi(mid.x + half, mid.y + half);
    d->AddRectFilled(ImVec2(lo.x + 2 * u, lo.y + 3 * u), ImVec2(hi.x + 2 * u, hi.y + 3 * u), IM_COL32(0, 0, 0, 110));
    d->AddRectFilled(lo, hi, p.usable ? (on ? kTileLit : kTile) : IM_COL32(48, 48, 56, 235));
    d->AddRect(lo, hi, p.usable ? (on ? kGoldLight : kGold) : kGrey, 0, 0, (on ? 3.0f : 2.0f) * u);
    if (SDL_Texture* t = p.icon >= 0 ? texture(renderer, p.icon) : nullptr) {
      const float m = half * 0.82f;
      const ImTextureRef tex(static_cast<ImTextureID>(reinterpret_cast<std::intptr_t>(t)));
      d->AddImage(tex, ImVec2(mid.x - m, mid.y - m), ImVec2(mid.x + m, mid.y + m), ImVec2(0, 0), ImVec2(1, 1),
                  p.usable ? IM_COL32_WHITE : IM_COL32(150, 150, 150, 150));
    }
    const std::string cost = std::to_string(p.pp);
    const float fs = 15 * u;
    const ImVec2 ts = font->CalcTextSizeA(fs, 1e9f, 0, cost.c_str());
    outlined(d, font, fs, ImVec2(hi.x - ts.x - 2 * u, hi.y - ts.y), p.usable ? IM_COL32_WHITE : IM_COL32(170, 170, 170, 255),
             cost);
  }
  // The name plate under the wheel: the Psynergy (or the element) and who casts it.
  {
    std::string title, who;
    bool grey = false;
    if (hover >= 0) {
      const game::WheelPsynergy& p = *spells[static_cast<std::size_t>(hover)];
      title = p.id < spell_names.size() && !spell_names[p.id].empty() ? spell_names[p.id] : "#" + std::to_string(p.id);
      title += "  \xC2\xB7  " + std::to_string(p.pp) + " PP";
      if (p.caster >= 0 && p.caster < 8)
        who = members[static_cast<std::size_t>(p.caster)] + "   " + std::to_string(p.caster_pp) + "/" +
              std::to_string(p.caster_max_pp) + " PP";
      grey = !p.usable;
      if (p.usable) chosen_ = p.id;
    } else {
      title = i18n::tr(kElementNames[element_index(shown)]);
    }
    const float fs = 22 * u;
    const ImVec2 ts = font->CalcTextSizeA(fs, 1e9f, 0, title.c_str());
    const float w = std::max(ts.x + 34 * u, 170 * u), h = ts.y + 12 * u;
    const ImVec2 at(c.x - w / 2, c.y + outer + tile * 0.75f);
    d->AddRectFilled(ImVec2(at.x + 2 * u, at.y + 3 * u), ImVec2(at.x + w + 2 * u, at.y + h + 3 * u), IM_COL32(0, 0, 0, 120), 4 * u);
    d->AddRectFilled(at, ImVec2(at.x + w, at.y + h), kParchment, 4 * u);
    d->AddRect(at, ImVec2(at.x + w, at.y + h), kGold, 4 * u, 0, 3 * u);
    for (const float x : {at.x + 6 * u, at.x + w - 6 * u})
      d->AddNgonFilled(ImVec2(x, at.y + h / 2), 4 * u, kLight[element_index(shown)], 4);
    d->AddText(font, fs, ImVec2(c.x - ts.x / 2, at.y + 6 * u), grey ? IM_COL32(120, 110, 100, 255) : kInk, title.c_str());
    if (!who.empty()) {
      const float ws = 18 * u;
      const ImVec2 wt = font->CalcTextSizeA(ws, 1e9f, 0, who.c_str());
      outlined(d, font, ws, ImVec2(c.x - wt.x / 2, at.y + h + 6 * u), grey ? IM_COL32(180, 180, 180, 255) : IM_COL32(243, 230, 200, 255),
               who);
    }
    if (hover >= 0 && grey) {
      const std::string why = i18n::tr("Cannot be cast now");
      const float ws = 15 * u;
      const ImVec2 wt = font->CalcTextSizeA(ws, 1e9f, 0, why.c_str());
      outlined(d, font, ws, ImVec2(c.x - wt.x / 2, at.y + h + 28 * u), IM_COL32(200, 200, 200, 255), why);
    }
  }
}

}  // namespace bd::app
