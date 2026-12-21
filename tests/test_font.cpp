// Fonts in the DS's NFTR format (assets/font.h), from fonts made up here.
#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "assets/font.h"
#include "gfx/text_finder.h"
#include "gfx/text_reader.h"
#include "codecs.h"
#include "test.h"

namespace {

using bd_test::Bytes;

void put16(Bytes& b, std::size_t at, unsigned v) {
  b[at] = static_cast<std::uint8_t>(v);
  b[at + 1] = static_cast<std::uint8_t>(v >> 8);
}
void put32(Bytes& b, std::size_t at, std::uint32_t v) {
  put16(b, at, v & 0xFFFF);
  put16(b, at + 2, v >> 16);
}

// Appends a block: its tag, its size, then `body`. Returns where the body
// starts, which is where the other blocks point.
std::size_t block(Bytes& file, const char* tag, const Bytes& body) {
  const std::size_t at = file.size();
  file.insert(file.end(), tag, tag + 4);
  file.resize(file.size() + 4);
  put32(file, at + 4, static_cast<std::uint32_t>(8 + body.size()));
  file.insert(file.end(), body.begin(), body.end());
  return at + 8;
}

// A font of 3 by 2 cells at one bit a pixel: glyph 0 blank (the space),
// glyph 1 "A" (101 / 010). ' ' and 'A' by a run and a table, U+3042 by a
// list of pairs; '!' is in the table but has no glyph.
struct MadeUp {
  Bytes file;
  std::size_t first_map = 0;  // Where the first character map's body is.
};

MadeUp made_up_font(unsigned bits = 1) {
  MadeUp f;
  Bytes& file = f.file;
  file.resize(16);
  file[0] = 'R', file[1] = 'T', file[2] = 'F', file[3] = 'N';
  put16(file, 4, 0xFEFF);
  put16(file, 6, 0x0100);
  put16(file, 12, 16);  // Where the font information is.
  put16(file, 14, 6);
  Bytes info(20, 0);
  info[1] = 2;  // The line's height.
  info[7] = 1;  // UTF-16.
  const std::size_t info_at = block(file, "FNIF", info);

  const std::size_t cell_bytes = bits == 1 ? 1 : 2;
  Bytes glyphs(8, 0);
  glyphs[0] = 3;  // Cell width,
  glyphs[1] = 2;  // height,
  glyphs[2] = static_cast<std::uint8_t>(cell_bytes);
  glyphs[4] = 1;  // the baseline,
  glyphs[6] = static_cast<std::uint8_t>(bits);
  for (std::size_t i = 0; i < cell_bytes; ++i) glyphs.push_back(0);  // The space.
  if (bits == 1) {
    glyphs.push_back(0xA8);  // 101010, the first pixel in the highest bit.
  } else {
    glyphs.push_back(0xCC);  // 11 00 11 00 | 11 00: full, blank, full, blank, full, blank.
    glyphs.push_back(0xC0);
  }
  const std::size_t glyphs_at = block(file, "PLGC", glyphs);

  Bytes widths = {0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 3, 1, 2, 4};
  const std::size_t widths_at = block(file, "HDWC", widths);

  // A run: 'A' is glyph 1.
  Bytes run = {0x41, 0, 0x41, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0};
  f.first_map = block(file, "PAMC", run);
  // A table: ' ' is glyph 0, '!' none.
  Bytes table = {0x20, 0, 0x21, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xFF};
  const std::size_t table_at = block(file, "PAMC", table);
  // A list: U+3042 is glyph 1.
  Bytes list = {0, 0, 0xFF, 0xFF, 2, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0x42, 0x30, 1, 0};
  const std::size_t list_at = block(file, "PAMC", list);
  put32(file, f.first_map + 8, static_cast<std::uint32_t>(table_at));
  put32(file, table_at + 8, static_cast<std::uint32_t>(list_at));

  put32(file, info_at + 8, static_cast<std::uint32_t>(glyphs_at));
  put32(file, info_at + 12, static_cast<std::uint32_t>(widths_at));
  put32(file, info_at + 16, static_cast<std::uint32_t>(f.first_map));
  put32(file, 8, static_cast<std::uint32_t>(file.size()));
  return f;
}

// A glyph of a font made up here: its character, its bearing and advance,
// and its rows ('#' ink).
struct Drawn {
  char32_t code = 0;
  int left = 0, advance = 0;
  std::vector<std::string> rows;
};

// A font of `width` by `height` cells at one bit a pixel: glyph 0 the space
// (advance `space`), then `glyphs`, by a list of pairs.
Bytes drawn_font(int width, int height, int space, const std::vector<Drawn>& glyphs) {
  Bytes file(16, 0);
  file[0] = 'R', file[1] = 'T', file[2] = 'F', file[3] = 'N';
  put16(file, 4, 0xFEFF);
  put16(file, 6, 0x0100);
  put16(file, 12, 16);
  put16(file, 14, 6);
  Bytes info(20, 0);
  info[1] = static_cast<std::uint8_t>(height);
  info[7] = 1;  // UTF-16.
  const std::size_t info_at = block(file, "FNIF", info);
  const std::size_t cell_bytes = static_cast<std::size_t>((width * height + 7) / 8);
  Bytes cells(8, 0);
  cells[0] = static_cast<std::uint8_t>(width);
  cells[1] = static_cast<std::uint8_t>(height);
  cells[2] = static_cast<std::uint8_t>(cell_bytes);
  cells[4] = static_cast<std::uint8_t>(height - 1);
  cells[6] = 1;
  cells.resize(cells.size() + cell_bytes, 0);  // The space.
  for (const Drawn& g : glyphs) {
    Bytes cell(cell_bytes, 0);
    for (int y = 0; y < height && y < static_cast<int>(g.rows.size()); ++y)
      for (int x = 0; x < width && x < static_cast<int>(g.rows[static_cast<std::size_t>(y)].size()); ++x)
        if (g.rows[static_cast<std::size_t>(y)][static_cast<std::size_t>(x)] == '#') {
          const int bit = y * width + x;
          cell[static_cast<std::size_t>(bit / 8)] |= static_cast<std::uint8_t>(0x80 >> (bit % 8));
        }
    cells.insert(cells.end(), cell.begin(), cell.end());
  }
  const std::size_t cells_at = block(file, "PLGC", cells);
  Bytes widths(8, 0);
  put16(widths, 2, static_cast<unsigned>(glyphs.size()));
  widths.insert(widths.end(), {0, 0, static_cast<std::uint8_t>(space)});
  for (const Drawn& g : glyphs)
    widths.insert(widths.end(), {static_cast<std::uint8_t>(g.left), static_cast<std::uint8_t>(width),
                                 static_cast<std::uint8_t>(g.advance)});
  const std::size_t widths_at = block(file, "HDWC", widths);
  Bytes list = {0, 0, 0xFF, 0xFF, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0};
  put16(list, 12, static_cast<unsigned>(glyphs.size() + 1));
  const auto pair = [&](char32_t code, std::size_t glyph) {
    list.resize(list.size() + 4);
    put16(list, list.size() - 4, static_cast<unsigned>(code));
    put16(list, list.size() - 2, static_cast<unsigned>(glyph));
  };
  pair(U' ', 0);
  for (std::size_t i = 0; i < glyphs.size(); ++i) pair(glyphs[i].code, i + 1);
  const std::size_t map_at = block(file, "PAMC", list);
  put32(file, info_at + 8, static_cast<std::uint32_t>(cells_at));
  put32(file, info_at + 12, static_cast<std::uint32_t>(widths_at));
  put32(file, info_at + 16, static_cast<std::uint32_t>(map_at));
  put32(file, 8, static_cast<std::uint32_t>(file.size()));
  return file;
}

// `text` as the game draws it in `font`, from `pen` on row `top` of a
// picture `width` across: each glyph its bearing past the pen, the next
// one pixel (the tracking) past its advance; `value` where its ink is.
template <typename Pixel>
void draw_text(const bd::assets::Font& font, std::u32string_view text, int pen, int top, std::vector<Pixel>& picture,
               int width, Pixel value) {
  for (char32_t c : text) {
    const bd::assets::Glyph* g = font.find(c);
    if (g == nullptr) continue;
    for (int y = 0; y < font.cell_height(); ++y)
      for (int x = 0; x < font.cell_width(); ++x)
        if (g->pixels[static_cast<std::size_t>(y * font.cell_width() + x)] != 0)
          picture[static_cast<std::size_t>((top + y) * width + pen + g->left + x)] = value;
    pen += g->advance + bd::gfx::TextFinder::kTracking;
  }
}

// An outline of `value` round the pixels that are `ink`.
void outline(std::vector<std::uint16_t>& picture, int width, int height, std::uint16_t ink, std::uint16_t value) {
  const std::vector<std::uint16_t> was = picture;
  for (int y = 0; y < height; ++y)
    for (int x = 0; x < width; ++x) {
      if (was[static_cast<std::size_t>(y * width + x)] != 0) continue;
      for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx) {
          const int nx = x + dx, ny = y + dy;
          if (nx >= 0 && ny >= 0 && nx < width && ny < height && was[static_cast<std::size_t>(ny * width + nx)] == ink)
            picture[static_cast<std::size_t>(y * width + x)] = value;
        }
    }
}

}  // namespace

