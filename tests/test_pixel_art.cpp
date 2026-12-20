// Smooth pixel art (gfx/pixel_art_scale.h): what it keeps, what it
// smooths, and that it makes nothing new.
#include <algorithm>
#include <cstdint>
#include <string_view>
#include <vector>

#include "gfx/pixel_art_scale.h"
#include "test.h"

namespace {

namespace pa = bd::gfx::pixel_art;

constexpr std::uint32_t kBlack = 0xFF000000u, kWhite = 0xFFFFFFFFu, kBlue = 0xFFC04020u;

struct Picture {
  int w = 0, h = 0;
  std::vector<std::uint32_t> pixels;
  std::uint32_t at(int x, int y) const { return pixels[static_cast<std::size_t>(y * w + x)]; }
};

// From rows of text: '#' white, '.' blue, 'o' black.
Picture picture(const std::vector<const char*>& rows) {
  Picture p;
  p.h = static_cast<int>(rows.size());
  p.w = static_cast<int>(std::string_view(rows[0]).size());
  for (const char* row : rows)
    for (const char* c = row; *c != '\0'; ++c) p.pixels.push_back(*c == '#' ? kWhite : *c == 'o' ? kBlack : kBlue);
  return p;
}

Picture scaled(const Picture& p, int k) {
  return {p.w * k, p.h * k, pa::scaled(p.pixels.data(), p.w, p.h, k)};
}

Picture mirrored(const Picture& p, bool across) {
  Picture m = p;
  for (int y = 0; y < p.h; ++y)
    for (int x = 0; x < p.w; ++x)
      m.pixels[static_cast<std::size_t>(y * p.w + x)] = across ? p.at(p.w - 1 - x, y) : p.at(x, p.h - 1 - y);
  return m;
}

int part(std::uint32_t c, int shift) { return static_cast<int>(c >> shift & 0xFF); }

}  // namespace

TEST(pixel_art_keeps_flat_pictures_and_straight_edges_as_blocks) {
  // A filled box: its edges and corners stay as nearest neighbour has them.
  const Picture box = picture({"......", ".####.", ".####.", ".####.", "......"});
  for (const int k : {2, 3, 4}) {
    const Picture big = scaled(box, k);
    for (int y = 0; y < big.h; ++y)
      for (int x = 0; x < big.w; ++x) CHECK(big.at(x, y) == box.at(x / k, y / k));
  }
}

TEST(pixel_art_smooths_a_diagonal_into_a_line) {
  // A staircase at 45 degrees: the steps' corners are cut, and the cut is
  // mixed over one output pixel.
  const Picture stairs = picture({"#.....", "##....", "###...", "####..", "#####.", "######"});
  const Picture big = scaled(stairs, 4);
  // Inside the stair's step at (1, 0) (blue, below right of white), its
  // lower left corner towards (0, 1) takes white.
  CHECK(big.at(4, 3) != kBlue);
  // Its far corner stays blue, and the white's inner corners white.
  CHECK(big.at(7, 0) == kBlue);
  CHECK(big.at(0, 0) == kWhite);
  // Mixed pixels are between the two colours, on the line between them.
  bool mixed = false;
  for (int y = 0; y < big.h; ++y)
    for (int x = 0; x < big.w; ++x) {
      const std::uint32_t c = big.at(x, y);
      if (c != kWhite && c != kBlue) mixed = true;
    }
  CHECK(mixed);
}

TEST(pixel_art_makes_no_new_colours) {
  // Every part of every output pixel lies between the least and the most of
  // that part around its source pixel (each is a source pixel's colour or a
  // mix of neighbours').
  const Picture text = picture({"..........", ".##..#.#..", "#..#.#.#..", "####.##...", "#..#.#.#.o",
                                "#..#.#..#o", "........oo"});
  for (const int k : {2, 3, 4, 5}) {
    const Picture big = scaled(text, k);
    for (int y = 0; y < big.h; ++y)
      for (int x = 0; x < big.w; ++x)
        for (const int shift : {0, 8, 16, 24}) {
          int low = 255, high = 0;
          for (int j = -1; j <= 1; ++j)
            for (int i = -1; i <= 1; ++i) {
              const int v = part(text.at(std::clamp(x / k + i, 0, text.w - 1), std::clamp(y / k + j, 0, text.h - 1)), shift);
              low = std::min(low, v);
              high = std::max(high, v);
            }
          const int v = part(big.at(x, y), shift);
          CHECK(v >= low && v <= high);
        }
  }
}

TEST(pixel_art_keeps_a_mirrored_picture_mirrored) {
  // A picture the same each way across and down stays so.
  const Picture diamond = picture({".......", "...#...", "..###..", ".##o##.", "..###..", "...#...", "......."});
  CHECK(mirrored(diamond, true).pixels == diamond.pixels && mirrored(diamond, false).pixels == diamond.pixels);
  for (const int k : {2, 3, 4}) {
    const Picture big = scaled(diamond, k);
    CHECK(mirrored(big, true).pixels == big.pixels);
    CHECK(mirrored(big, false).pixels == big.pixels);
  }
  // And a picture mirrored gives the picture made from it mirrored.
  const Picture text = picture({".##..#.", "#..#.#.", "####.##", "#..#.#."});
  CHECK(scaled(mirrored(text, true), 3).pixels == mirrored(scaled(text, 3), true).pixels);
  CHECK(scaled(mirrored(text, false), 3).pixels == mirrored(scaled(text, 3), false).pixels);
}

TEST(pixel_art_keeps_text_edges_sharp) {
  // A letter's vertical stroke, one pixel wide: its long edges stay hard
  // (no mixed pixel beside them) at every scale.
  const Picture stroke = picture({".....", "..#..", "..#..", "..#..", "..#..", "....."});
  for (const int k : {2, 4}) {
    const Picture big = scaled(stroke, k);
    for (int y = 2 * k; y < 4 * k; ++y) {
      CHECK(big.at(2 * k - 1, y) == kBlue && big.at(2 * k, y) == kWhite);
      CHECK(big.at(3 * k - 1, y) == kWhite && big.at(3 * k, y) == kBlue);
    }
  }
  // Colours one step of the DS's five bits apart are different colours.
  CHECK(pa::difference(0xFF000000u, 0xFF080000u) >= pa::kSame);
  CHECK(pa::difference(kWhite, kWhite) == 0.0f);
}

TEST(pixel_art_marks_only_corners_with_an_edge) {
  const Picture stairs = picture({"#..", "##.", "###"});
  const std::vector<std::uint16_t> corners = pa::corners(stairs.pixels.data(), stairs.w, stairs.h);
  // (1, 0): blue with white left and below: an edge across its bottom left
  // corner (kCorners[1]); nothing at its others.
  const std::uint16_t c = corners[1];
  CHECK((c >> 4 & pa::kEdge45) != 0);
  CHECK((c & 0xF) == 0 && (c >> 8 & 0xF) == 0 && (c >> 12 & 0xF) == 0);
  // A pixel alike all round has none.
  const Picture flat = picture({"...", "...", "..."});
  for (const std::uint16_t e : pa::corners(flat.pixels.data(), 3, 3)) CHECK(e == 0);
}
