// Reads the text in a picture of one of the game's 2D layers (Silver Dawn's
// HD text, docs/HD_TEXT.md): the letters of the game's fonts as the game
// drew them, with the colour of their ink and of their outline or shadow,
// and which of the picture's pixels are the text's, so that just those can
// be left out of the screen and the rest of the layer (frames, bars, icons)
// stays as the game drew it.
//
// A picture is given as palette indexes, width by height (0 where the layer
// has no pixel). Each colour with ink enough (and not a fill) is looked at
// alone, the most used first: its underlines taken out (a row of
// kLeastUnderline or more with no ink just above or below, not as wide as a
// dash of a font: an em dash is such a row), then read by every font. The
// fonts have many letters alike, and a larger one can read most of a line
// of a smaller one, all but the letters it draws otherwise (kiaro1212 reads
// "Trotzdem geben?" of kiaro1010 as "T otz lem eben"): where the runs of two
// fonts share pixels, the one that reads the larger share of the ink in its
// place wins (then the one that reads more, then the larger font). What is
// taken is out, and the rest read again, up to kRounds times.
// What is read counts as text only if it has letters (kLeastLetters, at
// least half of it, not all of them strokes as I, l, i, 1) and no character the HD font cannot draw (the game's
// own pictures in its fonts, as its "HP" sign), or is a digit alone with an
// outline (a count): else it is left as it is.
//
// Around the letters of a run, the colour on most of the pixels next to
// them (not in their own ink) is their outline: all eight neighbours where
// it is on half of them or more (kLeastAround / 2 of those above or left
// of the letters too); else a shadow, at those right of and under them
// where it is on kLeastAround / 2 of them. It is not an outline but the ground
// they are drawn on where it goes on beyond (on kMostBeyond hundredths of
// the pixels two away or more): such a run is left as it is, as there would
// be nothing to show where its letters were.
#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "gfx/text_finder.h"

namespace bd::gfx {

struct ReadText {
  TextRun run;
  int font = 0;              // Which of the reader's fonts.
  std::uint16_t ink = 0;     // The palette index of its ink.
  std::uint16_t outline = 0; // That of its outline or shadow, 0 for none.
  std::uint8_t around = 0;   // Where it is drawn: a bit for each of TextReader::kAround.
};

struct ReadUnderline {
  int left = 0, right = 0, y = 0;
  std::uint16_t ink = 0;
  std::size_t text = 0;  // The text it is under (in ReadPicture::texts).
};

struct ReadPicture {
  std::vector<ReadText> texts;
  std::vector<ReadUnderline> underlines;  // Those under a run of their colour.
  // Width by height: where a pixel is a text's (its ink, its outline, its
  // underline), the number of that text in `texts` and 1; else 0. Those
  // are left out where the text is drawn anew.
  std::vector<std::uint16_t> text_pixels;
};

class TextReader {
 public:
  static constexpr int kLeastInk = 12;           // Pixels of a colour to look at it.
  static constexpr std::size_t kMostColours = 12;
  // A colour more of whose pixels than this (hundredths) are inside a patch
  // of it (three of their four neighbours the same) is a fill, not ink.
  static constexpr int kMostSolid = 40;
  static constexpr int kLeastUnderline = 10;
  static constexpr std::size_t kLeastLetters = 2;
  static constexpr int kLeastAround = 75;  // Hundredths.
  static constexpr int kMostBeyond = 50;   // Hundredths.
  // The eight neighbours, across and down.
  static constexpr std::array<std::array<int, 2>, 8> kAround{
      {{-1, -1}, {0, -1}, {1, -1}, {-1, 0}, {1, 0}, {-1, 1}, {0, 1}, {1, 1}}};

  // The fonts, tried in this order; they must outlive the reader.
  explicit TextReader(std::vector<const TextFinder*> fonts) : fonts_(std::move(fonts)) {}

  ReadPicture read(const std::vector<std::uint16_t>& picture, int width, int height) const;

  // Whether `text` counts as text (see above).
  static bool is_text(const std::u32string& text);

 private:
  // A run a font found: which font, where among those found, its glyphs'
  // pixels, and the pixels of ink in its cells' rows across it.
  struct Candidate {
    std::size_t font = 0, order = 0;
    TextRun run;
    std::vector<std::size_t> pixels;
    int ink = 0;
  };
  static constexpr int kRounds = 3;

  std::vector<const TextFinder*> fonts_;
};

}  // namespace bd::gfx