TEST(font_is_read_with_its_glyphs_widths_and_characters) {
  const MadeUp f = made_up_font();
  auto font = bd::assets::Font::parse(f.file);
  CHECK(font.ok());
  if (!font) return;
  const bd::assets::Font& v = font.value();
  CHECK(v.cell_width() == 3 && v.cell_height() == 2);
  CHECK(v.line_height() == 2 && v.baseline() == 1 && v.max_value() == 1);
  CHECK(v.glyph_count() == 2);
  const bd::assets::Glyph* a = v.find(U'A');
  CHECK(a != nullptr);
  if (a == nullptr) return;
  CHECK((a->pixels == std::vector<std::uint8_t>{1, 0, 1, 0, 1, 0}));
  CHECK(a->left == 1 && a->width == 2 && a->advance == 4);
  const bd::assets::Glyph* space = v.find(U' ');
  CHECK(space != nullptr && space->advance == 3 && space->width == 0);
  CHECK(v.find(U'!') == nullptr);  // In the table, without a glyph.
  CHECK(v.find(U'B') == nullptr);
  CHECK(v.find(U'あ') == a);
  CHECK((v.characters() == std::vector<char32_t>{U' ', U'A', U'あ'}));
}

TEST(font_with_two_bits_a_pixel_keeps_its_values) {
  auto font = bd::assets::Font::parse(made_up_font(2).file);
  CHECK(font.ok());
  if (!font) return;
  CHECK(font.value().max_value() == 3);
  const bd::assets::Glyph* a = font.value().find(U'A');
  CHECK(a != nullptr && (a->pixels == std::vector<std::uint8_t>{3, 0, 3, 0, 3, 0}));
}

