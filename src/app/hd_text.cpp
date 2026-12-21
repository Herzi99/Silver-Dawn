#include "app/hd_text.h"

#include <algorithm>
#include <bit>
#include <cfloat>
#include <cstdio>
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

void mix(std::uint64_t& hash, std::uint64_t value) {
  hash ^= value;
  hash *= 0x100000001B3ull;
}

constexpr std::uint64_t kHashStart = 0xCBF29CE484222325ull;

// Whether the game's fonts draw `a` and `b` alike (`groups`: a group of
// characters drawn alike each).
bool alike(const std::vector<std::u32string>& groups, char32_t a, char32_t b) {
  if (a == b) return true;
  for (const std::u32string& g : groups)
    if (g.find(a) != std::u32string::npos && g.find(b) != std::u32string::npos) return true;
  return false;
}

bool has_alike(const std::vector<std::u32string>& groups, const std::u32string& text) {
  for (char32_t c : text)
    for (const std::u32string& g : groups)
      if (g.find(c) != std::u32string::npos) return true;
  return false;
}

bool all_digits(const std::u32string& text) {
  for (char32_t c : text)
    if (c < U'0' || c > U'9') return false;
  return !text.empty();
}

// A DS colour (five bits a part) as the screen shows it: the layer's
// brighter (effect 2) or darker (3) effect by `factor` sixteenths, then the
// master brightness's fade towards white (mode 1) or black (mode 2)
// applied, and `alpha` (0 to 16) as its alpha.
ImU32 shown_colour(std::uint16_t ds, unsigned effect, int factor, std::uint16_t brightness, int alpha) {
  int part[3] = {assets::widen5(ds), assets::widen5(ds >> 5), assets::widen5(ds >> 10)};
  const unsigned mode = (brightness >> 14) & 3;
  const int fade = std::min(16, brightness & 31);
  for (int& p : part) {
    if (effect == 2) p += (255 - p) * factor / 16;
    else if (effect == 3) p -= p * factor / 16;
    if (mode == 1) p += (255 - p) * fade / 16;
    else if (mode == 2) p -= p * fade / 16;
  }
  return IM_COL32(part[0], part[1], part[2], std::clamp(alpha, 0, 16) * 255 / 16);
}

}  // namespace

HdText::HdText() = default;
HdText::~HdText() = default;

