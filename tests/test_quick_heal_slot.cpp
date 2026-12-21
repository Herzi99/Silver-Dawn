#include <unordered_map>

#include "game/quick_heal_slot.h"
#include "test.h"

using bd::game::QuickHealSlot;
using Picture = QuickHealSlot::Picture;

namespace {

class Memory : public bd::game::GuestMemory {
 public:
  std::uint32_t read32(std::uint32_t address) const override {
    const auto i = words.find(address);
    return i == words.end() ? 0 : i->second;
  }
  void write32(std::uint32_t address, std::uint32_t value) override {
    words[address] = value;
    ++writes;
  }
  std::unordered_map<std::uint32_t, std::uint32_t> words;
  int writes = 0;
};

constexpr std::uint8_t kDark = 1, kLine = 2, kInside = 3, kDivider = 4, kTab = 5, kLetter = 6;

std::uint8_t& at(Picture& p, int x, int y) { return p[static_cast<std::size_t>(y * QuickHealSlot::kFrameWidth + x)]; }
std::uint8_t at(const Picture& p, int x, int y) { return p[static_cast<std::size_t>(y * QuickHealSlot::kFrameWidth + x)]; }

// An R element as the game draws it, in made-up colours: the square (25
// wide, a dark outer column, a line, the interior), the divider, the tab
// with a letter on it to column 36, rounded at the top; two rows of shadow.
Picture r_element() {
  Picture p{};
  for (int x = 2; x <= 32; ++x) at(p, x, 8) = kDark;
  for (int x = 1; x <= 34; ++x) at(p, x, 9) = kLine;
  at(p, 1, 9) = kDark;
  for (int y = 10; y <= 29; ++y) {
    at(p, 0, y) = kDark;
    at(p, 1, y) = kLine;
    for (int x = 2; x <= 22; ++x) at(p, x, y) = kInside;
    at(p, 23, y) = kLine;
    at(p, 24, y) = kDivider;
    for (int x = 25; x <= 35; ++x) at(p, x, y) = kTab;
    at(p, 36, y) = kDark;
  }
  for (int y = 16; y <= 22; ++y) at(p, 29, y) = kLetter;
  for (int x = 1; x <= 36; ++x) at(p, x, 30) = kDark;
  for (int x = 2; x <= 36; ++x) at(p, x, 31) = kDark;
  return p;
}

}  // namespace

TEST(quick_heal_slot_draws_the_square_alone_at_the_right) {
  Picture out{};
  REQUIRE(QuickHealSlot::compose(r_element(), out));
  // Moved right by the tab's width: its right edge where the tab's was.
  constexpr int kMove = 12;
  for (int y = 0; y < QuickHealSlot::kFrameHeight; ++y) {
    for (int x = 0; x < kMove; ++x) CHECK(at(out, x, y) == 0);
    for (int x = kMove + QuickHealSlot::kSquareWidth; x < QuickHealSlot::kFrameWidth; ++x) CHECK(at(out, x, y) == 0);
  }
  // Its left side as the game's, its right side the mirror of it.
  for (int y = 8; y <= 29; ++y) {
    CHECK(at(out, kMove, y) == at(r_element(), 0, y));
    for (int x = 0; x <= QuickHealSlot::kMiddle; ++x)
      if (at(out, kMove + x, y) < QuickHealSlot::kFirstColour)
        CHECK(at(out, kMove + 24 - x, y) == at(out, kMove + x, y) || at(out, kMove + 24 - x, y) >= QuickHealSlot::kFirstColour);
  }
  CHECK(at(out, kMove + 24, 20) == kDark);  // An outer column, not the divider.
  CHECK(at(out, kMove + 23, 20) == kLine);
  // The shadow goes on to the right end.
  CHECK(at(out, kMove + 1, 30) == kDark);
  CHECK(at(out, kMove + 24, 30) == kDark);
  CHECK(at(out, kMove + 24, 31) == kDark);
  CHECK(at(out, kMove + 1, 31) == 0);
  // No tab and no letter; the icon in the interior, from kFirstColour.
  int icon = 0;
  for (const std::uint8_t v : out) {
    CHECK(v != kTab && v != kLetter && v != kDivider);
    if (v >= QuickHealSlot::kFirstColour) ++icon;
  }
  CHECK(icon > 100);
  CHECK(at(out, kMove + 2 + 9, 10) == QuickHealSlot::kFirstColour);  // The star's tip.
}

TEST(quick_heal_slot_knows_other_pictures_are_not_the_slot) {
  Picture out{};
  CHECK(!QuickHealSlot::compose(Picture{}, out));
  Picture p = r_element();
  for (int y = 10; y <= 29; ++y) at(p, 0, y) = 0;  // No outer column.
  CHECK(!QuickHealSlot::compose(p, out));
  p = r_element();
  at(p, 10, 20) = kLetter;  // Something in the interior (an icon of its own is a sprite of its own).
  CHECK(QuickHealSlot::compose(p, out));
  p = r_element();
  for (int y = 0; y < 32; ++y)
    for (int x = 25; x < 64; ++x) at(p, x, y) = 0;  // No tab: already the square alone.
  CHECK(!QuickHealSlot::compose(p, out));
}