TEST(font_is_read_compressed) {
  const MadeUp f = made_up_font();
  auto font = bd::assets::Font::parse(bd_test::lz40_compress(f.file));
  CHECK(font.ok());
  CHECK(font.ok() && font.value().find(U'A') != nullptr);
}

TEST(font_refuses_what_is_not_one) {
  const MadeUp f = made_up_font();
  // Not a font at all.
  CHECK(!bd::assets::Font::parse(Bytes(64, 0)).ok());
  CHECK(!bd::assets::Font::parse(Bytes{}).ok());
  // Cut short, at every length: never read past the end.
  for (std::size_t n = 0; n < f.file.size(); ++n) {
    const Bytes cut(f.file.begin(), f.file.begin() + static_cast<std::ptrdiff_t>(n));
    CHECK(!bd::assets::Font::parse(cut).ok());
  }
  // Character maps that lead back to themselves.
  Bytes loop = f.file;
  put32(loop, f.first_map + 8, static_cast<std::uint32_t>(f.first_map));
  auto looped = bd::assets::Font::parse(loop);
  CHECK(!looped.ok());
  // Another encoding than UTF-16.
  Bytes other = f.file;
  other[16 + 8 + 7] = 0;
  CHECK(!bd::assets::Font::parse(other).ok());
  // Bits a pixel the DS does not have.
  Bytes three = f.file;
  three[16 + 28 + 8 + 6] = 3;
  CHECK(!bd::assets::Font::parse(three).ok());
}

