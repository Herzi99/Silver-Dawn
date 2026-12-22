#include "app/side_menu.h"

#include <algorithm>
#include <cstdio>

#include "assets/texture_picture.h"

namespace bd::app {
namespace {

// The faces of the playable characters, by their number in the game's
// records: Matthew, Karis, Tyrell, Rief, Amiti, Sveta, Eoleo and Himi (Karis
// is the second: seen in the game, where she joins first).
constexpr std::array<const char*, SideMenu::kCharacters> kFaces = {"mut", "caris", "terry", "crown",
                                                                     "harmn", "stera", "leoleo", "himi"};
// The same faces by the characters' names (only Matthew can be renamed), the
// surer way where the name is one of these.
constexpr std::array<const char*, SideMenu::kCharacters> kNames = {"Matthew", "Karis", "Tyrell", "Rief",
                                                                     "Amiti",   "Sveta", "Eoleo",  "Himi"};

int face_of(const ui::PartyMember& m) {
  if (m.who != m.face) return m.face;  // A mod's own member: the face of the one it is based on.
  for (std::size_t i = 1; i < kNames.size(); ++i)
    if (m.name == kNames[i]) return static_cast<int>(i);
  return m.who;
}
constexpr const char* kFont = "data/font/LC1212.dat";
// The speech window: a rounded box of parchment from (0, 4) to (46, 44)
// (beside it, the pointers to the speaker).
constexpr const char* kWindow = "data/window/window_n01";
constexpr int kWindowLeft = 0, kWindowTop = 4, kWindowRight = 46, kWindowBottom = 44, kWindowCorner = 10;
// The name plates: the first, blue-green, 64 by 8 at the top left.
constexpr const char* kPlates = "data/window/name_p";
constexpr int kPlateWidth = 64, kPlateHeight = 8, kPlateCap = 10;
// The menus' dark boxes with a golden frame (data/menu/menu_ui_a3i5: its
// pieces, then its palette): the first, 24 by 24 at the top left.
constexpr const char* kBoxes = "data/menu/menu_ui_a3i5.bin";
constexpr int kBoxSize = 24, kBoxCorner = 6;

std::uint32_t rgba(int r, int g, int b, int a = 255) {
  return static_cast<std::uint32_t>(r) | static_cast<std::uint32_t>(g) << 8 | static_cast<std::uint32_t>(b) << 16 |
         static_cast<std::uint32_t>(a) << 24;
}

// The colours of the game's windows and bars.
const std::uint32_t kInk = rgba(255, 255, 255), kInkOutline = rgba(24, 40, 56);
const std::uint32_t kText = rgba(64, 40, 24), kTextOutline = rgba(255, 246, 222);
const std::uint32_t kGold = rgba(248, 208, 96);

}  // namespace

struct SideMenu::Canvas {
  std::vector<std::uint8_t>& p;
  void put(int x, int y, std::uint32_t c) {
    if (x < 0 || y < 0 || x >= kWidth || y >= kHeight) return;
    const unsigned a = c >> 24;
    if (a == 0) return;
    std::uint8_t* d = &p[(static_cast<std::size_t>(y) * kWidth + static_cast<std::size_t>(x)) * 4];
    for (int k = 0; k < 3; ++k) {
      const unsigned s = (c >> (8 * k)) & 255;
      d[k] = static_cast<std::uint8_t>((s * a + d[k] * (255 - a)) / 255);
    }
    d[3] = static_cast<std::uint8_t>(std::max<unsigned>(d[3], a));
  }
  void fill(int x, int y, int w, int h, std::uint32_t c) {
    for (int j = 0; j < h; ++j)
      for (int i = 0; i < w; ++i) put(x + i, y + j, c);
  }
  // A part of `from` (sx, sy, sw, sh) drawn into (x, y, w, h), nearest.
  void blit(const assets::Picture& from, int sx, int sy, int sw, int sh, int x, int y, int w, int h) {
    if (sw <= 0 || sh <= 0 || w <= 0 || h <= 0) return;
    for (int j = 0; j < h; ++j)
      for (int i = 0; i < w; ++i) {
        const int fx = sx + i * sw / w, fy = sy + j * sh / h;
        const std::uint8_t* s = &from.rgba[(static_cast<std::size_t>(fy) * static_cast<std::size_t>(from.width) +
                                            static_cast<std::size_t>(fx)) * 4];
        put(x + i, y + j, rgba(s[0], s[1], s[2], s[3]));
      }
  }
};

bool SideMenu::load(const rom::Rom& rom, std::string& why) {
  loaded_ = false;
  for (std::size_t i = 0; i < kFaces.size(); ++i) {
    const std::string base = std::string("data/faces/") + kFaces[i] + "_0";
    auto face = assets::read_texture(rom, base + ".bin", base + "_pltt.bin", 64, assets::TextureFormat::Palette256);
    if (face) faces_[i] = std::move(face.value());
  }
  auto window = assets::read_texture(rom, std::string(kWindow) + ".bin", std::string(kWindow) + ".ntfp.bin", 64,
                                     assets::TextureFormat::Palette16);
  if (!window) {
    why = window.error().message;
    return false;
  }
  window_ = std::move(window.value());
  auto plates = assets::read_texture(rom, std::string(kPlates) + ".bin", std::string(kPlates) + ".ntfp.bin", 128,
                                     assets::TextureFormat::A3I5);
  if (!plates) {
    why = plates.error().message;
    return false;
  }
  plates_ = std::move(plates.value());
  auto boxes = assets::read_chunked_texture(rom, kBoxes, 64, assets::TextureFormat::A3I5);
  if (!boxes) {
    why = boxes.error().message;
    return false;
  }
  boxes_ = std::move(boxes.value());
  auto font = assets::read_font(rom, kFont);
  if (!font) {
    why = font.error().message;
    return false;
  }
  font_ = std::move(font.value());
  loaded_ = true;
  last_.clear();
  return true;
}

void SideMenu::draw_window(Canvas& c, int x, int y, int w, int h) const {
  // Nine parts: the corners as they are (twice their size), the edges and
  // the middle stretched.
  const int k = kWindowCorner, s = 2, K = k * s;
  const int l = kWindowLeft, t = kWindowTop, r = kWindowRight - k, b = kWindowBottom - k;
  const int mw = kWindowRight - kWindowLeft - 2 * k, mh = kWindowBottom - kWindowTop - 2 * k;
  c.blit(window_, l, t, k, k, x, y, K, K);
  c.blit(window_, l + k, t, mw, k, x + K, y, w - 2 * K, K);
  c.blit(window_, r, t, k, k, x + w - K, y, K, K);
  c.blit(window_, l, t + k, k, mh, x, y + K, K, h - 2 * K);
  c.blit(window_, l + k, t + k, mw, mh, x + K, y + K, w - 2 * K, h - 2 * K);
  c.blit(window_, r, t + k, k, mh, x + w - K, y + K, K, h - 2 * K);
  c.blit(window_, l, b, k, k, x, y + h - K, K, K);
  c.blit(window_, l + k, b, mw, k, x + K, y + h - K, w - 2 * K, K);
  c.blit(window_, r, b, k, k, x + w - K, y + h - K, K, K);
}

void SideMenu::draw_plate(Canvas& c, int x, int y, int w) const {
  // The ends as they are, three times as high; the middle stretched.
  const int s = 2, cap = kPlateCap * 2;
  c.blit(plates_, 0, 0, kPlateCap, kPlateHeight, x, y, cap, kPlateHeight * s);
  c.blit(plates_, kPlateCap, 0, kPlateWidth - 2 * kPlateCap, kPlateHeight, x + cap, y, w - 2 * cap, kPlateHeight * s);
  c.blit(plates_, kPlateWidth - kPlateCap, 0, kPlateCap, kPlateHeight, x + w - cap, y, cap, kPlateHeight * s);
}

void SideMenu::draw_box(Canvas& c, int x, int y, int w, int h) const {
  const int k = kBoxCorner, m = kBoxSize - 2 * k;
  c.blit(boxes_, 0, 0, k, k, x, y, k, k);
  c.blit(boxes_, k, 0, m, k, x + k, y, w - 2 * k, k);
  c.blit(boxes_, kBoxSize - k, 0, k, k, x + w - k, y, k, k);
  c.blit(boxes_, 0, k, k, m, x, y + k, k, h - 2 * k);
  c.blit(boxes_, k, k, m, m, x + k, y + k, w - 2 * k, h - 2 * k);
  c.blit(boxes_, kBoxSize - k, k, k, m, x + w - k, y + k, k, h - 2 * k);
  c.blit(boxes_, 0, kBoxSize - k, k, k, x, y + h - k, k, k);
  c.blit(boxes_, k, kBoxSize - k, m, k, x + k, y + h - k, w - 2 * k, k);
  c.blit(boxes_, kBoxSize - k, kBoxSize - k, k, k, x + w - k, y + h - k, k, k);
}

namespace {
// UTF-8 to characters, enough for names.
std::vector<char32_t> characters(const std::string& text) {
  std::vector<char32_t> out;
  for (std::size_t i = 0; i < text.size();) {
    const unsigned char b = static_cast<unsigned char>(text[i]);
    char32_t c = b;
    int more = 0;
    if (b >= 0xF0) c = b & 7, more = 3;
    else if (b >= 0xE0) c = b & 15, more = 2;
    else if (b >= 0xC0) c = b & 31, more = 1;
    ++i;
    for (; more > 0 && i < text.size(); --more, ++i) c = c << 6 | (static_cast<unsigned char>(text[i]) & 63);
    out.push_back(c);
  }
  return out;
}
}  // namespace

int SideMenu::text_width(const std::string& text) const {
  int w = 0;
  for (char32_t ch : characters(text))
    if (const assets::Glyph* g = font_->find(ch)) w += g->advance;
  return w;
}

void SideMenu::draw_text(Canvas& c, const std::string& text, int x, int y, std::uint32_t colour,
                         std::uint32_t outline) const {
  // As the game draws its text: each pixel of the font's a square of two,
  // a one-pixel outline round the shapes.
  const int s = 1, cw = font_->cell_width(), ch = font_->cell_height();
  const int most = std::max(1, font_->max_value());
  for (int pass = 0; pass < 2; ++pass) {
    int at = x;
    for (char32_t code : characters(text)) {
      const assets::Glyph* g = font_->find(code);
      if (g == nullptr) continue;
      for (int j = 0; j < ch; ++j)
        for (int i = 0; i < cw; ++i) {
          const int v = g->pixels[static_cast<std::size_t>(j * cw + i)];
          if (v == 0) continue;
          const int px = at + (g->left + i) * s, py = y + j * s;
          if (pass == 0) {
            c.fill(px - 1, py - 1, s + 2, s + 2, outline);
          } else {
            const unsigned a = static_cast<unsigned>(255 * v / most);
            c.fill(px, py, s, s, (colour & 0xFFFFFF) | a << 24);
          }
        }
      at += g->advance * s;
    }
  }
}

bool SideMenu::draw(const std::vector<ui::PartyMember>& party, int djinn, int djinn_most, int chests, int chests_most,
                    const std::string& chests_name, std::vector<std::uint8_t>& out) {
  // What is shown, to draw only on a change.
  std::string now = "djinn " + std::to_string(djinn) + " chests " + std::to_string(chests) + " " + chests_name + "|";
  for (const ui::PartyMember& m : party) {
    char line[96];
    std::snprintf(line, sizeof line, "%d %s %d %d %d %d %d|", m.who, m.name.c_str(), m.level, m.hp, m.max_hp, m.pp,
                  m.max_pp);
    now += line;
  }
  if (!loaded_) return false;
  if (now == last_ && out.size() == static_cast<std::size_t>(kWidth) * kHeight * 4) return false;
  last_ = now;
  out.assign(static_cast<std::size_t>(kWidth) * kHeight * 4, 0);
  Canvas c{out};
  draw_window(c, 0, 0, kWidth, kHeight);
  // Up to four, two by two.
  const int pad = 8, cell_w = (kWidth - 2 * pad) / 2, cell_h = (kDjinnY - 2 * pad) / 2;
  const std::size_t shown = std::min<std::size_t>(party.size(), 4);
  for (std::size_t n = 0; n < shown; ++n) {
    const ui::PartyMember& m = party[n];
    // Alone, in the middle of the top row.
    const int column = shown == 1 ? 0 : static_cast<int>(n % 2);
    const int x = pad + column * cell_w + (shown == 1 ? cell_w / 2 : 0), y = pad + static_cast<int>(n / 2) * cell_h;
    const int face = face_of(m);
    if (face >= 0 && face < kCharacters && faces_[static_cast<std::size_t>(face)])
      c.blit(*faces_[static_cast<std::size_t>(face)], 0, 0, 64, 64, x + (cell_w - 64) / 2, y, 64, 64);
    // The level at the face's top left, as the menus' small text.
    char level[16];
    std::snprintf(level, sizeof level, "Lv%d", m.level);
    draw_text(c, level, x + 3, y + 2, kText, kTextOutline);
    const int plate_y = y + 62, plate_w = cell_w - 4;
    draw_plate(c, x + 2, plate_y, plate_w);
    // The name in the middle of its plate, as the game shows a speaker's.
    const int name_w = text_width(m.name);
    draw_text(c, m.name, x + 2 + (plate_w - name_w) / 2, plate_y + 2, kInk, kInkOutline);
    // HP and PP as the game's menus show them: in one of its dark boxes,
    // the names in gold, the numbers in white.
    const int box_y = plate_y + 18, box_h = 28;
    draw_box(c, x + 2, box_y, plate_w, box_h);
    const auto line = [&](int at, const char* label, int value, int most) {
      draw_text(c, label, x + 9, at, kGold, kInkOutline);
      char numbers[24];
      std::snprintf(numbers, sizeof numbers, "%d/%d", value, most);
      draw_text(c, numbers, x + 2 + plate_w - 7 - text_width(numbers), at, kInk, kInkOutline);
    };
    line(box_y + 2, "HP", m.hp, m.max_hp);
    line(box_y + 14, "PP", m.pp, m.max_pp);
  }
  // The Djinn tracker: a plate as the names', its text a link to its page.
  if (djinn >= 0) {
    const int w = kWidth - 2 * pad;
    draw_plate(c, pad, kDjinnY, w);
    const std::string text = "Djinn  " + std::to_string(djinn) + "/" + std::to_string(djinn_most);
    draw_text(c, text, pad + (w - text_width(text)) / 2, kDjinnY + 2, kInk, kInkOutline);
  }
  if (chests >= 0) {
    const int w = kWidth - 2 * pad;
    draw_plate(c, pad, kTreasureY, w);
    const std::string text = chests_name + "  " + std::to_string(chests) + "/" + std::to_string(chests_most);
    draw_text(c, text, pad + (w - text_width(text)) / 2, kTreasureY + 2, kInk, kInkOutline);
  }
  return true;
}

}  // namespace bd::app
