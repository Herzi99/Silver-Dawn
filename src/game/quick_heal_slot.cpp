#include "game/quick_heal_slot.h"

#include <algorithm>
#include <cstdlib>

namespace bd::game {

// Silver Dawn's own picture (assets/quick_heal.png, its rows 1 to 18; the
// dark blue round it is left out, so that the game's own interior shows):
// a healing glow over a green leaf, under a star.
const std::array<const char*, QuickHealSlot::kIconHeight> QuickHealSlot::kIcon{
    ".........1.......2..",
    "........313.........",
    ".......11311........",
    "........313.........",
    ".......44144........",
    ".....4455655544.....",
    ".2..455557655554....",
    "...45566676666554...",
    "..4556677777666554..",
    ".889556777777765998.",
    "..8889966767666998..",
    "....8889999999888...",
    "....445888888854....",
    ".....4555676554.....",
    "......445555544...2.",
    "........44444.......",
    "...2................",
    "..............2.....",
};
const std::array<std::uint16_t, QuickHealSlot::kColours> QuickHealSlot::kIconColours{
    0x1F3F, 0x7B2F, 0x5BFF, 0x5546, 0x72AD, 0x3709, 0x5BD6, 0x7FDD, 0x6EF5};

std::uint16_t QuickHealSlot::grey(std::uint16_t colour) {
  const int r = colour & 31, g = (colour >> 5) & 31, b = (colour >> 10) & 31;
  // Its lightness, darkened by a third.
  const int l = (r * 77 + g * 150 + b * 29) / 256 * 2 / 3;
  return static_cast<std::uint16_t>(l | (l << 5) | (l << 10));
}

namespace {

std::uint16_t half(const GuestMemory& m, std::uint32_t address) {
  const std::uint32_t w = m.read32(address & ~3u);
  return static_cast<std::uint16_t>((address & 2) != 0 ? w >> 16 : w);
}

void set_half(GuestMemory& m, std::uint32_t address, std::uint16_t value) {
  const std::uint32_t w = m.read32(address & ~3u);
  m.write32(address & ~3u, (address & 2) != 0 ? (w & 0xFFFFu) | (std::uint32_t{value} << 16) : (w & 0xFFFF0000u) | value);
}

// Byte of the picture at x, y in a 256-colour sprite kFrameWidth wide.
std::uint32_t pixel_offset(int x, int y) {
  return static_cast<std::uint32_t>(((y / 8) * (QuickHealSlot::kFrameWidth / 8) + x / 8) * 64 + (y % 8) * 8 + x % 8);
}

}  // namespace

void QuickHealSlot::read_picture(const GuestMemory& video, std::uint32_t tiles, Picture& out) {
  for (int y = 0; y < kFrameHeight; ++y)
    for (int x = 0; x < kFrameWidth; x += 4) {
      const std::uint32_t w = video.read32(tiles + pixel_offset(x, y));
      for (int k = 0; k < 4; ++k) out[static_cast<std::size_t>(y * kFrameWidth + x + k)] = static_cast<std::uint8_t>(w >> (8 * k));
    }
}

void QuickHealSlot::write_picture(GuestMemory& video, std::uint32_t tiles, const Picture& picture) {
  for (int y = 0; y < kFrameHeight; ++y)
    for (int x = 0; x < kFrameWidth; x += 4) {
      std::uint32_t w = 0;
      for (int k = 0; k < 4; ++k) w |= std::uint32_t{picture[static_cast<std::size_t>(y * kFrameWidth + x + k)]} << (8 * k);
      video.write32(tiles + pixel_offset(x, y), w);
    }
}

bool QuickHealSlot::compose(const Picture& game, Picture& out, const IconPicture* icon,
                            const std::array<std::uint8_t, 256>* remap) {
  const auto at = [&](int x, int y) { return game[static_cast<std::size_t>(y * kFrameWidth + x)]; };
  // The square's top row and its outer column; the element's right edge.
  int top = -1;
  for (int y = 0; y < kFrameHeight && top < 0; ++y)
    if (at(kMiddle, y) != 0) top = y;
  if (top < 0 || top + kInteriorY + kIconHeight + 2 > kFrameHeight) return false;
  int right = -1;
  for (int y = top; y < kFrameHeight; ++y)
    for (int x = kFrameWidth - 1; x > right; --x)
      if (at(x, y) != 0) right = x;
  const int move = right - kDivider;
  if (move < 0 || move > kFrameWidth - kSquareWidth) return false;
  // What makes it the slot's frame: an outer column and a divider down the
  // square's sides, its interior in one colour, and the tab beyond.
  const int mid_y = top + kInteriorY + kIconHeight / 2;
  const std::uint8_t outer = at(0, mid_y), inside = at(kInteriorX, mid_y);
  if (outer == 0 || inside == 0 || at(kDivider, mid_y) == 0 || at(right, mid_y) == 0 || move == 0) return false;
  for (int y = top + kInteriorY; y < top + kInteriorY + kIconHeight; ++y)
    if (at(0, y) != outer || at(kInteriorX + 1, y) != inside || at(kDivider - kInteriorX - 1, y) != inside) return false;

  out.fill(0);
  for (int y = 0; y < kFrameHeight; ++y) {
    const bool shadow = y >= kShadowFrom && at(0, y) == 0;
    for (int x = 0; x < kSquareWidth; ++x) {
      const int from = x <= kMiddle || shadow ? x : kDivider - x;
      out[static_cast<std::size_t>(y * kFrameWidth + x + move)] = at(from, y);
    }
  }
  if (icon != nullptr) {
    // As the game places its icon sprite over the frame, moved with the
    // square, within the square's interior.
    for (int y = 0; y < 32; ++y)
      for (int x = 0; x < 32; ++x) {
        std::uint8_t v = (*icon)[static_cast<std::size_t>(y * 32 + x)];
        const int fx = kIconDx + x, row = kIconDy + y;  // In the frame sprite.
        if (v == 0 || fx < kInteriorX || fx > kDivider - kInteriorX || row < top + kInteriorY ||
            row >= top + kInteriorY + kIconHeight)
          continue;
        if (remap != nullptr) v = (*remap)[v];
        out[static_cast<std::size_t>(row * kFrameWidth + move + fx)] = v;
      }
    return true;
  }
  for (int y = 0; y < kIconHeight; ++y)
    for (int x = 0; x < kIconWidth; ++x) {
      const char c = kIcon[static_cast<std::size_t>(y)][x];
      if (c < '1' || c > '0' + kColours) continue;
      out[static_cast<std::size_t>((top + kInteriorY + y) * kFrameWidth + move + kInteriorX + x)] =
          static_cast<std::uint8_t>(kFirstColour + static_cast<unsigned>(c - '1'));
    }
  return true;
}

bool QuickHealSlot::find(const GuestMemory& video, Found& found) const {
  const std::uint32_t control = video.read32(kDisplayControl);
  // Sprites on, mapped one-dimensionally in steps of 32 bytes.
  if ((control & (1u << 12)) == 0 || (control & (1u << 4)) == 0 || ((control >> 20) & 3) != 0) return false;
  for (std::uint32_t i = 0; i < kSpriteCount; ++i) {
    const std::uint32_t w0 = video.read32(kSprites + 8 * i), w1 = video.read32(kSprites + 8 * i + 4);
    const std::uint32_t a0 = w0 & 0xFFFF, a1 = w0 >> 16, a2 = w1 & 0xFFFF;
    // 64 by 32, 256 colours, neither turned nor hidden.
    if ((a0 & 0x0300) != 0 || (a0 >> 14) != 1 || (a1 >> 14) != 3 || (a0 & 0x2000) == 0) continue;
    int x = static_cast<int>(a1 & 0x1FF), y = static_cast<int>(a0 & 0xFF);
    if (x >= 256) x -= 512;
    if (y >= 192) y -= 256;
    if (x < kLeastX || x > kMostX || y < kLeastY || y > kMostY) continue;
    found.frame = static_cast<int>(i);
    found.x = x;
    found.y = y;
    found.tiles = kSpriteTiles + (a2 & 0x3FF) * 32;
    found.icon = -1;
    // The icon's: 32 by 32 at its place (or hidden here before).
    for (std::uint32_t j = 0; j < kSpriteCount; ++j) {
      const std::uint32_t v0 = video.read32(kSprites + 8 * j);
      const std::uint32_t b0 = v0 & 0xFFFF, b1 = v0 >> 16;
      if (static_cast<int>(j) == icon_sprite_ && v0 == icon_hidden_) {
        found.icon = static_cast<int>(j);
        found.icon_tiles = kSpriteTiles + (video.read32(kSprites + 8 * j + 4) & 0x3FF) * 32;
        break;
      }
      if ((b0 & 0x0300) != 0 || (b0 >> 14) != 0 || (b1 >> 14) != 2) continue;
      int ix = static_cast<int>(b1 & 0x1FF), iy = static_cast<int>(b0 & 0xFF);
      if (ix >= 256) ix -= 512;
      if (iy >= 192) iy -= 256;
      if (std::abs(ix - (x + kIconDx)) <= kIconSlack && std::abs(iy - (y + kIconDy)) <= kIconSlack) {
        found.icon = static_cast<int>(j);
        found.icon_tiles = kSpriteTiles + (video.read32(kSprites + 8 * j + 4) & 0x3FF) * 32;
        break;
      }
    }
    return true;
  }
  return false;
}

bool QuickHealSlot::element(const GuestMemory& video, int& x0, int& y0, int& x1, int& y1) const {
  Found found;
  if (!find(video, found)) return false;
  x0 = std::max(0, found.x);
  y0 = std::max(0, found.y);
  x1 = std::min(256, found.x + kFrameWidth);
  y1 = std::min(192, found.y + kFrameHeight);
  return x0 < x1 && y0 < y1;
}

bool QuickHealSlot::palette_free(const GuestMemory& video) const {
  for (unsigned k = 0; k < kMostIconColours; ++k) {
    const std::uint16_t c = half(video, kSpritePalette + 2 * (kFirstColour + k));
    if (c != 0 && c != colours_[k]) return false;
  }
  return true;
}

void QuickHealSlot::put_back(GuestMemory& video) {
  if (written_at_ != 0) {
    Picture now{};
    read_picture(video, written_at_, now);
    if (now == written_) write_picture(video, written_at_, games_);
    written_at_ = 0;
  }
  if (icon_sprite_ >= 0 && video.read32(kSprites + 8 * static_cast<std::uint32_t>(icon_sprite_)) == icon_hidden_)
    video.write32(kSprites + 8 * static_cast<std::uint32_t>(icon_sprite_), icon_word_);
  icon_sprite_ = -1;
  if (icon_tiles_ != 0 && !icon_games_.empty()) {
    bool empty = true;
    for (std::uint32_t k = 0; k < kIconBytes && empty; k += 4) empty = video.read32(icon_tiles_ + k) == 0;
    if (empty)
      for (std::uint32_t k = 0; k < kIconBytes; k += 4) video.write32(icon_tiles_ + k, icon_games_[k / 4]);
  }
  icon_tiles_ = 0;
  icon_games_.clear();
  if (colours_written_ && palette_free(video))
    for (unsigned k = 0; k < kMostIconColours; ++k) set_half(video, kSpritePalette + 2 * (kFirstColour + k), 0);
  colours_written_ = false;
  colours_.fill(0);
  made_as_ = -1;
}

void QuickHealSlot::load_cure_icon(const IconPicture& icon, const std::array<std::uint16_t, 256>& colours) {
  if (have_cure_) return;
  cure_icon_ = icon;
  cure_colours_ = colours;
  for (const std::uint8_t v : icon)
    if (v != 0 && colours[v] == 0) return;  // A colour not known: not used.
  have_cure_ = cure_loaded_ = true;
  made_as_ = -1;
}

bool QuickHealSlot::cure_icon(const GuestMemory& video, IconPicture& icon, std::array<std::uint16_t, 256>& colours) const {
  if (!have_cure_ || cure_loaded_) return false;
  icon = cure_icon_;
  colours.fill(0);
  for (const std::uint8_t v : icon)
    if (v != 0) colours[v] = static_cast<std::uint16_t>(half(video, kSpritePalette + 2u * v) | 0x8000);
  return true;
}

bool QuickHealSlot::frame(GuestMemory& video, bool shown, bool usable, bool cure) {
  showing_ = false;
  if (!shown) {
    put_back(video);
    return false;
  }
  Found found;
  if (!find(video, found) || !palette_free(video)) return false;
  // The icon sprite: hidden, its tiles emptied (the game's kept when it
  // draws them anew); Cure's kept when R is Cure.
  if (found.icon >= 0) {
    const std::uint32_t address = kSprites + 8 * static_cast<std::uint32_t>(found.icon);
    const std::uint32_t w0 = video.read32(address);
    if (!(found.icon == icon_sprite_ && w0 == icon_hidden_)) {
      icon_sprite_ = found.icon;
      icon_word_ = w0;
      icon_hidden_ = w0 | 0x0200;  // Not drawn.
      video.write32(address, icon_hidden_);
    }
    std::vector<std::uint32_t> now_icon(kIconBytes / 4);
    bool empty = true;
    for (std::uint32_t k = 0; k < kIconBytes; k += 4) {
      now_icon[k / 4] = video.read32(found.icon_tiles + k);
      if (now_icon[k / 4] != 0) empty = false;
    }
    if (!empty || found.icon_tiles != icon_tiles_) {
      if (!empty || icon_games_.empty()) icon_games_ = now_icon;
      icon_tiles_ = found.icon_tiles;
      for (std::uint32_t k = 0; k < kIconBytes; k += 4) video.write32(found.icon_tiles + k, 0);
      if (!empty && cure) {
        // 32 by 32 in 256 colours: four tiles across, 64 bytes each.
        for (int y = 0; y < 32; ++y)
          for (int x = 0; x < 32; ++x) {
            const std::uint32_t at = static_cast<std::uint32_t>(((y / 8) * 4 + x / 8) * 64 + (y % 8) * 8 + x % 8);
            cure_icon_[static_cast<std::size_t>(y * 32 + x)] = static_cast<std::uint8_t>(now_icon[at / 4] >> (8 * (at % 4)));
          }
        have_cure_ = true;
        cure_loaded_ = false;
        made_as_ = -1;
      }
    }
  }
  // Cure's icon, greyed through grey copies of its colours; else Silver
  // Dawn's own.
  std::array<std::uint8_t, 256> remap{};
  std::array<std::uint16_t, kMostIconColours> colours{};
  unsigned used = 0;
  bool cure_icon = have_cure_;
  if (cure_icon && cure_loaded_)
    for (int v = 1; v < 256 && cure_icon; ++v)
      if (const std::uint16_t c = cure_colours_[static_cast<std::size_t>(v)];
          (c & 0x8000) != 0 && (half(video, kSpritePalette + 2 * static_cast<std::uint32_t>(v)) & 0x7FFF) != (c & 0x7FFF))
        cure_icon = false;
  if (cure_icon && !usable) {
    for (const std::uint8_t v : cure_icon_) {
      if (v == 0 || remap[v] != 0) continue;
      if (used == kMostIconColours) {
        cure_icon = false;
        break;
      }
      colours[used] = grey(half(video, kSpritePalette + 2 * v));
      remap[v] = static_cast<std::uint8_t>(kFirstColour + used++);
    }
  }
  if (!cure_icon) {
    used = kColours;
    for (unsigned k = 0; k < kColours; ++k) colours[k] = usable ? kIconColours[k] : grey(kIconColours[k]);
  }
  const int made_as = cure_icon ? (usable ? 1 : 2) : 0;  // Silver Dawn's greys by its colours alone.
  Picture now{};
  read_picture(video, found.tiles, now);
  if (!(found.tiles == written_at_ && now == written_) || made_as != made_as_) {
    const Picture& game = found.tiles == written_at_ && now == written_ ? games_ : now;
    Picture made{};
    if (!compose(game, made, cure_icon ? &cure_icon_ : nullptr, cure_icon && !usable ? &remap : nullptr)) return false;
    games_ = game;
    written_ = made;
    written_at_ = found.tiles;
    made_as_ = made_as;
    write_picture(video, found.tiles, made);
  }
  for (unsigned k = 0; k < kMostIconColours; ++k) {
    const std::uint16_t c = k < used ? colours[k] : 0;
    set_half(video, kSpritePalette + 2 * (kFirstColour + k), c);
    colours_[k] = c;
  }
  colours_written_ = true;
  showing_ = true;
  // The square, where it is now drawn on the touch screen.
  int least = kFrameWidth, most = -1;
  for (int y = 0; y < kFrameHeight; ++y)
    for (int x = 0; x < kFrameWidth; ++x)
      if (written_[static_cast<std::size_t>(y * kFrameWidth + x)] != 0) least = std::min(least, x), most = std::max(most, x);
  box_[0] = found.x + least;
  box_[1] = std::max(0, found.y);
  box_[2] = found.x + most + 1;
  box_[3] = found.y + kFrameHeight;
  return true;
}

}  // namespace bd::game