TEST(text_finder_reads_the_letters_back_with_spaces_and_runs) {
  // Text as the game draws it: each glyph at the pen, the pen on by its
  // advance (and a space's); found again, with where it begins.
  auto font = bd::assets::Font::parse(made_up_font().file);
  CHECK(font.ok());
  if (!font) return;
  const bd::assets::Font& f = font.value();
  const int width = 40, height = 6;
  std::vector<std::uint8_t> ink(static_cast<std::size_t>(width * height), 0);
  const auto stamp = [&](int pen, int top) {
    const bd::assets::Glyph* a = f.find(U'A');
    for (int y = 0; y < f.cell_height(); ++y)
      for (int x = 0; x < f.cell_width(); ++x)
        if (a->pixels[static_cast<std::size_t>(y * f.cell_width() + x)] != 0)
          ink[static_cast<std::size_t>((top + y) * width + pen + x)] = 1;
  };
  stamp(2, 1);
  stamp(6, 1);   // + the advance, 4.
  stamp(13, 1);  // + a space, 3.
  stamp(30, 1);  // Far on: a run of its own (but one letter: not taken).
  stamp(30, 4);
  stamp(34, 4);  // A second line.
  const bd::gfx::TextFinder finder(f);
  const auto runs = finder.find(ink, width, height);
  CHECK(runs.size() == 2);
  if (runs.size() != 2) return;
  CHECK(runs[0].text == U"AA A" && runs[0].left == 2 && runs[0].right == 16 && runs[0].top == 1);
  CHECK(runs[1].text == U"AA" && runs[1].left == 30 && runs[1].top == 4);
  // Ink that is no letter: nothing read.
  std::vector<std::uint8_t> blot(static_cast<std::size_t>(width * height), 1);
  CHECK(finder.find(blot, width, height).empty());
}

TEST(text_finder_marks_the_letters_it_found_and_reads_blocks_apart) {
  // Two lines at heights that overlap, far apart across (a number beside a
  // column of names): each read in its block; the glyphs found are marked
  // where their ink is.
  auto font = bd::assets::Font::parse(made_up_font().file);
  CHECK(font.ok());
  if (!font) return;
  const bd::assets::Font& f = font.value();
  const int width = 80, height = 10;
  std::vector<std::uint8_t> ink(static_cast<std::size_t>(width * height), 0);
  const bd::assets::Glyph* a = f.find(U'A');
  const auto stamp = [&](int pen, int top) {
    for (int y = 0; y < f.cell_height(); ++y)
      for (int x = 0; x < f.cell_width(); ++x)
        if (a->pixels[static_cast<std::size_t>(y * f.cell_width() + x)] != 0)
          ink[static_cast<std::size_t>((top + y) * width + pen + x)] = 1;
  };
  stamp(2, 1);
  stamp(6, 1);
  stamp(60, 3);
  stamp(64, 3);
  const bd::gfx::TextFinder finder(f);
  const auto runs = finder.find(ink, width, height);
  CHECK(runs.size() == 2);
  if (runs.size() != 2) return;
  CHECK(runs[0].text == U"AA" && runs[0].top == 1 && runs[0].glyphs.size() == 2 && runs[0].glyphs[1].pen == 6);
  CHECK(runs[1].text == U"AA" && runs[1].top == 3 && runs[1].left == 60);
  std::vector<std::uint8_t> marked(ink.size(), 0);
  for (const auto& r : runs) finder.mark(r, marked, width, height, 1);
  CHECK(marked == ink);
}

