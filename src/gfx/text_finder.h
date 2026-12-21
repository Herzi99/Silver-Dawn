// Finds the text in a picture of the game's text layer (Silver Dawn's HD
// text, docs/HD_TEXT.md): the letters of the game's font (assets/font.h),
// as the game drew them one after another at their advance, read back with
// where each run of them begins. A picture is given as `ink`: width by
// height, not 0 where the text's ink colour is.
//
// The picture is read in blocks of columns apart by kBlockGap cells' width
// of no ink or more. In each, each band of rows with ink is a line of text: the font's cell is tried
// at every height that covers the band, and at each, from the left, at each
// column where ink begins the glyph whose pixels are all ink and whose cell
// has no other ink in its columns (of those, the one with the most ink;
// glyphs that look the same are told apart by case, as the letter before).
// The height where the most ink is read wins. The game sets each letter
// kTracking pixels past the one before's advance; a gap of half a space's
// advance more than that is a space; a gap wider than a space and kRunSlack pixels
// (more than the game leaves between words: the columns of a menu) starts a
// new run.
#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "assets/font.h"

namespace bd::gfx {

struct TextRun {
  std::u32string text;
  int left = 0;      // The first letter's first column of ink.
  int right = 0;     // Past the last letter's last column of ink.
  int top = 0;       // The cell's top: the line's baseline is top + the font's baseline.
  // Its letters as found (spaces left out): where each glyph's cell begins
  // across, and which of the finder's shapes it is (TextFinder::mark()).
  struct Placed {
    int pen = 0;
    std::uint16_t shape = 0;
  };
  std::vector<Placed> glyphs;
};

class TextFinder {
 public:
  static constexpr int kTracking = 1;
  static constexpr int kRunSlack = 2;
  static constexpr int kBlockGap = 2;  // Cells' width.
  // A line read counts when this much of its ink is in letters found.
  static constexpr int kLeastShare = 85;  // In hundredths.

  explicit TextFinder(const assets::Font& font);

  std::vector<TextRun> find(const std::vector<std::uint8_t>& ink, int width, int height) const;
  // Sets `value` in `picture` (width by height) where the glyphs of `run`
  // have ink (as find() found it in a picture of the same size).
  void mark(const TextRun& run, std::vector<std::uint8_t>& picture, int width, int height, std::uint8_t value) const;

  int cell_width() const { return cell_width_; }
  int cell_height() const { return cell_height_; }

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
  // `columns`: the picture's columns as bits, row top + y at bit y; those
  // from `from` up to `to` read.
  Line read_line(const std::vector<std::uint32_t>& columns, int from, int to, int top) const;

  int cell_width_ = 0, cell_height_ = 0, space_ = 4;
  std::vector<Shape> shapes_;
  // The shapes by their first column of ink: where ink begins in a picture
  // only a glyph whose first column is that one (or that less a pixel, the
  // one other pixel let in) can begin.
  std::unordered_map<std::uint32_t, std::vector<std::uint16_t>> by_first_;
};

}  // namespace bd::gfx