TEST(quick_heal_slot_changes_the_sprites_and_puts_them_back) {
  Memory m;
  m.words[QuickHealSlot::kDisplayControl] = (1u << 12) | (1u << 4);
  // Sprite 3: the frame, 64 by 32 in 256 colours at (219, -8), tiles 144;
  // sprite 1: the Psynergy's icon, 32 by 32 at (216, -4).
  const std::uint32_t frame_a0 = (1u << 14) | (1u << 13) | (256 - 8), frame_a1 = (3u << 14) | 219;
  const std::uint32_t icon_a0 = (1u << 13) | (256 - 4), icon_a1 = (2u << 14) | 216;
  m.words[QuickHealSlot::kSprites + 8 * 3] = frame_a0 | (frame_a1 << 16);
  m.words[QuickHealSlot::kSprites + 8 * 3 + 4] = 144;
  m.words[QuickHealSlot::kSprites + 8 * 1] = icon_a0 | (icon_a1 << 16);
  m.words[QuickHealSlot::kSprites + 8 * 1 + 4] = 48;
  for (std::uint32_t i = 0; i < 128; ++i)
    if (i != 1 && i != 3) m.words[QuickHealSlot::kSprites + 8 * i] = 0x0200;  // Hidden.
  const std::uint32_t tiles = QuickHealSlot::kSpriteTiles + 144 * 32;
  QuickHealSlot::write_picture(m, tiles, r_element());
  // The Psynergy's icon (Whirlwind, say): something in its tiles.
  const std::uint32_t icon_tiles = QuickHealSlot::kSpriteTiles + 48 * 32;
  for (std::uint32_t k = 0; k < 1024; k += 4) m.words[icon_tiles + k] = 0x11223344u + k;
  const auto icon_empty = [&] {
    for (std::uint32_t k = 0; k < 1024; k += 4)
      if (m.read32(icon_tiles + k) != 0) return false;
    return true;
  };

  QuickHealSlot slot;
  CHECK(slot.frame(m, true, true));
  CHECK(slot.showing());
  CHECK(slot.x0() == 219 + 12);
  CHECK(slot.x1() == 219 + 37);
  // The game's whole R element, where the game takes a touch as R (also
  // left of the square as moved): from its sprite, as far as it is on the
  // screen.
  int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
  REQUIRE(slot.element(m, x0, y0, x1, y1));
  CHECK(x0 == 219);
  CHECK(y0 == 0);
  CHECK(x1 == 256);
  CHECK(y1 == 24);
  Picture now{};
  QuickHealSlot::read_picture(m, tiles, now);
  Picture made{};
  QuickHealSlot::compose(r_element(), made);
  CHECK(now == made);
  CHECK((m.read32(QuickHealSlot::kSprites + 8) & 0x0200) != 0);  // The Psynergy's icon hidden,
  CHECK(icon_empty());                                              // and its tiles empty.
  const std::uint32_t colour = m.read32(QuickHealSlot::kSpritePalette + 2 * QuickHealSlot::kFirstColour);
  CHECK((colour & 0xFFFF) == QuickHealSlot::kIconColours[0]);

  // The next frame: known as its own, not drawn again.
  m.writes = 0;
  CHECK(slot.frame(m, true, false));
  CHECK(m.writes < 20);  // The colours only (now grey).
  CHECK((m.read32(QuickHealSlot::kSpritePalette + 2 * QuickHealSlot::kFirstColour) & 0xFFFF) ==
        QuickHealSlot::grey(QuickHealSlot::kIconColours[0]));

  // The game draws the sprite anew (its OAM each frame): hidden again; its
  // tiles too (R given another Psynergy): emptied again.
  m.words[QuickHealSlot::kSprites + 8 * 1] = icon_a0 | (icon_a1 << 16);
  for (std::uint32_t k = 0; k < 1024; k += 4) m.words[icon_tiles + k] = 0x55667788u + k;
  CHECK(slot.frame(m, true, true));
  CHECK((m.read32(QuickHealSlot::kSprites + 8) & 0x0200) != 0);
  CHECK(icon_empty());

  // Switched off: the game's own again.
  CHECK(!slot.frame(m, false, true));
  CHECK(!slot.showing());
  QuickHealSlot::read_picture(m, tiles, now);
  CHECK(now == r_element());
  CHECK(m.read32(QuickHealSlot::kSprites + 8) == (icon_a0 | (icon_a1 << 16)));
  CHECK(m.read32(icon_tiles + 8) == 0x55667788u + 8);  // The newest Psynergy's icon back.
  CHECK(m.read32(QuickHealSlot::kSpritePalette + 2 * QuickHealSlot::kFirstColour) == 0);

  // The palette's entries taken by the game: the slot is left as it is.
  m.words[QuickHealSlot::kSpritePalette + 2 * QuickHealSlot::kFirstColour] = 0x1234;
  CHECK(!slot.frame(m, true, true));
  QuickHealSlot::read_picture(m, tiles, now);
  CHECK(now == r_element());
}