TEST(text_reader_finds_text_with_its_outline_or_shadow_and_leaves_a_ground_alone) {
  auto font = bd::assets::Font::parse(made_up_font().file);
  CHECK(font.ok());
  if (!font) return;
  const bd::assets::Font& f = font.value();
  const bd::gfx::TextFinder finder(f);
  const bd::gfx::TextReader reader({&finder});
  const int width = 40, height = 8;
  const bd::assets::Glyph* a = f.find(U'A');
  // Six A's of ink 5 at (2, 3), with colour `around` at the neighbours
  // `where` of their ink (the empty ones), or as a ground under all.
  const auto picture = [&](std::uint16_t around, std::vector<std::array<int, 2>> where, bool ground) {
    std::vector<std::uint16_t> p(static_cast<std::size_t>(width * height), ground ? around : 0);
    std::vector<std::array<int, 2>> ink;
    for (int i = 0; i < 6; ++i)
      for (int y = 0; y < f.cell_height(); ++y)
        for (int x = 0; x < f.cell_width(); ++x)
          if (a->pixels[static_cast<std::size_t>(y * f.cell_width() + x)] != 0) ink.push_back({2 + 4 * i + x, 3 + y});
    for (const auto& q : ink) p[static_cast<std::size_t>(q[1] * width + q[0])] = 5;
    for (const auto& q : ink)
      for (const auto& d : where) {
        const std::size_t at = static_cast<std::size_t>((q[1] + d[1]) * width + q[0] + d[0]);
        if (p[at] != 5) p[at] = around;
      }
    return p;
  };
  std::vector<std::array<int, 2>> all(bd::gfx::TextReader::kAround.begin(), bd::gfx::TextReader::kAround.end());
  // An outline all round: found, and all of its pixels the text's.
  auto outlined = picture(6, all, false);
  auto read = reader.read(outlined, width, height);
  CHECK(read.texts.size() == 1);
  if (read.texts.size() != 1) return;
  CHECK(read.texts[0].run.text == U"AAAAAA" && read.texts[0].ink == 5 && read.texts[0].outline == 6 &&
        read.texts[0].around == 0xFF);
  for (std::size_t i = 0; i < outlined.size(); ++i) CHECK((read.text_pixels[i] != 0) == (outlined[i] != 0));
  // A shadow, right of and under the letters.
  read = reader.read(picture(7, {{1, 1}}, false), width, height);
  CHECK(read.texts.size() == 1 && read.texts[0].outline == 7 && read.texts[0].around == 0x80);
  // On a ground of a colour: left as it is (nothing would show where the
  // letters were).
  read = reader.read(picture(6, {}, true), width, height);
  CHECK(read.texts.empty());
  for (std::uint16_t v : read.text_pixels) CHECK(v == 0);
  // The fonts' own pictures and runs without letters are not text.
  CHECK(!bd::gfx::TextReader::is_text(U"\uF30C\uF301"));
  CHECK(!bd::gfx::TextReader::is_text(U"--."));
  CHECK(!bd::gfx::TextReader::is_text(U"ll") && !bd::gfx::TextReader::is_text(U"Il1"));
  CHECK(bd::gfx::TextReader::is_text(U"78") && bd::gfx::TextReader::is_text(U"Mnz."));
}

TEST(text_reader_takes_the_font_that_reads_all_of_a_line) {
  // Two fonts with the letter n alike; the second has its own r, which
  // the first draws otherwise. A line of the second: the first, tried
  // first, reads its n's (most of the ink) but not its r's; the second
  // reads it all, and wins.
  const std::vector<std::string> n = {"", "", "###", "#.#", "#.#"};
  auto first = bd::assets::Font::parse(drawn_font(4, 5, 3, {{U'n', 0, 3, n}, {U'r', 0, 3, {"", "", "###", "#..", "##."}}}));
  auto second = bd::assets::Font::parse(drawn_font(4, 5, 3, {{U'n', 0, 3, n}, {U'r', 0, 2, {"", "", "##", "#.", "#."}}}));
  CHECK(first.ok() && second.ok());
  if (!first || !second) return;
  const int width = 80, height = 12;
  std::vector<std::uint16_t> picture(static_cast<std::size_t>(width * height), 0);
  draw_text<std::uint16_t>(second.value(), U"nnnnrnnnnn", 4, 3, picture, width, 5);
  outline(picture, width, height, 5, 6);
  const bd::gfx::TextFinder a(first.value()), b(second.value());
  const auto read = bd::gfx::TextReader({&a, &b}).read(picture, width, height);
  CHECK(read.texts.size() == 1);
  if (read.texts.size() != 1) return;
  CHECK(read.texts[0].font == 1 && read.texts[0].run.text == U"nnnnrnnnnn");
  CHECK(read.texts[0].outline == 6);
  // Where only the first can read the line, it still does.
  std::vector<std::uint16_t> own(static_cast<std::size_t>(width * height), 0);
  draw_text<std::uint16_t>(first.value(), U"nnrnn", 4, 3, own, width, 5);
  outline(own, width, height, 5, 6);
  const auto read_own = bd::gfx::TextReader({&a, &b}).read(own, width, height);
  CHECK(read_own.texts.size() == 1 && read_own.texts[0].font == 0 && read_own.texts[0].run.text == U"nnrnn");
}

