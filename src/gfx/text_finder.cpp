#include "gfx/text_finder.h"

#include <algorithm>
#include <bit>

namespace bd::gfx {

namespace {

bool lower(char32_t c) { return (c >= U'a' && c <= U'z') || (c >= 0xDF && c <= 0xFF && c != 0xF7); }
bool upper(char32_t c) { return (c >= U'A' && c <= U'Z') || (c >= 0xC0 && c <= 0xDE && c != 0xD7); }

}  // namespace

TextFinder::TextFinder(const assets::Font& font) : cell_width_(font.cell_width()), cell_height_(font.cell_height()) {
  if (const assets::Glyph* space = font.find(U' ')) space_ = std::max(1, space->advance);
  if (cell_height_ > 32) return;  // A column is read as 32 bits.
  for (char32_t code : font.characters()) {
    const assets::Glyph* g = font.find(code);
    if (g == nullptr || code <= U' ') continue;
    Shape s;
    s.code = code;
    s.advance = g->advance;
    s.pixels.resize(static_cast<std::size_t>(cell_width_ * cell_height_));
    s.first = cell_width_;
    s.last = -1;
    for (int y = 0; y < cell_height_; ++y)
      for (int x = 0; x < cell_width_; ++x) {
        const std::size_t i = static_cast<std::size_t>(y * cell_width_ + x);
        if (i < g->pixels.size() && g->pixels[i] != 0) {
          s.pixels[i] = 1;
          ++s.ink;
          s.first = std::min(s.first, x);
          s.last = std::max(s.last, x);
        }
      }
    if (s.ink == 0) continue;
    for (int x = s.first; x <= s.last; ++x) {
      std::uint32_t bits = 0;
      for (int y = 0; y < cell_height_; ++y)
        if (s.pixels[static_cast<std::size_t>(y * cell_width_ + x)] != 0) bits |= 1u << y;
      s.columns.push_back(bits);
    }
    shapes_.push_back(std::move(s));
  }
}

TextFinder::Line TextFinder::read_line(const std::vector<std::uint32_t>& columns, int width, int top) const {
  Line line;
  const auto column = [&](int x) { return x >= 0 && x < width ? columns[static_cast<std::size_t>(x)] : 0u; };
  TextRun run;
  bool in_run = false;
  int pen_end = 0;  // Where the letter before ends with its advance.
  char32_t before = 0;
  for (int x = 0; x < width;) {
    if (column(x) == 0) {
      ++x;
      continue;
    }
    const Shape* best = nullptr;
    int best_pen = 0;
    for (const Shape& s : shapes_) {
      const int pen = x - s.first;
      // All its pixels are ink, and at most one other pixel of ink in its columns.
      int extra = 0;
      bool fits = true;
      for (std::size_t c = 0; c < s.columns.size() && fits; ++c) {
        const std::uint32_t p = column(pen + s.first + static_cast<int>(c)), g = s.columns[c];
        if ((g & ~p) != 0) fits = false;
        else if ((extra += std::popcount(p & ~g)) > 1) fits = false;
      }
      if (!fits) continue;
      const auto better = [&] {
        if (best == nullptr || s.ink != best->ink) return best == nullptr || s.ink > best->ink;
        if (s.last - s.first != best->last - best->first) return s.last - s.first > best->last - best->first;
        // Alike: the case of the letter before (lower after lower, else upper).
        return lower(before) ? lower(s.code) && !lower(best->code) : upper(s.code) && !upper(best->code);
      };
      if (better()) {
        best = &s;
        best_pen = pen;
      }
    }
    if (best == nullptr) {
      ++x;
      continue;
    }
    const int gap = best_pen - pen_end;
    if (in_run && gap >= kRunGap * space_) {
      line.runs.push_back(run);
      in_run = false;
    }
    if (!in_run) {
      run = TextRun{};
      run.left = best_pen + best->first;
      run.top = top;
      in_run = true;
    } else if (gap * 2 >= space_) {
      run.text += U' ';
    }
    run.text += best->code;
    run.right = best_pen + best->last + 1;
    line.read += best->ink;
    pen_end = best_pen + best->advance;
    before = best->code;
    x = best_pen + best->last + 1;
  }
  if (in_run) line.runs.push_back(run);
  return line;
}

std::vector<TextRun> TextFinder::find(const std::vector<std::uint8_t>& ink, int width, int height) const {
  std::vector<TextRun> out;
  if (width <= 0 || height <= 0 || ink.size() < static_cast<std::size_t>(width * height) || shapes_.empty()) return out;
  std::vector<int> row(static_cast<std::size_t>(height), 0);
  for (int y = 0; y < height; ++y)
    for (int x = 0; x < width; ++x) row[static_cast<std::size_t>(y)] += ink[static_cast<std::size_t>(y * width + x)] != 0;
  for (int y = 0; y < height;) {
    if (row[static_cast<std::size_t>(y)] == 0) {
      ++y;
      continue;
    }
    int end = y;
    while (end < height && row[static_cast<std::size_t>(end)] != 0 && end - y < cell_height_) ++end;
    int total = 0;
    for (int k = y; k < end; ++k) total += row[static_cast<std::size_t>(k)];
    Line best;
    std::vector<std::uint32_t> columns(static_cast<std::size_t>(width));
    for (int top = end - cell_height_; top <= y; ++top) {
      // The band's columns as bits, the rows of a cell from `top` (rows
      // outside the band, above or below, count as no ink).
      for (int x = 0; x < width; ++x) {
        std::uint32_t bits = 0;
        for (int r = 0; r < cell_height_; ++r) {
          const int yy = top + r;
          if (yy >= y && yy < end && ink[static_cast<std::size_t>(yy * width + x)] != 0) bits |= 1u << r;
        }
        columns[static_cast<std::size_t>(x)] = bits;
      }
      Line line = read_line(columns, width, top);
      if (line.read > best.read) best = std::move(line);
    }
    if (best.read * 100 >= kLeastShare * total)
      for (TextRun& r : best.runs)
        if (r.text.size() >= 2) out.push_back(std::move(r));
    y = end;
  }
  return out;
}

}  // namespace bd::gfx
