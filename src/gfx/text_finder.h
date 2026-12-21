// Finds the text in a picture of the game's text layer (Silver Dawn's HD
// text, docs/HD_TEXT.md): the letters of the game's font (assets/font.h),
// as the game drew them one after another at their advance, read back with
// where each run of them begins. A picture is given as `ink`: width by
// height, not 0 where the text's ink colour is.
//
// Each band of lines with ink is a line of text: the font's cell is tried
// at every height that covers the band, and at each, from the left, at each
// column where ink begins the glyph whose pixels are all ink and whose cell
// has no other ink in its columns (of those, the one with the most ink;
// glyphs that look the same are told apart by case, as the letter before).
// The height where the most ink is read wins. A gap of a space's advance or
// more is a space; one of kRunGap spaces or more starts a new run.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "assets/font.h"

namespace bd::gfx {

struct TextRun {
  std::u32string text;
  int left = 0;      // The first letter's first column of ink.
  int right = 0;     // Past the last letter's last column of ink.
  int top = 0;       // The cell's top: the line's baseline is top + the font's baseline.
};

class TextFinder {
 public:
  static constexpr int kRunGap = 3;
  // A line read counts when this much of its ink is in letters found.
  static constexpr int kLeastShare = 85;  // In hundredths.

  explicit TextFinder(const assets::Font& font);

  std::vector<TextRun> find(const std::vector<std::uint8_t>& ink, int width, int height) const;

 private:
  struct Shape {
    char32_t code = 0;
    int first = 0, last = 0;  // Its columns with ink (in the cell).
    int advance = 0;
    int ink = 0;  // How many of its pixels are ink.
    std::vector<std::uint8_t> pixels;  // cell_width by cell_height, 0 or 1.
    std::vector<std::uint32_t> columns;  // Its columns as bits (row y at bit y), from `first` to `last`.
  };
  struct Line {
    std::vector<TextRun> runs;
    int read = 0;  // Ink pixels in letters found.
  };
  // `columns`: the picture's columns as bits, row top + y at bit y.
  Line read_line(const std::vector<std::uint32_t>& columns, int width, int top) const;

  int cell_width_ = 0, cell_height_ = 0, space_ = 4;
  std::vector<Shape> shapes_;
};

}  // namespace bd::gfx