TEST(text_finder_reads_a_dot_a_row_above_its_letter) {
  // An i (its dot a row of no ink over its stem) in a line with no taller
  // letter: one line, not the dot alone and the rest without the i.
  auto font = bd::assets::Font::parse(drawn_font(
      4, 6, 3,
      {{U'n', 0, 3, {"", "", "", "###", "#.#", "#.#"}},
       {U'i', 0, 1, {"", "#", "", "#", "#", "#"}},
       {U'\u00ED', 0, 1, {"#", "", "", "#", "#", "#"}},
       {U'\u00F3', 0, 3, {".#", "#", "", "###", "#.#", "###"}}}));
  CHECK(font.ok());
  if (!font) return;
  const int width = 60, height = 12;
  std::vector<std::uint8_t> ink(static_cast<std::size_t>(width * height), 0);
  draw_text<std::uint8_t>(font.value(), U"ninnin", 3, 2, ink, width, 1);
  const bd::gfx::TextFinder finder(font.value());
  const auto runs = finder.find(ink, width, height);
  CHECK(runs.size() == 1 && runs[0].text == U"ninnin" && runs[0].top == 2);
  // Accents of two heights, one two rows of no ink above its letter (í, ó).
  std::fill(ink.begin(), ink.end(), 0);
  draw_text<std::uint8_t>(font.value(), U"nn\u00EDn\u00F3n", 3, 2, ink, width, 1);
  const auto accented = finder.find(ink, width, height);
  CHECK(accented.size() == 1 && accented[0].text == U"nn\u00EDn\u00F3n" && accented[0].top == 2);
}

TEST(text_reader_reads_an_em_dash_not_as_an_underline) {
  // An em dash is a row of ink as long as an underline: read as the dash.
  auto font = bd::assets::Font::parse(drawn_font(
      12, 5, 3, {{U'n', 0, 3, {"", "", "###", "#.#", "#.#"}}, {U'\u2014', 0, 10, {"", "", "", "##########"}}}));
  CHECK(font.ok());
  if (!font) return;
  const bd::gfx::TextFinder finder(font.value());
  CHECK(finder.dashes() == std::vector<int>{10});
  const int width = 60, height = 10;
  std::vector<std::uint16_t> picture(static_cast<std::size_t>(width * height), 0);
  draw_text<std::uint16_t>(font.value(), U"nn\u2014nn", 4, 2, picture, width, 5);
  outline(picture, width, height, 5, 6);
  const auto read = bd::gfx::TextReader({&finder}).read(picture, width, height);
  CHECK(read.texts.size() == 1 && read.texts[0].run.text == U"nn\u2014nn" && read.underlines.empty());
}

TEST(text_finder_tells_glyphs_drawn_alike_apart) {
  // I and l alike but of other bearings: the one the gap before fits.
  // A soft hyphen and an en dash alike: the dash. An apostrophe and a
  // diaeresis of as much ink, the diaeresis taking in the t's crossbar:
  // the apostrophe, with no other ink in its columns.
  const std::vector<std::string> stroke = {"#", "#", "#", "#", "#"};
  auto font = bd::assets::Font::parse(drawn_font(
      5, 5, 3,
      {{U'n', 0, 3, {"", "", "###", "#.#", "#.#"}},
       {U'I', 1, 3, stroke},
       {U'l', 0, 1, stroke},
       {0xAD, 0, 3, {"", "", "###"}},
       {0x2013, 0, 3, {"", "", "###"}},
       {U'\'', 0, 1, {"#", "#"}},
       {0xA8, 0, 3, {"", "#.#"}},
       {U't', 0, 3, {".#", "###", ".#", ".#", ".#"}}}));
  CHECK(font.ok());
  if (!font) return;
  const bd::gfx::TextFinder finder(font.value());
  CHECK((finder.alike() == std::vector<std::u32string>{U"Il", U"\u00AD\u2013"} ||
         finder.alike() == std::vector<std::u32string>{U"\u00AD\u2013", U"Il"}));
  const int width = 80, height = 8;
  const auto read = [&](std::u32string_view text) {
    std::vector<std::uint8_t> ink(static_cast<std::size_t>(width * height), 0);
    draw_text<std::uint8_t>(font.value(), text, 3, 1, ink, width, 1);
    const auto runs = finder.find(ink, width, height);
    return runs.size() == 1 ? runs[0].text : U"?";
  };
  CHECK(read(U"nn I nn") == U"nn I nn");
  CHECK(read(U"nnlnn") == U"nnlnn");
  CHECK(read(U"nn\u2013nn") == U"nn\u2013nn");
  CHECK(read(U"nn\u00ADnn") == U"nn\u2013nn");  // Alike: the dash.
  CHECK(read(U"nn't") == U"nn't");
}
