// HD text (Silver Dawn; docs/HD_TEXT.md): the game's text drawn again at
// the window's resolution in M PLUS 1p (third_party/mplus1p), in place of
// the DS's small letters: the speech bubbles, the menus, the shops and the
// battles, on both screens.
//
// Golden Sun: Dark Dawn draws its text into the tiles of its 2D
// backgrounds (16 colours) and into sprites (a menu's labels, its bar of
// help), with the fonts data/font/kiaro1212.dat (bubbles, names of places),
// kiaro1010.dat (the bar at a menu's foot) and kiaro0808.dat (names,
// numbers, lists), in one ink colour of the palette with an outline or a
// shadow of another. As each picture begins (emulation thread, the game's
// vertical blank done) each tiled background
// and the sprites of both engines are read from video memory as a picture
// of palette indexes, where they changed, and the text found in it
// (gfx/text_reader.h). The pixels of the text found (its ink, its outline,
// its underline) are left out of the picture
// (nds::DisplayEngine::set_hidden_pixels): the rest of the layer, its
// frames, bars and icons, stays as the game drew it. The main thread draws
// the text found, each run in its colours where it began on the DS (a
// number where it ended), on its font's baseline, at the size that sets
// ordinary text as wide as that font does.
//
// Where it cannot be sure the text shows as the game has it (a window of
// the engine on, a layer over it, a colour effect on it, letters the HD
// font has no match for), the DS's picture is left as it is.
#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include <SDL3/SDL.h>

#include "gfx/screen_layout.h"
#include "gfx/text_reader.h"
#include "imgui.h"

namespace bd::rom {
class Rom;
}
namespace bd::nds {
class Console;
}

namespace bd::app {

class HdText {
 public:
  // The fonts, the largest first (gfx::TextReader tries them so).
  static constexpr std::array<const char*, 3> kFontPaths{"data/font/kiaro1212.dat", "data/font/kiaro1010.dat",
                                                          "data/font/kiaro0808.dat"};
  static constexpr int kSources = 5;  // Backgrounds 0 to 3, the sprites.
  static constexpr int kSprites = 4;
  // Rows read above and below the screen: a line cut by the screen's edge
  // (a bar of help at its foot) is read whole.
  static constexpr int kMargin = 16;
  static constexpr int kWidth = 256, kHeight = 192, kRows = kHeight + 2 * kMargin;
  // A text over which sprites lie on more than this share of its pixels
  // (hundredths) is not drawn anew (a window over it).
  static constexpr int kMostCovered = 25;
  // At least so many frames apart, all is read again, changed or not.
  static constexpr int kRecheck = 60;
  // A screen shown smaller than this (window pixels a DS pixel) keeps the
  // DS's letters: so small, its pixel font reads better than letters drawn
  // anew.
  static constexpr float kLeastScale = 2.0f;
  // A size (window pixels) under which letters are drawn bolder.
  static constexpr float kSmallText = 15.0f;

  HdText();
  ~HdText();

  // The game's fonts, from the ROM (main thread; before frames are run, or between them).
  void load(const rom::Rom& rom);

  // Once a frame on the emulation thread, as the picture begins (its first
  // line): `on` the setting.
  void frame(nds::Console& console, bool on);

  // Adds the font to ImGui's (main thread, outside an ImGui frame).
  void prepare();
  // Draws the text found (main thread), in the current ImGui frame, over
  // the screens as laid out (in the renderer's pixels).
  void draw(SDL_Renderer* renderer, const gfx::ScreenLayout& screens);

 private:
  // A layer as last read: what it was made of, and what was found in it.
  struct Source {
    std::uint64_t key = 0;      // Its registers and the writes to its memory.
    std::uint64_t content = 0;  // The picture read.
    bool on = false;            // Read this frame (shown, tiled, 16 colours).
    int priority = 0;           // A background's.
    std::vector<std::uint16_t> picture;  // kWidth by kRows.
    std::vector<std::uint8_t> sprite;    // The sprites': which sprite is at each pixel (255 none).
    std::vector<std::uint8_t> sprite_priority;
    gfx::ReadPicture read;
  };
  // A text to draw, in DS pixels of its screen.
  struct Text {
    std::u32string text;
    int left = 0, right = 0, top = 0;
    int font = 0;
    ImU32 colour = IM_COL32_BLACK, outline = 0;
    std::uint8_t around = 0;
    int dx = 0;  // The widescreen HUD's move.
    bool on_top = true;
    bool digits = false;  // A number: set where it ends.
    int engine = 0, layer = 0;
  };
  struct Line {
    int left = 0, right = 0, y = 0, dx = 0;
    ImU32 colour = IM_COL32_BLACK;
    bool on_top = true;
    int engine = 0, layer = 0;
  };
  struct Found {
    std::vector<Text> texts;
    std::vector<Line> underlines;
  };

  void read_background(nds::Console& console, int engine, unsigned n, Source& source);
  void read_sprites(nds::Console& console, int engine, Source& source);
  // Letters a font draws alike (I and l, x and ×: TextFinder::alike())
  // told apart by the message
  // itself: the run looked for in main memory, where the game keeps its
  // texts (UTF-16); near where the last was found, and (`anywhere`) all of
  // it. What was read so is kept by the run; and, looked for everywhere or
  // `once`, what was not found, as it was read.
  void tell_alike(nds::Console& console, std::u32string& text, bool anywhere, bool once);

  std::mutex mutex_;  // found_, fonts.
  std::vector<std::unique_ptr<gfx::TextFinder>> finders_;
  std::unique_ptr<gfx::TextReader> reader_;
  struct FontMetrics {
    int baseline = 11, cell_height = 12;
    int sample = 0;  // How wide the DS font sets kSample (DS pixels).
    int space = 4;
  };
  std::vector<FontMetrics> metrics_;
  // A sample of ordinary text: the HD text's size for a font is the one
  // that sets it as wide as that font does.
  static constexpr const char32_t* kSample = U"Sie sagten, dass es hier ganz in der Naehe sei, oder?";
  Found found_;
  // The emulation thread's.
  std::array<std::array<Source, kSources>, 2> sources_{};
  std::array<std::vector<std::uint32_t>, 2> hidden_;  // What each engine leaves out.
  std::uint64_t frames_ = 0;
  std::vector<std::u32string> alike_;  // The fonts' groups of characters drawn alike.
  std::unordered_map<std::u32string, std::u32string> told_;
  std::uint32_t told_at_ = 0;
  ImFont* font_ = nullptr;  // M PLUS 1p, added to ImGui's atlas when first drawn.
  // How large each screen (0 the top) was last shown, window pixels a DS
  // pixel (draw(), for frame()).
  std::array<std::atomic<float>, 2> scales_{};
};

}  // namespace bd::app
