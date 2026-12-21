// Finds the text in a picture of the game's text layer (Silver Dawn's HD
// text, docs/HD_TEXT.md): the letters of the game's font (assets/font.h),
// as the game drew them one after another at their advance, read back with
// where each run of them begins. A picture is given as `ink`: width by
// height, not 0 where the text's ink colour is.
//
// The picture is read in blocks of columns apart by kBlockGap cells' width
// of no ink or more. In each, each band of rows with ink is a line of text
// (with a dot or an accent a row or two of no ink above it: an i's, an í's,
// where no letter of the line is taller); the font's cell is tried at every height that
// covers the band, and at each, from the left, at each column where ink
// begins the glyph whose pixels are all ink and whose cell has no other ink
// in its columns (of those, the one with the most ink, then the one with no
// other ink in its columns; glyphs that look the
// same are told apart by the gap before them, by case, as the letter before,
// and a soft hyphen is
// taken for the dash it looks like). The height where the most ink is read
// wins. The game draws each glyph its bearing (left) past the pen, and sets
// the next kTracking pixels past the one before's advance; a gap of half a
// space's advance more than that is a space; a gap wider than a space and
// kRunSlack pixels (more than the game leaves between words: the columns of
// a menu) starts a new run.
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
  // Rows of the dots and accents over letters (of several heights: í, ó),
  // and rows of no ink between them and the letters.
  static constexpr int kMostAbove = 3;
  static constexpr int kMostBetween = 2;
  // A line read counts when this much of its ink is in letters found.
  static constexpr int kLeastShare = 85;  // In hundredths.

  explicit TextFinder(const assets::Font& font);

  std::vector<TextRun> find(const std::vector<std::uint8_t>& ink, int width, int height) const;
  // Sets `value` in `picture` (width by height) where the glyphs of `run`
  // have ink (as find() found it in a picture of the same size).
  void mark(const TextRun& run, std::vector<std::uint8_t>& picture, int width, int height, std::uint8_t value) const;

  // How wide each of the font's dashes is (a glyph of one row of ink: -,
  // –, —, _), in pixels.
  const std::vector<int>& dashes() const { return dashes_; }

  // The characters the font draws alike (of the same pixels: I and l, the
  // quotes, x and ×), a group each; find() reads one of each group.
  const std::vector<std::u32string>& alike() const { return alike_; }

  int cell_width() const { return cell_width_; }
  int cell_height() const { return cell_height_; }

 private:
  struct Shape {
    char32_t code = 0;
    int first = 0, last = 0;  // Its columns with ink (in the cell).
    int left = 0;  // Its bearing: the game draws its cell so far past the pen.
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

  static constexpr char32_t kSoftHyphen = 0xAD;

  int cell_width_ = 0, cell_height_ = 0, space_ = 4;
  std::vector<int> dashes_;
  std::vector<std::u32string> alike_;
  std::vector<std::vector<std::uint16_t>> twins_;  // Of each shape, the others drawn alike.
  std::vector<Shape> shapes_;
  // The shapes by their first column of ink: where ink begins in a picture
  // only a glyph whose first column is that one (or that less a pixel, the
  // one other pixel let in) can begin.
  std::unordered_map<std::uint32_t, std::vector<std::uint16_t>> by_first_;
};

}  // namespace bd::gfx