void HdText::load(const rom::Rom& rom) {
  std::vector<std::unique_ptr<gfx::TextFinder>> finders;
  std::vector<FontMetrics> metrics;
  for (const char* path : kFontPaths) {
    auto font = assets::read_font(rom, path);
    if (!font) {
      log::warning("game", "no HD text: " + font.error().message);
      return;
    }
    FontMetrics m;
    m.baseline = font.value().baseline();
    m.cell_height = font.value().cell_height();
    // How wide the DS font sets ordinary text: the sample's advances.
    for (char32_t c : std::u32string_view(kSample))
      if (const assets::Glyph* g = font.value().find(c)) m.sample += g->advance + (c == U' ' ? 0 : gfx::TextFinder::kTracking);
    if (const assets::Glyph* space = font.value().find(U' ')) m.space = space->advance;
    metrics.push_back(m);
    finders.push_back(std::make_unique<gfx::TextFinder>(font.value()));
  }
  std::vector<std::u32string> alike_groups;
  for (const auto& f : finders) alike_groups.insert(alike_groups.end(), f->alike().begin(), f->alike().end());
  std::vector<const gfx::TextFinder*> list;
  for (const auto& f : finders) list.push_back(f.get());
  const std::lock_guard<std::mutex> lock(mutex_);
  finders_ = std::move(finders);
  metrics_ = std::move(metrics);
  alike_ = std::move(alike_groups);
  told_.clear();
  reader_ = std::make_unique<gfx::TextReader>(list);
  for (auto& engine : sources_)
    for (Source& s : engine) s = Source{};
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

namespace {

// How often the pages of video memory an engine's backgrounds (sprites)
// read were written: a number that changes when they do. Sets `known`
// false where it cannot be told (two banks in one page).
std::uint64_t writes_of(const nds::VideoMemory& video, unsigned first, unsigned count, bool& known) {
  std::array<std::uint32_t, nds::VideoMemory::kLayoutEntries> layout{};
  known = video.layout_2d(layout.data());
  std::uint64_t hash = kHashStart;
  const auto& writes = video.page_writes();
  for (unsigned i = first; i < first + count; ++i) {
    const std::uint32_t e = layout[i];
    if (e == 0) continue;
    const std::uint32_t at = (e - 1) * 0x2000;
    mix(hash, writes[at / nds::VideoMemory::kPageSize]);
    if ((at + 0x3FFF) / nds::VideoMemory::kPageSize < writes.size()) mix(hash, writes[(at + 0x3FFF) / nds::VideoMemory::kPageSize]);
  }
  return hash;
}

}  // namespace

void HdText::read_background(nds::Console& console, int engine, unsigned n, Source& source) {
  nds::Display& display = console.display();
  nds::DisplayEngine& e = engine == 0 ? display.main_engine() : display.second_engine();
  const std::uint32_t control = e.control();
  const unsigned mode = control & 7;
  source.on = false;
  if ((control & (nds::DisplayEngine::kShowBackground0 << n)) == 0) return;
  if (n == 0 && engine == 0 && (control & nds::DisplayEngine::kBackground0Is3D) != 0) return;
  const bool tiled = n < 2 || mode == 0 || (n == 2 && (mode == 1 || mode == 3));
  const std::uint16_t bg = e.background_control(n);
  if (!tiled || mode > 5 || (bg & 0x80) != 0) return;  // 256 colours: no text.
  source.on = true;
  source.priority = bg & 3;
  const nds::VideoMemory& video = console.bus().video_memory();
  bool known = true;
  std::uint64_t key = kHashStart;
  mix(key, control & 0x3F00FF0Fu);
  mix(key, bg);
  mix(key, e.scroll_x(n) | std::uint32_t{e.scroll_y(n)} << 16);
  mix(key, writes_of(video, engine == 0 ? 0 : 32, engine == 0 ? 32 : 8, known));
  mix(key, frames_ / kRecheck);
  if (!known) mix(key, frames_);
  if (key == source.key) return;
  source.key = key;

  const std::uint32_t vram = engine == 0 ? 0x06000000 : 0x06200000;
  const std::uint32_t chars = vram + ((bg >> 2) & 15u) * 0x4000 + (engine == 0 ? ((control >> 24) & 7u) * 0x10000 : 0);
  const std::uint32_t screens = vram + ((bg >> 8) & 31u) * 0x800 + (engine == 0 ? ((control >> 27) & 7u) * 0x10000 : 0);
  const unsigned size = bg >> 14;
  const int across = (size & 1) != 0 ? 512 : 256, down = (size & 2) != 0 ? 512 : 256;
  const int sx = e.scroll_x(n) & 511, sy = e.scroll_y(n) & 511;
  std::vector<std::uint16_t> picture(static_cast<std::size_t>(kWidth * kRows), 0);
  std::uint64_t content = kHashStart;
  for (int row = 0; row < kRows; ++row) {
    const int ly = ((row - kMargin + sy) % down + down) % down;
    std::uint32_t entry = 0, pixels = 0;
    for (int x = 0; x < kWidth; ++x) {
      const int lx = (x + sx) % across;
      if (x == 0 || lx % 8 == 0) {
        const int block = lx / 256 + (ly / 256) * (across / 256);
        const std::uint32_t at = screens + static_cast<std::uint32_t>(block) * 0x800 +
                                 static_cast<std::uint32_t>(((ly % 256) / 8) * 32 + (lx % 256) / 8) * 2;
        entry = video.peek(at, 2);
        const std::uint32_t line = (entry & 0x800) != 0 ? 7 - (ly & 7) : (ly & 7);
        pixels = video.peek(chars + (entry & 1023u) * 32 + line * 4, 4);
      }
      const int column = (entry & 0x400) != 0 ? 7 - (lx & 7) : (lx & 7);
      const std::uint32_t v = (pixels >> (4 * column)) & 15u;
      if (v == 0) continue;
      const auto index = static_cast<std::uint16_t>((entry >> 12) * 16 + v);
      picture[static_cast<std::size_t>(row * kWidth + x)] = index;
      mix(content, static_cast<std::uint64_t>(row * kWidth + x) << 16 | index);
    }
  }
  if (content == source.content && !source.picture.empty()) return;
  source.content = content;
  source.picture = std::move(picture);
  source.read = reader_->read(source.picture, kWidth, kRows);
}

void HdText::read_sprites(nds::Console& console, int engine, Source& source) {
  nds::Display& display = console.display();
  nds::DisplayEngine& e = engine == 0 ? display.main_engine() : display.second_engine();
  const std::uint32_t control = e.control();
  source.on = (control & nds::DisplayEngine::kShowSprites) != 0;
  if (!source.on) return;
  const std::uint8_t* oam = console.bus().sprite_memory() + engine * 0x400;
  const nds::VideoMemory& video = console.bus().video_memory();
  bool known = true;
  std::uint64_t key = kHashStart;
  mix(key, control & 0x80F00070u);
  for (int i = 0; i < 0x400; i += 8)
    mix(key, std::uint64_t{oam[i]} | std::uint64_t{oam[i + 1]} << 8 | std::uint64_t{oam[i + 2]} << 16 |
                 std::uint64_t{oam[i + 3]} << 24 | std::uint64_t{oam[i + 4]} << 32 | std::uint64_t{oam[i + 5]} << 40);
  mix(key, writes_of(video, engine == 0 ? 40 : 56, engine == 0 ? 16 : 8, known));
  mix(key, frames_ / kRecheck);
  if (!known) mix(key, frames_);
  if (key == source.key) return;
  source.key = key;

  static constexpr std::uint8_t kSizes[3][4][2] = {{{8, 8}, {16, 16}, {32, 32}, {64, 64}},
                                                   {{16, 8}, {32, 8}, {32, 16}, {64, 32}},
                                                   {{8, 16}, {8, 32}, {16, 32}, {32, 64}}};
  const std::uint32_t memory = engine == 0 ? 0x06400000 : 0x06600000;
  const bool one_dimensional = (control & (1u << 4)) != 0;
  std::vector<std::uint16_t> picture(static_cast<std::size_t>(kWidth * kRows), 0);
  source.sprite.assign(picture.size(), 255);
  source.sprite_priority.assign(picture.size(), 4);
  std::uint64_t content = kHashStart;
  const auto word = [&](int at) { return static_cast<std::uint32_t>(oam[at] | oam[at + 1] << 8); };
  // From the last to the first: of the same priority the lower number is on top.
  for (int i = 127; i >= 0; --i) {
    const std::uint32_t a0 = word(i * 8), a1 = word(i * 8 + 2), a2 = word(i * 8 + 4);
    const unsigned kind = (a0 >> 10) & 3, shape = a0 >> 14;
    // Not shown, through a matrix (turned or scaled: no text), a window or a
    // bitmap.
    if ((a0 & 0x300) != 0 || kind >= 2 || shape == 3) continue;
    const bool colours_256 = (a0 & (1u << 13)) != 0;
    if (colours_256 && (control & nds::DisplayEngine::kExtendedPalettes) != 0) continue;
    const int width = kSizes[shape][a1 >> 14][0], height = kSizes[shape][a1 >> 14][1];
    int y = static_cast<int>(a0 & 0xFF), x = static_cast<int>(a1 & 0x1FF);
    if (y >= kHeight) y -= 256;
    if (x >= kWidth) x -= 512;
    if (x >= kWidth || x + width <= 0 || y + kMargin >= kRows || y + height + kMargin <= 0) continue;
    const std::uint32_t tiles = memory + (a2 & 0x3FF) * (one_dimensional ? 32u << ((control >> 20) & 3) : 32u);
    const int sheet = one_dimensional ? width : (colours_256 ? 128 : 256);
    const bool flip_x = (a1 & (1u << 12)) != 0, flip_y = (a1 & (1u << 13)) != 0;
    const auto priority = static_cast<std::uint8_t>((a2 >> 10) & 3);
    for (int py = 0; py < height; ++py) {
      const int row = y + (flip_y ? height - 1 - py : py) + kMargin;
      if (row < 0 || row >= kRows) continue;
      for (int tx = 0; tx < width / 8; ++tx) {
        std::uint64_t pixels;
        if (colours_256) {
          const std::uint32_t at = tiles + static_cast<std::uint32_t>(((py / 8) * sheet + py % 8) * 8 + tx * 64);
          pixels = video.peek(at, 4) | std::uint64_t{video.peek(at + 4, 4)} << 32;
        } else {
          pixels = video.peek(tiles + static_cast<std::uint32_t>(((py / 8) * sheet + py % 8) * 4 + tx * 32), 4);
        }
        for (int k = 0; k < 8; ++k) {
          const unsigned v = colours_256 ? static_cast<unsigned>(pixels >> (8 * k)) & 255u
                                         : static_cast<unsigned>(pixels >> (4 * k)) & 15u;
          if (v == 0) continue;
          const int px = tx * 8 + k;
          const int column = x + (flip_x ? width - 1 - px : px);
          if (column < 0 || column >= kWidth) continue;
          const std::size_t at = static_cast<std::size_t>(row * kWidth + column);
          if (priority > source.sprite_priority[at]) continue;
          picture[at] = static_cast<std::uint16_t>(256 + (colours_256 ? v : ((a2 >> 12) & 15u) * 16 + v));
          source.sprite[at] = static_cast<std::uint8_t>(i);
          source.sprite_priority[at] = priority;
        }
      }
    }
  }
  for (std::size_t i = 0; i < picture.size(); ++i)
    if (picture[i] != 0) mix(content, i << 16 | picture[i] | std::uint64_t{source.sprite[i]} << 48);
  if (content == source.content && !source.picture.empty()) return;
  source.content = content;
  source.picture = std::move(picture);
  source.read = reader_->read(source.picture, kWidth, kRows);
}

void HdText::frame(nds::Console& console, bool on) {
  nds::Display& display = console.display();
  Found found;
  std::array<std::vector<std::uint32_t>, 2> hidden;
  {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (on && reader_ != nullptr) {
      ++frames_;
      bool anywhere = true;  // One search of all main memory a frame.
      for (int engine = 0; engine < 2; ++engine) {
        auto& sources = sources_[static_cast<std::size_t>(engine)];
        for (unsigned n = 0; n < 4; ++n) read_background(console, engine, n, sources[n]);
        read_sprites(console, engine, sources[kSprites]);
        nds::DisplayEngine& e = engine == 0 ? display.main_engine() : display.second_engine();
        const std::uint32_t control = e.control();
        // The picture shown as such, with no window that sprites make: else
        // it is left alone (windows 0 and 1: a text shows where its layer is
        // in them).
        if (((control >> nds::DisplayEngine::kDisplayModeShift) & 3) != 1 || (control & nds::DisplayEngine::kSpriteWindow) != 0)
          continue;
        const std::uint32_t blend = console.bus().read32(nds::DisplayEngine::kBases[engine] + nds::DisplayEngine::kBlendControl);
        const unsigned effect = (blend >> 6) & 3, eva = std::min(16u, (blend >> 16) & 31u);
        const std::uint16_t brightness = e.master_brightness();
        const std::uint8_t* palette = console.bus().palette_memory() + engine * 0x400;
        // The colours as shown: `lit` the brighter/darker effect on the layer.
        int lit = 0;
        const auto colour_of = [&](std::uint16_t index, int alpha) {
          return shown_colour(static_cast<std::uint16_t>(palette[index * 2] | palette[index * 2 + 1] << 8), lit != 0 ? effect : 0,
                              static_cast<int>(e.blend_brightness()), brightness, alpha);
        };
        const bool on_top = (engine == 0) == display.main_on_top();
        if (scales_[on_top ? 0 : 1].load(std::memory_order_relaxed) < kLeastScale) continue;
        const nds::HudPlan* plan = engine == 0 && display.hud_plan().on ? &display.hud_plan() : nullptr;
        // The backgrounds shown that are not read (the 3D layer, a bitmap):
        // whether one is over a layer of priority `p` (number `layer`, 4 the
        // sprites).
        const auto unread_over = [&](int p, int layer) {
          for (unsigned n = 0; n < 4; ++n) {
            if ((control & (nds::DisplayEngine::kShowBackground0 << n)) == 0 || sources[n].on) continue;
            const int q = e.background_control(n) & 3;
            if (q < p || (q == p && layer < kSprites && static_cast<int>(n) < layer)) return true;
          }
          return false;
        };
        std::vector<std::uint32_t> mask;
        static const bool debug = std::getenv("SD_HDTEXT_LOG") != nullptr;
        int why[6] = {};
        for (int layer = 0; layer < kSources; ++layer) {
          Source& source = sources[static_cast<std::size_t>(layer)];
          if (!source.on || source.read.texts.empty()) continue;
          // Translucent (alpha blending): the text so; brighter or darker:
          // its colours so.
          const bool first_target = (blend & (1u << layer)) != 0;
          lit = first_target && effect >= 2 ? 1 : 0;
          const int alpha = first_target && effect == 1 ? static_cast<int>(eva) : 16;
          const std::vector<std::uint16_t>& owner = source.read.text_pixels;
          std::vector<bool> shown(source.read.texts.size(), false);
          for (std::size_t t = 0; t < source.read.texts.size(); ++t) {
            const gfx::ReadText& r = source.read.texts[t];
            const int cell = metrics_[static_cast<std::size_t>(r.font)].cell_height;
            const int top = r.run.top - kMargin;
            if (top + cell <= 0 || top >= kHeight) { ++why[1]; continue; }  // Off the screen.
            // Its priority, and what lies over it: a layer above it that is
            // not read, or on a share of its pixels, sprites or backgrounds
            // above it.
            int priority = source.priority, sprite = -1;
            if (layer == kSprites) {
              for (const auto& g : r.run.glyphs) {
                const int x = std::clamp(g.pen + 2, 0, kWidth - 1);
                for (int y = r.run.top; y < r.run.top + cell && sprite < 0; ++y)
                  if (owner[static_cast<std::size_t>(y * kWidth + x)] == t + 1)
                    sprite = source.sprite[static_cast<std::size_t>(y * kWidth + x)];
                if (sprite >= 0) break;
              }
              priority = sprite >= 0 ? (console.bus().sprite_memory()[engine * 0x400 + sprite * 8 + 5] >> 2) & 3 : 0;
            }
            if (unread_over(priority, layer)) { ++why[2]; continue; }
            // In the windows: all of it where its layer shows.
            {
              const int x1 = std::clamp(r.run.left, 0, kWidth - 1), x2 = std::clamp(r.run.right - 1, 0, kWidth - 1);
              const int y1 = std::clamp(top, 0, kHeight - 1), y2 = std::clamp(top + cell - 1, 0, kHeight - 1);
              const unsigned bit = 1u << layer;
              if ((e.shown_at(x1, y1) & e.shown_at(x2, y1) & e.shown_at(x1, y2) & e.shown_at(x2, y2) & bit) == 0) {
                ++why[5];
                continue;
              }
            }
            int pixels = 0, covered = 0;
            for (int y = std::max(0, r.run.top - 1); y < std::min(kRows, r.run.top + cell + 2); ++y)
              for (int x = std::max(0, r.run.left - 2); x < std::min(kWidth, r.run.right + 2); ++x) {
                const std::size_t i = static_cast<std::size_t>(y * kWidth + x);
                if (owner[i] != t + 1) continue;
                ++pixels;
                bool over = false;
                for (int other = 0; other < kSources && !over; ++other) {
                  const Source& o = sources[static_cast<std::size_t>(other)];
                  if (other == layer || !o.on || o.picture.empty() || o.picture[i] == 0) continue;
                  // Sprites are over backgrounds of their priority; of
                  // backgrounds of one priority the lower number is on top.
                  const int p = other == kSprites ? o.sprite_priority[i] : o.priority;
                  over = layer == kSprites ? (other != kSprites && p < priority)
                                           : (p < priority || (p == priority && (other == kSprites || other < layer)));
                }
                covered += over;
              }
            if (pixels == 0 || covered * 100 > kMostCovered * pixels) { ++why[3]; continue; }
            ++why[4];
            shown[t] = true;
            Text text;
            text.text = r.run.text;
            if (has_alike(alike_, text.text)) {
              // A bubble's run (a message) is looked for in all of memory, once
              // a frame at most; a menu's near the last only.
              const bool everywhere = anywhere && r.font == 0;
              if (everywhere && told_.find(text.text) == told_.end()) anywhere = false;
              tell_alike(console, text.text, everywhere, r.font != 0);
            }
            text.left = r.run.left;
            text.right = r.run.right;
            text.top = top;
            text.font = r.font;
            text.colour = colour_of(static_cast<std::uint16_t>(r.ink), alpha);
            text.outline = r.outline != 0 ? colour_of(r.outline, alpha) : 0;
            text.around = r.around;
            text.on_top = on_top;
            text.digits = all_digits(r.run.text);
            text.engine = engine;
            text.layer = layer;
            if (plan != nullptr) {
              if (layer == kSprites) {
                text.dx = sprite >= 0 ? plan->sprite_dx[static_cast<std::size_t>(sprite)] : 0;
              } else {
                const int y = top + cell / 2;
                for (unsigned a = 0; a < plan->area_count; ++a) {
                  const nds::HudPlan::Area& area = plan->areas[a];
                  if ((area.layers & (1u << layer)) != 0 && y >= area.y0 && y < area.y1 && text.left >= area.x0 &&
                      text.left < area.x1)
                    text.dx = area.dx;
                }
              }
            }
            found.texts.push_back(std::move(text));
          }
          for (const gfx::ReadUnderline& l : source.read.underlines) {
            if (l.text >= shown.size() || !shown[l.text]) continue;
            Line line;
            line.left = l.left;
            line.right = l.right;
            line.y = l.y - kMargin;
            line.colour = colour_of(l.ink, alpha);
            line.on_top = on_top;
            line.engine = engine;
            line.layer = layer;
            for (const Text& t : found.texts)
              if (t.engine == engine && t.layer == layer && line.y >= t.top && line.right > t.left && line.left < t.right)
                line.dx = t.dx;
            found.underlines.push_back(line);
          }
          // The pixels of the texts drawn anew, left out.
          for (int y = 0; y < kHeight; ++y)
            for (int x = 0; x < kWidth; ++x) {
              const std::uint16_t o = owner[static_cast<std::size_t>((y + kMargin) * kWidth + x)];
              if (o == 0 || !shown[o - 1u]) continue;
              if (mask.empty()) mask.assign(nds::DisplayEngine::kHiddenSize, 0);
              mask[(static_cast<std::size_t>(y) * nds::DisplayEngine::kHiddenLayers + static_cast<std::size_t>(layer)) *
                       nds::DisplayEngine::kHiddenWords +
                   static_cast<std::size_t>(x) / 32] |= 1u << (x % 32);
            }
        }
        if (debug && frames_ % 20 == 0) {
          int bits = 0;
          for (std::uint32_t w : mask) bits += std::popcount(w);
          std::string texts = ", layers";
          for (int l = 0; l < kSources; ++l)
            texts += " " + std::to_string(sources[static_cast<std::size_t>(l)].on) + "/" +
                     std::to_string(sources[static_cast<std::size_t>(l)].read.texts.size()) + "/" +
                     std::to_string(std::count_if(sources[static_cast<std::size_t>(l)].picture.begin(),
                                                  sources[static_cast<std::size_t>(l)].picture.end(),
                                                  [](std::uint16_t v) { return v != 0; })) +
                     (l < 4 ? "/" + std::to_string(e.background_control(static_cast<unsigned>(l))) : std::string());
          texts += ", control " + std::to_string(control);
          for (const Text& t : found.texts)
            if (t.engine == engine) {
              char c[32];
              std::snprintf(c, sizeof c, " %08X/%08X", t.colour, t.outline);
              texts += " [" + std::to_string(t.layer) + ":" + utf8(t.text) + c + "]";
            }
          log::info("game", "HD text engine " + std::to_string(engine) + " frame " + std::to_string(frames_) +
                                ": effect skips " + std::to_string(why[0]) + ", off " + std::to_string(why[1]) + ", under " +
                                std::to_string(why[2]) + ", covered " + std::to_string(why[3]) + ", drawn " +
                                std::to_string(why[4]) + ", hidden pixels " + std::to_string(bits) + ", hiding " +
                                std::to_string(e.hiding()) + ", outside windows " + std::to_string(why[5]) + ", blend " + std::to_string(blend & 0xFFFF) +
                                ", bldy " + std::to_string(e.blend_brightness()) + ", master " + std::to_string(brightness) + texts);
        }
        hidden[static_cast<std::size_t>(engine)] = std::move(mask);
      }
    } else {
      for (auto& engine : sources_)
        for (Source& s : engine) s = Source{};
    }
    found_ = found;
  }
  for (int engine = 0; engine < 2; ++engine) {
    nds::DisplayEngine& e = engine == 0 ? display.main_engine() : display.second_engine();
    if (hidden[static_cast<std::size_t>(engine)] != e.hidden_pixels()) e.set_hidden_pixels(hidden[static_cast<std::size_t>(engine)]);
    if (e.hidden_backgrounds() != 0) e.set_hidden_backgrounds(0);
  }
}

void HdText::tell_alike(nds::Console& console, std::u32string& text, bool anywhere, bool once) {
  constexpr std::uint32_t kFrom = 0x02000000, kTo = 0x02400000, kNear = 0x2000;
  if (const auto t = told_.find(text); t != told_.end()) {
    text = t->second;
    return;
  }
  auto& bus = console.bus();
  const std::u32string want = text;
  const auto unit = [&](std::uint32_t at) {
    const std::uint32_t w = bus.read32(at & ~3u);
    return static_cast<char32_t>((at & 2) != 0 ? w >> 16 : w & 0xFFFF);
  };
  const auto matches = [&](std::uint32_t at) {
    for (std::size_t i = 0; i < want.size(); ++i)
      if (!alike(alike_, want[i], unit(at + 2 * static_cast<std::uint32_t>(i)))) return false;
    return true;
  };
  std::uint32_t found_at = 0;
  // Near the last one first (a message goes on where it was), then all of
  // main memory.
  const std::uint32_t near_from = told_at_ > kFrom + kNear ? told_at_ - kNear : kFrom;
  for (std::uint32_t at = near_from; told_at_ != 0 && at < std::min(kTo, told_at_ + kNear) && found_at == 0; at += 2)
    if (matches(at)) found_at = at;
  for (std::uint32_t at = kFrom; anywhere && found_at == 0 && at < kTo; at += 4) {
    const std::uint32_t w = bus.read32(at);
    for (std::uint32_t half = 0; half < 2 && found_at == 0; ++half) {
      const char32_t first = static_cast<char32_t>(half != 0 ? w >> 16 : w & 0xFFFF);
      if (alike(alike_, want[0], first) && matches(at + 2 * half)) found_at = at + 2 * half;
    }
  }
  if (found_at == 0) {
    // Not there (or not looked for everywhere): as read, kept so once
    // looked for everywhere.
    if (anywhere || once) told_.emplace(want, want);
    return;
  }
  std::u32string read;
  for (std::size_t i = 0; i < want.size(); ++i) read += unit(found_at + 2 * static_cast<std::uint32_t>(i));
  if (told_.size() > 512) told_.clear();
  told_.emplace(want, read);
  told_at_ = found_at;
  text = read;
}

void HdText::draw(SDL_Renderer* renderer, const gfx::ScreenLayout& screens) {
  Found found;
  std::vector<FontMetrics> metrics;
  {
    const std::lock_guard<std::mutex> lock(mutex_);
    found = found_;
    metrics = metrics_;
  }
  // The renderer's pixels to ImGui's (the window's).
  float ax = 0, ay = 0, bx = 1, by = 1;
  SDL_RenderCoordinatesToWindow(renderer, 0, 0, &ax, &ay);
  SDL_RenderCoordinatesToWindow(renderer, 1000, 1000, &bx, &by);
  const float k = (bx - ax) / 1000.0f;
  for (int screen = 0; screen < 2; ++screen) {
    const gfx::Rect& r = screen == 0 ? screens.top : screens.bottom;
    scales_[static_cast<std::size_t>(screen)].store(r.h > 0 ? static_cast<float>(r.h / kHeight) * k : 0.0f,
                                                    std::memory_order_relaxed);
  }
  if (found.texts.empty() || font_ == nullptr || metrics.empty()) return;
  ImDrawList* d = ImGui::GetBackgroundDrawList();
  const std::string utf8_sample = utf8(std::u32string(kSample));
  for (int screen = 0; screen < 2; ++screen) {
    const bool top_screen = screen == 0;
    const gfx::Rect& r = top_screen ? screens.top : screens.bottom;
    const bool wide = top_screen ? screens.top_wide : screens.bottom_wide;
    if (r.w <= 0 || r.h <= 0) continue;
    const double s = r.h / kHeight;
    const double x0 = r.x + (wide ? (r.w - kWidth * s) / 2 : 0);
    const float px = static_cast<float>(s) * k;  // A DS pixel, in the window's.
    const auto window_x = [&](double x) { return static_cast<float>(x0 + x * s) * k + ax; };
    d->PushClipRect(ImVec2(static_cast<float>(r.x) * k + ax, static_cast<float>(r.y) * k + ay),
                    ImVec2(static_cast<float>(r.x + r.w) * k + ax, static_cast<float>(r.y + r.h) * k + ay), true);
    // One size for each font, as wide as the DS font sets the sample: a size
    // of each run's own would change as a message is written letter by
    // letter, and the letters would wobble.
    std::vector<float> sizes(metrics.size());
    for (std::size_t f = 0; f < metrics.size(); ++f) {
      const float base = static_cast<float>(metrics[f].cell_height * s) * k;
      const float measured = font_->CalcTextSizeA(base, FLT_MAX, 0, utf8_sample.c_str()).x;
      sizes[f] = measured > 0 && metrics[f].sample > 0
                     ? std::clamp(base * static_cast<float>(metrics[f].sample * s) * k / measured, base * 0.8f, base * 1.5f)
                     : base;
    }
    std::vector<std::size_t> order;
    for (std::size_t i = 0; i < found.texts.size(); ++i)
      if (found.texts[i].on_top == top_screen) order.push_back(i);
    std::sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
      const Text &ta = found.texts[a], &tb = found.texts[b];
      if (ta.engine != tb.engine || ta.layer != tb.layer) return ta.engine * 8 + ta.layer < tb.engine * 8 + tb.layer;
      if (std::abs(ta.top - tb.top) > 2) return ta.top < tb.top;
      return ta.left < tb.left;
    });
    std::vector<float> at(found.texts.size()), width(found.texts.size()), size_of(found.texts.size());
    const Text* before = nullptr;
    float before_end = 0;
    for (std::size_t i : order) {
      const Text& t = found.texts[i];
      const FontMetrics& m = metrics[static_cast<std::size_t>(t.font)];
      const std::string text = utf8(t.text);
      float size = sizes[static_cast<std::size_t>(t.font)];
      float w = font_->CalcTextSizeA(size, FLT_MAX, 0, text.c_str()).x;
      // No wider than on the DS by more than a little: the columns of a
      // menu stay apart (not a character or two: a "1" is a pixel wide).
      const float ds_width = static_cast<float>(t.right - t.left) * px;
      if (t.text.size() > 2 && w > ds_width * 1.12f + px && w > 0) {
        size *= (ds_width * 1.12f + px) / w;
        w = font_->CalcTextSizeA(size, FLT_MAX, 0, text.c_str()).x;
      }
      float x = window_x(t.left + t.dx);
      // A number ends where it ended (the game sets numbers to the right).
      if (t.digits) x = window_x(t.right + t.dx) - w;
      // Runs on one line that follow each other closely in another colour (a
      // highlighted word within its sentence) are set one after the other, the DS gap
      // between them kept: else the HD font, a little narrower or wider
      // than the DS one, would leave a hole before the word or run into it.
      // Of one colour they are apart by more than a space (a menu's columns:
      // the finder keeps a sentence's words in one run), and stay where they are.
      if (before != nullptr && !t.digits && before->engine == t.engine && before->layer == t.layer &&
          before->colour != t.colour &&
          std::abs(t.top - before->top) <= 2 && t.left >= before->right && t.left - before->right <= m.space + 6)
        x = before_end + static_cast<float>(t.left - before->right) * px;
      const float ascent = font_->GetFontBaked(size)->Ascent;
      const float y = static_cast<float>(r.y + (t.top + m.baseline) * s) * k + ay - ascent;
      // The outline 0.8 of a DS pixel off, but no more than a stroke of the
      // HD letters is thick: on a small screen it would cover them.
      const bool tiny = size < kSmallText;
      if (t.outline != 0) {
        const float o = std::min(px * 0.8f, size * 0.09f);
        for (std::size_t n = 0; n < gfx::TextReader::kAround.size(); ++n)
          if ((t.around & (1u << n)) != 0)
            d->AddText(font_, size,
                       ImVec2(x + static_cast<float>(gfx::TextReader::kAround[n][0]) * o,
                              y + static_cast<float>(gfx::TextReader::kAround[n][1]) * o),
                       t.outline, text.c_str());
      }
      d->AddText(font_, size, ImVec2(x, y), t.colour, text.c_str());
      // Small letters drawn twice, half a pixel apart, to keep their ink as
      // bright as the DS's.
      if (tiny) d->AddText(font_, size, ImVec2(x + 0.5f, y), t.colour, text.c_str());
      at[i] = x;
      width[i] = w;
      size_of[i] = size;
      before = &t;
      before_end = x + w;
    }
    // The underlines, a DS pixel high, under the word they belong to and as
    // wide as it is drawn here.
    for (const Line& l : found.underlines) {
      if (l.on_top != top_screen) continue;
      float from = window_x(l.left + l.dx), to = window_x(l.right + l.dx);
      for (std::size_t i : order) {
        const Text& t = found.texts[i];
        if (t.engine != l.engine || t.layer != l.layer || t.colour != l.colour || l.y < t.top ||
            l.y > t.top + metrics[static_cast<std::size_t>(t.font)].cell_height + 1 || t.right <= l.left ||
            t.left >= l.right)
          continue;
        from = at[i] - static_cast<float>(std::max(0, t.left - l.left)) * px;
        to = at[i] + width[i] + static_cast<float>(std::max(0, std::min(l.right - t.right, 2))) * px;
        break;
      }
      const float top = static_cast<float>(r.y + l.y * s) * k + ay;
      d->AddRectFilled(ImVec2(from, top), ImVec2(to, top + px), l.colour);
    }
    d->PopClipRect();
  }
}

}  // namespace bd::app
