#include "gfx/text_reader.h"

#include <algorithm>
#include <map>
#include <string_view>

namespace bd::gfx {

bool TextReader::is_text(const std::u32string& text) {
  std::size_t letters = 0;
  // Strokes alone (a frame's lines, "ll") are no text.
  bool more_than_strokes = false;
  for (char32_t c : text) {
    if (std::u32string_view(U"Iil1j!|.,:;'-\u00A6 ").find(c) == std::u32string_view::npos) more_than_strokes = true;
    // The fonts' own pictures (private use): the HD font has none of them.
    if (c >= 0xE000 && c <= 0xF8FF) return false;
    letters += (c >= U'0' && c <= U'9') || (c >= U'A' && c <= U'Z') || (c >= U'a' && c <= U'z') ||
               (c >= 0xC0 && c != 0xD7 && c != 0xF7 && c < 0x2000);
  }
  return more_than_strokes && letters >= kLeastLetters && letters * 2 >= text.size();
}

ReadPicture TextReader::read(const std::vector<std::uint16_t>& picture, int width, int height) const {
  ReadPicture out;
  const std::size_t size = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
  if (width <= 0 || height <= 0 || picture.size() < size) return out;
  out.text_pixels.assign(size, 0);
  const auto at = [&](int x, int y) { return static_cast<std::size_t>(y * width + x); };
  const auto inside = [&](int x, int y) { return x >= 0 && y >= 0 && x < width && y < height; };

  // Of each colour, how many pixels, and how many of them are inside a
  // patch of it (three of their four neighbours the same): a letter's
  // strokes are a pixel wide, a fill's are not.
  std::map<std::uint16_t, int> count, solid;
  for (int y = 0; y < height; ++y)
    for (int x = 0; x < width; ++x) {
      const std::uint16_t v = picture[at(x, y)];
      if (v == 0) continue;
      ++count[v];
      const int same = (x > 0 && picture[at(x - 1, y)] == v) + (x + 1 < width && picture[at(x + 1, y)] == v) +
                       (y > 0 && picture[at(x, y - 1)] == v) + (y + 1 < height && picture[at(x, y + 1)] == v);
      if (same >= 3) ++solid[v];
    }
  std::vector<std::uint16_t> colours;
  for (const auto& [c, n] : count)
    if (n >= kLeastInk && solid[c] * 100 <= kMostSolid * n) colours.push_back(c);
  std::stable_sort(colours.begin(), colours.end(), [&](std::uint16_t a, std::uint16_t b) { return count[a] > count[b]; });
  if (colours.size() > kMostColours) colours.resize(kMostColours);

  std::vector<std::uint8_t> ink(size), glyphs(size), claimed(size);
  for (std::uint16_t c : colours) {
    // The colour's pixels, less those already taken as another text's.
    for (std::size_t i = 0; i < size; ++i) ink[i] = picture[i] == c && out.text_pixels[i] == 0;
    // Underlines: a long row of ink with none just above or below it (a
    // letter's stroke has its neighbours); out before the search.
    std::vector<ReadUnderline> lines;
    for (int y = 0; y < height; ++y)
      for (int x = 0; x < width;) {
        int end = x;
        while (end < width && ink[at(end, y)] != 0) ++end;
        // As wide as a dash of a font: that dash (an em dash).
        const bool dash = std::any_of(fonts_.begin(), fonts_.end(), [&](const TextFinder* font) {
          return std::find(font->dashes().begin(), font->dashes().end(), end - x) != font->dashes().end();
        });
        if (end - x >= kLeastUnderline && !dash) {
          int touching = 0;
          for (int k = x; k < end; ++k)
            touching += (y > 0 && ink[at(k, y - 1)] != 0) + (y + 1 < height && ink[at(k, y + 1)] != 0);
          if (touching * 4 < end - x) {
            for (int k = x; k < end; ++k) ink[at(k, y)] = 0;
            lines.push_back(ReadUnderline{x, end, y, c});
          }
        }
        x = end + 1;
      }
    // Each font reads the ink; where the runs of two fonts share pixels,
    // the one that reads more of the ink in its place is taken (two fonts
    // have many letters alike: the larger reads most of a line of the
    // smaller, all but the letters it draws otherwise). What is taken is
    // out, and the rest read again (a line only found alone), up to
    // kRounds times.
    for (int round = 0; round < kRounds; ++round) {
      std::vector<Candidate> candidates;
      std::fill(glyphs.begin(), glyphs.end(), 0);
      for (std::size_t f = 0; f < fonts_.size(); ++f) {
        const TextFinder& finder = *fonts_[f];
        for (TextRun& run : finder.find(ink, width, height)) {
          // A digit alone counts only with an outline (below).
          const bool digit = run.text.size() == 1 && run.text[0] >= U'0' && run.text[0] <= U'9';
          if (!digit && !is_text(run.text)) continue;
          Candidate found;
          found.font = f;
          found.order = candidates.size();
          // Its glyphs' pixels, and the ink in its cells' rows across it.
          finder.mark(run, glyphs, width, height, 1);
          const int y0 = std::max(0, run.top), y1 = std::min(height, run.top + finder.cell_height());
          for (int y = y0; y < y1; ++y)
            for (int x = std::max(0, run.left); x < std::min(width, run.right); ++x) {
              const std::size_t i = at(x, y);
              if (glyphs[i] != 0) found.pixels.push_back(i);
              found.ink += ink[i] != 0;
            }
          for (std::size_t i : found.pixels) glyphs[i] = 0;
          found.run = std::move(run);
          candidates.push_back(std::move(found));
        }
      }
      // The best first: the larger share of its ink read, then more ink,
      // then the larger font, then where it was found.
      std::sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) {
        const auto ra = static_cast<long long>(a.pixels.size()) * std::max(1, b.ink),
                   rb = static_cast<long long>(b.pixels.size()) * std::max(1, a.ink);
        if (ra != rb) return ra > rb;
        if (a.pixels.size() != b.pixels.size()) return a.pixels.size() > b.pixels.size();
        if (a.font != b.font) return a.font < b.font;
        return a.order < b.order;
      });
      std::vector<Candidate*> chosen;
      for (Candidate& candidate : candidates) {
        if (std::any_of(candidate.pixels.begin(), candidate.pixels.end(), [&](std::size_t i) { return claimed[i] != 0; }))
          continue;
        for (std::size_t i : candidate.pixels) claimed[i] = 1;
        chosen.push_back(&candidate);
      }
      for (const Candidate& candidate : candidates)
        for (std::size_t i : candidate.pixels) claimed[i] = 0;
      if (chosen.empty()) break;
      // In the order the fonts found them.
      std::sort(chosen.begin(), chosen.end(), [](const Candidate* a, const Candidate* b) {
        return a->font != b->font ? a->font < b->font : a->order < b->order;
      });
      const std::size_t texts_before = out.texts.size();
      for (Candidate* chosen_run : chosen) {
        const std::size_t f = chosen_run->font;
        const TextFinder& finder = *fonts_[f];
        TextRun& run = chosen_run->run;
        const bool digit = run.text.size() == 1 && run.text[0] >= U'0' && run.text[0] <= U'9';
        // The run's rows, with a pixel more each way for its outline.
        const int y0 = std::max(0, run.top - 2), y1 = std::min(height, run.top + finder.cell_height() + 2);
        const int x0 = std::max(0, run.left - 2), x1 = std::min(width, run.right + 2);
        for (int y = y0; y < y1; ++y) std::fill(glyphs.begin() + static_cast<std::ptrdiff_t>(at(0, y)),
                                                glyphs.begin() + static_cast<std::ptrdiff_t>(at(0, y) + static_cast<std::size_t>(width)), 0);
        finder.mark(run, glyphs, width, height, 1);
        // Its outline or shadow: the colour most often next to its ink.
        std::array<std::map<std::uint16_t, int>, 8> next;
        std::array<int, 8> free{};
        std::map<std::uint16_t, int> all;
        int all_free = 0;
        for (int y = y0; y < y1; ++y)
          for (int x = x0; x < x1; ++x) {
            if (glyphs[at(x, y)] == 0) continue;
            for (std::size_t d = 0; d < kAround.size(); ++d) {
              const int nx = x + kAround[d][0], ny = y + kAround[d][1];
              if (!inside(nx, ny) || glyphs[at(nx, ny)] != 0) continue;
              ++free[d];
              ++all_free;
              const std::uint16_t v = picture[at(nx, ny)];
              if (v != 0 && v != c) {
                ++next[d][v];
                ++all[v];
              }
            }
          }
        ReadText text;
        text.font = static_cast<int>(f);
        text.ink = c;
        std::uint16_t outline = 0;
        int most = 0;
        for (const auto& [v, n] : all)
          if (n > most) {
            most = n;
            outline = v;
          }
        const auto share = [&](std::size_t d) {
          const auto it = next[d].find(outline);
          return free[d] > 0 && it != next[d].end() ? it->second * 100 / free[d] : 0;
        };
        // An outline: on most of the pixels around the letters, left of and
        // over them too (it can be cut where they touch other pictures of
        // the layer, a bar under a number); a shadow: right of them and
        // under them only. Either way all the pixels of its colour next to
        // the letters are its.
        std::uint8_t around = 0;
        if (outline != 0) {
          bool before = false;
          for (std::size_t d : {0u, 1u, 3u}) before = before || share(d) >= kLeastAround / 2;
          if (before && most * 100 >= kLeastAround * all_free / 2) {
            around = 0xFF;
          } else {
            for (std::size_t d : {4u, 6u, 7u})
              if (share(d) >= kLeastAround / 2) around = static_cast<std::uint8_t>(around | 1u << d);
          }
        }
        // Outline pixels, and whether its colour goes on beyond them (the
        // ground the letters are drawn on).
        if (around != 0) {
          std::vector<std::size_t> ring;
          for (int y = y0; y < y1; ++y)
            for (int x = x0; x < x1; ++x) {
              if (glyphs[at(x, y)] != 1) continue;
              for (std::size_t d = 0; d < kAround.size(); ++d) {
                const int nx = x + kAround[d][0], ny = y + kAround[d][1];
                if (inside(nx, ny) && glyphs[at(nx, ny)] == 0 && picture[at(nx, ny)] == outline) {
                  glyphs[at(nx, ny)] = 2;
                  ring.push_back(at(nx, ny));
                }
              }
            }
          int beyond = 0, beyond_of = 0;
          for (std::size_t i : ring) {
            const int x = static_cast<int>(i % static_cast<std::size_t>(width)), y = static_cast<int>(i / static_cast<std::size_t>(width));
            for (const auto& d : kAround) {
              const int nx = x + d[0], ny = y + d[1];
              if (!inside(nx, ny) || glyphs[at(nx, ny)] != 0) continue;
              ++beyond_of;
              beyond += picture[at(nx, ny)] == outline;
            }
          }
          if (beyond_of > 0 && beyond * 100 >= kMostBeyond * beyond_of) continue;  // On a ground of its colour.
          text.outline = outline;
          text.around = around;
        }
        if (digit && text.outline == 0) continue;
        const auto number = static_cast<std::uint16_t>(out.texts.size() + 1);
        for (int y = y0; y < y1; ++y)
          for (int x = x0 - 1; x <= x1; ++x)
            if (x >= 0 && x < width && glyphs[at(x, y)] != 0) {
              out.text_pixels[at(x, y)] = number;
              ink[at(x, y)] = 0;
            }
        // Its underline: one of its colour just under it, across its letters.
        for (ReadUnderline& l : lines) {
          if (l.ink == 0 || l.y < run.top || l.y > run.top + finder.cell_height() + 1 || l.right <= run.left ||
              l.left >= run.right)
            continue;
          for (int k = l.left; k < l.right; ++k) out.text_pixels[at(k, l.y)] = number;
          l.text = out.texts.size();
          out.underlines.push_back(l);
          l.ink = 0;  // Taken.
        }
        text.run = std::move(run);
        out.texts.push_back(std::move(text));
      }
      if (out.texts.size() == texts_before) break;  // None taken: the next round would read the same.
    }
  }
  return out;
}

}  // namespace bd::gfx