TEST(quick_heal_slot_shows_cures_icon_as_the_game_draws_it) {
  // Cure's icon: a square of entry 0x40 in the icon sprite's pixels, where
  // the game puts its icons over the interior.
  QuickHealSlot::IconPicture icon{};
  for (int y = 8; y < 20; ++y)
    for (int x = 10; x < 20; ++x) icon[static_cast<std::size_t>(y * 32 + x)] = 0x40;
  icon[0] = 0x41;  // Outside the interior: left out.
  Picture out{};
  REQUIRE(QuickHealSlot::compose(r_element(), out, &icon));
  constexpr int kMove = 12;
  CHECK(at(out, 10 - 3 + kMove, 8 + 4) == 0x40);
  CHECK(at(out, 19 - 3 + kMove, 19 + 4) == 0x40);
  for (const std::uint8_t v : out) CHECK(v != 0x41 && v < QuickHealSlot::kFirstColour);
  // Greyed: through the map given.
  std::array<std::uint8_t, 256> remap{};
  remap[0x40] = QuickHealSlot::kFirstColour;
  REQUIRE(QuickHealSlot::compose(r_element(), out, &icon, &remap));
  CHECK(at(out, 10 - 3 + kMove, 8 + 4) == QuickHealSlot::kFirstColour);
}

TEST(quick_heal_slot_keeps_cures_icon_and_greys_it) {
  Memory m;
  m.words[QuickHealSlot::kDisplayControl] = (1u << 12) | (1u << 4);
  const std::uint32_t frame_a0 = (1u << 14) | (1u << 13) | (256 - 8), frame_a1 = (3u << 14) | 219;
  const std::uint32_t icon_a0 = (1u << 13) | (256 - 4), icon_a1 = (2u << 14) | 216;
  m.words[QuickHealSlot::kSprites + 8 * 3] = frame_a0 | (frame_a1 << 16);
  m.words[QuickHealSlot::kSprites + 8 * 3 + 4] = 144;
  m.words[QuickHealSlot::kSprites + 8 * 1] = icon_a0 | (icon_a1 << 16);
  m.words[QuickHealSlot::kSprites + 8 * 1 + 4] = 48;
  for (std::uint32_t i = 0; i < 128; ++i)
    if (i != 1 && i != 3) m.words[QuickHealSlot::kSprites + 8 * i] = 0x0200;
  const std::uint32_t tiles = QuickHealSlot::kSpriteTiles + 144 * 32, icon_tiles = QuickHealSlot::kSpriteTiles + 48 * 32;
  QuickHealSlot::write_picture(m, tiles, r_element());
  // Entry 0x40 (a colour of the game's palette) in the icon's tile 5
  // (second row, second column: pixels 8 to 15 both ways).
  for (std::uint32_t k = 0; k < 64; k += 4) m.words[icon_tiles + 5 * 64 + k] = 0x40404040u;
  m.words[QuickHealSlot::kSpritePalette + 0x80] = 0x7C1F;  // Entry 0x40.

  QuickHealSlot slot;
  CHECK(slot.frame(m, true, true, true));
  CHECK(slot.has_cure_icon());
  Picture now{};
  QuickHealSlot::read_picture(m, tiles, now);
  CHECK(at(now, 8 - 3 + 12, 8 + 4) == 0x40);  // Cure's own entry.
  // Greyed: a grey copy of its colour in the slot's entries.
  CHECK(slot.frame(m, true, false, true));
  QuickHealSlot::read_picture(m, tiles, now);
  CHECK(at(now, 8 - 3 + 12, 8 + 4) == QuickHealSlot::kFirstColour);
  CHECK((m.read32(QuickHealSlot::kSpritePalette + 2 * QuickHealSlot::kFirstColour) & 0xFFFF) == QuickHealSlot::grey(0x7C1F));
  // Kept for the next start, with its colours; loaded, used while the
  // palette is the same.
  QuickHealSlot::IconPicture icon{};
  std::array<std::uint16_t, 256> colours{};
  REQUIRE(slot.cure_icon(m, icon, colours));
  CHECK(colours[0x40] == (0x7C1F | 0x8000));
  QuickHealSlot next;
  next.load_cure_icon(icon, colours);
  CHECK(next.has_cure_icon());
  QuickHealSlot::write_picture(m, tiles, r_element());
  for (unsigned k = 0; k < QuickHealSlot::kMostIconColours; k += 2)
    m.words[QuickHealSlot::kSpritePalette + 2 * (QuickHealSlot::kFirstColour + k)] = 0;  // A new start.
  CHECK(next.frame(m, true, true, false));
  QuickHealSlot::read_picture(m, tiles, now);
  CHECK(at(now, 8 - 3 + 12, 8 + 4) == 0x40);
}
