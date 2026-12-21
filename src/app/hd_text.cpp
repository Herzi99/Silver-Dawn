#include "app/hd_text.h"

#include <algorithm>
#include <cstdio>
#include <cfloat>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

#include "app/hd_text_font.h"
#include "assets/font.h"
#include "assets/screen_picture.h"
#include "core/log.h"
#include "nds/console.h"
#include "rom/rom.h"

namespace bd::app {

namespace {

constexpr int kWidth = 256, kHeight = 192;

std::string utf8(const std::u32string& text) {
  std::string out;
  for (char32_t c : text) {
    if (c < 0x80) {
      out += static_cast<char>(c);
    } else if (c < 0x800) {
      out += static_cast<char>(0xC0 | (c >> 6));
      out += static_cast<char>(0x80 | (c & 0x3F));
    } else {
      out += static_cast<char>(0xE0 | (c >> 12));
      out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
      out += static_cast<char>(0x80 | (c & 0x3F));
    }
  }
  return out;
}

void mix(std::uint64_t& hash, std::uint32_t value) {
  hash ^= value;
  hash *= 0x100000001B3ull;
}

}  // namespace

HdText::HdText() = default;
HdText::~HdText() = default;

void HdText::load(const rom::Rom& rom) {
  auto font = assets::read_font(rom, kFontPath);
  if (!font) {
    log::warning("game", "no HD text: " + font.error().message);
    return;
  }
  {
    const std::lock_guard<std::mutex> lock(mutex_);
    baseline_ = font.value().baseline();
    // How wide the DS font sets ordinary text: the sample's advances.
    ds_sample_ = 0;
    for (char32_t c : std::u32string_view(kSample))
      if (const assets::Glyph* g = font.value().find(c)) ds_sample_ += g->advance;
    cell_height_ = font.value().cell_height();
    finder_ = std::make_unique<gfx::TextFinder>(font.value());
  }
}

void HdText::prepare() {
  if (font_ != nullptr || ImGui::GetCurrentContext() == nullptr) return;
  ImFontConfig config;
  config.FontDataOwnedByAtlas = false;
  std::snprintf(config.Name, sizeof config.Name, "M PLUS 1p Medium");
  font_ = ImGui::GetIO().Fonts->AddFontFromMemoryTTF(const_cast<std::uint8_t*>(kHdTextFont),
                                                     static_cast<int>(kHdTextFontSize), 32.0f, &config);
  if (font_ == nullptr) log::warning("game", "the HD text's font cannot be read");
}

bool HdText::read_layer(nds::Console& console, std::vector<std::uint8_t>& indexes, std::array<std::uint16_t, 256>& palette) {
  nds::DisplayEngine& engine = console.display().main_engine();
  const std::uint32_t control = engine.control();
  const unsigned mode = control & 7;
  if ((control & (1u << (8 + kLayer))) == 0 || mode > 5) return false;
  const std::uint16_t bg = engine.background_control(kLayer);
  if ((bg & 0x80) != 0) return false;  // 256 colours: not the text's layer.
  auto& bus = console.bus();
  const std::uint32_t vram = 0x06000000;
  const std::uint32_t chars = vram + ((bg >> 2) & 15u) * 0x4000 + ((control >> 24) & 7u) * 0x10000;
  const std::uint32_t screens = vram + ((bg >> 8) & 31u) * 0x800 + ((control >> 27) & 7u) * 0x10000;
  const unsigned size = bg >> 14;
  const int across = (size & 1) != 0 ? 512 : 256, down = (size & 2) != 0 ? 512 : 256;
  const int sx = engine.scroll_x(kLayer) & 511, sy = engine.scroll_y(kLayer) & 511;
  std::uint64_t hash = 0xCBF29CE484222325ull;
  mix(hash, control & 0x0F000F07u);
  mix(hash, bg);
  mix(hash, static_cast<std::uint32_t>(sx | sy << 16));
  // The map's entries for the screen's tiles (a tile more each way for the scroll).
  std::vector<std::uint16_t> entries(33 * 25);
  for (int ty = 0; ty < 25; ++ty)
    for (int tx = 0; tx < 33; ++tx) {
      const int lx = (tx * 8 + sx) % across, ly = (ty * 8 + sy) % down;
      const int block = lx / 256 + (ly / 256) * (across / 256);
      const std::uint32_t at = screens + static_cast<std::uint32_t>(block) * 0x800 +
                               static_cast<std::uint32_t>(((ly % 256) / 8) * 32 + (lx % 256) / 8) * 2;
      const std::uint32_t word = bus.read32(at & ~3u);
      const std::uint16_t e = static_cast<std::uint16_t>((at & 2) != 0 ? word >> 16 : word & 0xFFFF);
      entries[static_cast<std::size_t>(ty * 33 + tx)] = e;
      mix(hash, e);
    }
  // The tiles they use, each read once.
  std::vector<std::array<std::uint8_t, 64>> tiles;
  std::vector<int> tile_of(1024, -1);
  for (std::uint16_t e : entries) {
    const unsigned t = e & 1023u;
    if (tile_of[t] >= 0) continue;
    tile_of[t] = static_cast<int>(tiles.size());
    std::array<std::uint8_t, 64> px{};
    for (unsigned w = 0; w < 8; ++w) {
      const std::uint32_t word = bus.read32(chars + t * 32 + w * 4);
      mix(hash, word);
      for (unsigned k = 0; k < 8; ++k) px[w * 8 + k] = static_cast<std::uint8_t>((word >> (4 * k)) & 15u);
    }
    tiles.push_back(px);
  }
  for (unsigned i = 0; i < 256; ++i) {
    const std::uint32_t word = bus.read32(0x05000000 + (i & ~1u) * 2);
    palette[i] = static_cast<std::uint16_t>((i & 1) != 0 ? word >> 16 : word & 0xFFFF);
  }
  seen_ = hash;
  if (hash == detected_) return true;  // As when its text was last looked for.
  indexes.assign(static_cast<std::size_t>(kWidth * kHeight), 0);
  for (int y = 0; y < kHeight; ++y)
    for (int x = 0; x < kWidth; ++x) {
      const int px = x + (sx & 7), py = y + (sy & 7);
      const std::uint16_t e = entries[static_cast<std::size_t>((py / 8) * 33 + px / 8)];
      int cx = px % 8, cy = py % 8;
      if ((e & 0x400) != 0) cx = 7 - cx;
      if ((e & 0x800) != 0) cy = 7 - cy;
      const std::uint8_t v = tiles[static_cast<std::size_t>(tile_of[e & 1023u])][static_cast<std::size_t>(cy * 8 + cx)];
      if (v != 0) indexes[static_cast<std::size_t>(y * kWidth + x)] = static_cast<std::uint8_t>((e >> 12) * 16 + v);
    }
  return true;
}

void HdText::frame(nds::Console& console, bool on) {
  nds::DisplayEngine& engine = console.display().main_engine();
  std::vector<std::uint8_t> indexes;
  std::array<std::uint16_t, 256> palette{};
  bool read = false;
  {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (on && finder_ != nullptr) {
      read = read_layer(console, indexes, palette);
      if (read && seen_ != detected_) {
        // The layer changed: the text in it, in each of its colours (the
        // ink, a highlighted word's red, ...), the most used first.
        std::array<int, 256> count{};
        for (std::uint8_t v : indexes) ++count[v];
        count[0] = 0;
        int drawn = 0;  // The layer's pixels.
        for (int n : count) drawn += n;
        std::vector<int> colours;
        for (int c = 1; c < 256; ++c)
          if (count[static_cast<std::size_t>(c)] >= kLeastInk) colours.push_back(c);
        std::sort(colours.begin(), colours.end(), [&](int a, int b) {
          return count[static_cast<std::size_t>(a)] > count[static_cast<std::size_t>(b)];
        });
        if (colours.size() > kMostColours) colours.resize(kMostColours);
        Found best;
        int text_ink = 0;  // The pixels of the colours that hold text.
        std::vector<std::uint8_t> ink(indexes.size());
        for (int c : colours) {
          for (std::size_t i = 0; i < ink.size(); ++i) ink[i] = indexes[i] == c;
          // Underlines: a long row of ink with none just above or below it
          // (a letter's stroke has its neighbours); out before the search.
          std::vector<Found::Line> lines;
          for (int y = 0; y < kHeight; ++y)
            for (int x = 0; x < kWidth;) {
              int end = x;
              while (end < kWidth && ink[static_cast<std::size_t>(y * kWidth + end)] != 0) ++end;
              if (end - x >= kLeastUnderline) {
                int touching = 0;
                for (int k = x; k < end; ++k)
                  touching += (y > 0 && ink[static_cast<std::size_t>((y - 1) * kWidth + k)] != 0) +
                              (y + 1 < kHeight && ink[static_cast<std::size_t>((y + 1) * kWidth + k)] != 0);
                if (touching * 4 < end - x) {
                  for (int k = x; k < end; ++k) ink[static_cast<std::size_t>(y * kWidth + k)] = 0;
                  lines.push_back(Found::Line{x, end, y, 0});
                }
              }
              x = end + 1;
            }
          std::vector<gfx::TextRun> runs = finder_->find(ink, kWidth, kHeight);
          // Text has letters: runs of lines or dots alone (a bar, a frame)
          // are not taken.
          std::erase_if(runs, [](const gfx::TextRun& r) {
            std::size_t letters = 0;
            for (char32_t ch : r.text)
              letters += (ch >= U'0' && ch <= U'9') || (ch >= U'A' && ch <= U'Z') || (ch >= U'a' && ch <= U'z') || ch >= 0xC0;
            return letters < 2 || letters * 2 < r.text.size();
          });
          if (runs.empty()) continue;
          text_ink += count[static_cast<std::size_t>(c)];
          const std::uint16_t ds = palette[static_cast<std::size_t>(c)];
          const ImU32 colour = IM_COL32(assets::widen5(ds), assets::widen5(ds >> 5), assets::widen5(ds >> 10), 255);
          for (gfx::TextRun& r : runs) {
            best.runs.push_back(std::move(r));
            best.colours.push_back(colour);
          }
          for (Found::Line& l : lines) {
            l.colour = colour;
            best.underlines.push_back(l);
          }
        }
        // A layer of text only: besides the text's colours, at most their
        // outline or shadow (twice as much); else it holds more than text,
        // which would go missing with it.
        if (text_ink == 0 || drawn - text_ink > 2 * text_ink) best = Found{};
        last_ = std::move(best);
        tell_alike(console, last_, false);
        detected_ = seen_;
      } else if (read && !last_.runs.empty() && !told_still_) {
        tell_alike(console, last_, true);  // Still since the last frame.
        told_still_ = true;
      }
      if (read && seen_ != still_seen_) {
        still_seen_ = seen_;
        told_still_ = false;
      }
    }
    if (!on || finder_ == nullptr || !read) {
      last_ = Found{};
      detected_ = 0;
    }
    last_.on_top = console.display().main_on_top();
    found_ = last_;
  }
  const bool hide = !last_.runs.empty();
  if (hide != hidden_ || engine.hidden_backgrounds() != (hide ? 1u << kLayer : 0u)) {
    engine.set_hidden_backgrounds(hide ? 1u << kLayer : 0u);
    hidden_ = hide;
  }
}

namespace {

// The letters drawn alike, by one of them: the others.
bool alike(char32_t a, char32_t b) {
  static constexpr std::array<std::u32string_view, 4> kGroups{U"Il\u00A6", U"\"\u201C\u201D", U"'\u2018\u2019", U",\u201A"};
  if (a == b) return true;
  for (std::u32string_view g : kGroups)
    if (g.find(a) != std::u32string_view::npos && g.find(b) != std::u32string_view::npos) return true;
  return false;
}

bool has_alike(const std::u32string& text) {
  for (char32_t c : text)
    if (c == U'I' || c == U'l' || c == U'"' || c == U'\'' || c == U',' || c == 0x201C || c == 0x201D || c == 0x2018 ||
        c == 0x2019 || c == 0x201A || c == 0xA6)
      return true;
  return false;
}

}  // namespace

void HdText::tell_alike(nds::Console& console, Found& found, bool still) {
  constexpr std::uint32_t kFrom = 0x02000000, kTo = 0x02400000, kNear = 0x2000;
  auto& bus = console.bus();
  for (gfx::TextRun& run : found.runs) {
    if (!has_alike(run.text)) continue;
    if (const auto t = told_.find(run.text); t != told_.end()) {
      run.text = t->second;
      continue;
    }
    const std::u32string& want = run.text;
    const auto unit = [&](std::uint32_t at) {
      const std::uint32_t w = bus.read32(at & ~3u);
      return static_cast<char32_t>((at & 2) != 0 ? w >> 16 : w & 0xFFFF);
    };
    const auto matches = [&](std::uint32_t at) {
      for (std::size_t i = 0; i < want.size(); ++i)
        if (!alike(want[i], unit(at + 2 * static_cast<std::uint32_t>(i)))) return false;
      return true;
    };
    std::uint32_t found_at = 0;
    // Near the last one first (a message goes on where it was), then, once
    // the layer stands still, all of main memory.
    const std::uint32_t near_from = told_at_ > kFrom + kNear ? told_at_ - kNear : kFrom;
    for (std::uint32_t at = near_from; at < std::min(kTo, told_at_ + kNear) && found_at == 0; at += 2)
      if (told_at_ != 0 && matches(at)) found_at = at;
    for (std::uint32_t at = kFrom; still && found_at == 0 && at < kTo; at += 4) {
      const std::uint32_t w = bus.read32(at);
      for (std::uint32_t half = 0; half < 2 && found_at == 0; ++half) {
        const char32_t first = static_cast<char32_t>(half != 0 ? w >> 16 : w & 0xFFFF);
        if (alike(want[0], first) && matches(at + 2 * half)) found_at = at + 2 * half;
      }
    }
    if (found_at == 0) continue;
    std::u32string read;
    for (std::size_t i = 0; i < want.size(); ++i) read += unit(found_at + 2 * static_cast<std::uint32_t>(i));
    told_.emplace(want, read);
    if (told_.size() > 256) told_.clear();
    told_at_ = found_at;
    run.text = read;
  }
}

void HdText::draw(SDL_Renderer* renderer, const gfx::ScreenLayout& screens) {
  Found found;
  int baseline = 11, cell = 12, sample = 0;
  {
    const std::lock_guard<std::mutex> lock(mutex_);
    found = found_;
    baseline = baseline_;
    cell = cell_height_;
    sample = ds_sample_;
  }
  if (found.runs.empty() || font_ == nullptr) return;
  const gfx::Rect& r = found.on_top ? screens.top : screens.bottom;
  const bool wide = found.on_top ? screens.top_wide : screens.bottom_wide;
  if (r.w <= 0 || r.h <= 0) return;
  const double s = r.h / kHeight;
  const double x0 = r.x + (wide ? (r.w - kWidth * s) / 2 : 0);
  const auto x0_ds = [&](int x) { return x0 + x * s; };
  // The renderer's pixels to ImGui's (the window's).
  float ax = 0, ay = 0, bx = 1, by = 1;
  SDL_RenderCoordinatesToWindow(renderer, 0, 0, &ax, &ay);
  SDL_RenderCoordinatesToWindow(renderer, 1000, 1000, &bx, &by);
  const float k = (bx - ax) / 1000.0f;
  ImDrawList* d = ImGui::GetBackgroundDrawList();
  const float base_size = static_cast<float>(cell * s) * k;
  float text_size = base_size;
  if (sample > 0) {
    const std::string utf8_sample = utf8(std::u32string(kSample));
    const float measured = font_->CalcTextSizeA(base_size, FLT_MAX, 0, utf8_sample.c_str()).x;
    if (measured > 0)
      text_size = std::clamp(base_size * static_cast<float>(sample * s) * k / measured, base_size * 0.8f, base_size * 1.25f);
  }
  // One size for all the text, as wide as the DS font sets the sample: a
  // size of each run's own would change as a message is written letter by
  // letter, and the letters would wobble.
  const float size = text_size;
  const float ascent = font_->GetFontBaked(size)->Ascent;
  const float px = static_cast<float>(s) * k;  // A DS pixel, in the window's.
  // Runs on one line that follow each other closely (a highlighted word
  // within its sentence) are set one after the other, the DS gap between
  // them kept: else the HD font, a little narrower or wider than the DS
  // one, would leave a hole before the word or run into it.
  constexpr int kFollowGap = 10;  // DS pixels at most between runs set on.
  std::vector<std::size_t> order(found.runs.size());
  for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
  std::sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
    const gfx::TextRun &ra = found.runs[a], &rb = found.runs[b];
    if (std::abs(ra.top - rb.top) > 2) return ra.top < rb.top;
    return ra.left < rb.left;
  });
  std::vector<float> at(found.runs.size()), width(found.runs.size());
  const gfx::TextRun* before = nullptr;
  float before_end = 0;
  for (std::size_t i : order) {
    const gfx::TextRun& run = found.runs[i];
    const std::string text = utf8(run.text);
    float x = static_cast<float>(x0 + run.left * s) * k + ax;
    if (before != nullptr && std::abs(run.top - before->top) <= 2 && run.left >= before->right &&
        run.left - before->right <= kFollowGap)
      x = before_end + static_cast<float>(run.left - before->right) * px;
    const float y = static_cast<float>(r.y + (run.top + baseline) * s) * k + ay - ascent;
    width[i] = font_->CalcTextSizeA(size, FLT_MAX, 0, text.c_str()).x;
    at[i] = x;
    d->AddText(font_, size, ImVec2(x, y), i < found.colours.size() ? found.colours[i] : IM_COL32_BLACK, text.c_str());
    before = &run;
    before_end = x + width[i];
  }
  // The underlines, a DS pixel high, under the word they belong to (its
  // colour, the line under it) and as wide as it is drawn here; one that
  // belongs to none as on the DS.
  for (const Found::Line& l : found.underlines) {
    float from = static_cast<float>(x0_ds(l.left)) * k + ax, to = static_cast<float>(x0_ds(l.right)) * k + ax;
    for (std::size_t i = 0; i < found.runs.size(); ++i) {
      const gfx::TextRun& run = found.runs[i];
      const ImU32 colour = i < found.colours.size() ? found.colours[i] : IM_COL32_BLACK;
      if (colour != l.colour || l.y < run.top || l.y > run.top + cell + 1 || run.right <= l.left || run.left >= l.right)
        continue;
      from = at[i] - static_cast<float>(std::max(0, run.left - l.left)) * px;
      to = at[i] + width[i] + static_cast<float>(std::max(0, std::min(l.right - run.right, 2))) * px;
      break;
    }
    const float top = static_cast<float>(r.y + l.y * s) * k + ay;
    d->AddRectFilled(ImVec2(from, top), ImVec2(to, top + px), l.colour);
  }
}

}  // namespace bd::app
