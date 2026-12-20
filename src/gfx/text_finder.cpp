#include "gfx/text_finder.h"

#include <algorithm>

namespace bd::gfx {

namespace {

bool lower(char32_t c) { return (c >= U'a' && c <= U'z') || (c >= 0xDF && c <= 0xFF && c != 0xF7); }
bool upper(char32_t c) { return (c >= U'A' && c <= U'Z') || (c >= 0xC0 && c <= 0xDE && c != 0xD7); }

}  // namespace

TextFinder::TextFinder(const assets::Font& font) : cell_width_(font.cell_width()), cell_height_(font.cell_height()) {
  if (const assets::Glyph* space = font.find(U' ')) space_ = std::max(1, space->advance);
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
    if (s.ink > 0) shapes_.push_back(std::move(s));
  }
}

TextFinder::Line TextFinder::read_line(const std::vector<std::uint8_t>& ink, int width, int height, int top,
                                       int band_top, int band_end) const {
  Line line;
  const auto at = [&](int x, int y) {
    return x >= 0 && y >= 0 && x < width && y < height && ink[static_cast<std::size_t>(y * width + x)] != 0;
  };
  const int from = std::max(top, band_top), to = std::min(top + cell_height_, band_end);
  TextRun run;
  bool in_run = false;
  int pen_end = 0;  // Where the letter before ends with its advance.
  char32_t before = 0;
  for (int x = 0; x < width;) {
    bool any = false;
    for (int y = from; y < to && !any; ++y) any = at(x, y);
    if (!any) {
      ++x;
      continue;
    }
    const Shape* best = nullptr;
    int best_pen = 0;
    for (const Shape& s : shapes_) {
      const int pen = x - s.first;
      bool fits = true;
      int extra = 0;
      for (int y = 0; y < cell_height_ && fits; ++y)
        for (int c = s.first; c <= s.last && fits; ++c) {
          const bool g = s.pixels[static_cast<std::size_t>(y * cell_width_ + c)] != 0;
          const bool p = at(pen + c, top + y);
          if (g && !p) fits = false;
          else if (!g && p && ++extra > 1) fits = false;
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
    for (int top = end - cell_height_; top <= y; ++top) {
      Line line = read_line(ink, width, height, top, y, end);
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
