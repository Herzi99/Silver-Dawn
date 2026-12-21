// HD text (Silver Dawn; docs/HD_TEXT.md): the game's speech bubbles drawn
// again at the window's resolution in M PLUS 1p (third_party/mplus1p), in
// place of the DS's 12-pixel letters.
//
// Golden Sun: Dark Dawn draws a bubble's text into the tiles of the main
// engine's background 1 (16 colours; the bubble itself is 3D), in one ink
// colour of its palette, with the font data/font/kiaro1212.dat. Each frame
// (emulation thread) that layer is read from video memory as a picture of
// each of its colours (the ink, a highlighted word's red), and the text found in it
// (gfx/text_finder.h). Where text is found the layer is left out of the
// picture (nds::DisplayEngine::set_hidden_backgrounds), and the main thread
// draws the text found, each run in its colour where it began on the DS, on
// the font's baseline, at one size: the one that sets ordinary text as wide
// as the DS font does. The layer is read again only when its
// map, its tiles or its scroll changed.
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include <SDL3/SDL.h>

#include "gfx/screen_layout.h"
#include "gfx/text_finder.h"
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
  static constexpr unsigned kLayer = 1;  // The main engine's background that holds the text.
  static constexpr const char* kFontPath = "data/font/kiaro1212.dat";
  // The colours looked at for text: those with this many pixels at least,
  // the most used first, so many.
  static constexpr int kLeastInk = 12;
  static constexpr std::size_t kMostColours = 6;
  static constexpr int kLeastUnderline = 10;

  HdText();
  ~HdText();

  // The game's font, from the ROM (main thread; before frames are run, or between them).
  void load(const rom::Rom& rom);

  // Once a frame on the emulation thread: `on` the setting.
  void frame(nds::Console& console, bool on);

  // Adds the font to ImGui's (main thread, outside an ImGui frame).
  void prepare();
  // Draws the text found (main thread), in the current ImGui frame, over
  // the screens as laid out (in the renderer's pixels).
  void draw(SDL_Renderer* renderer, const gfx::ScreenLayout& screens);

 private:
  struct Found {
    std::vector<gfx::TextRun> runs;
    std::vector<ImU32> colours;  // Each run's: the colour it was drawn in.
    // Underlines (a highlighted word's, for the encyclopedia): a row of a
    // colour's pixels kLeastUnderline long or more, taken out before the
    // letters are looked for and drawn again with them.
    struct Line {
      int left = 0, right = 0, y = 0;
      ImU32 colour = IM_COL32_BLACK;
    };
    std::vector<Line> underlines;
    bool on_top = true;  // On the top screen (else the touch screen).
  };
  bool read_layer(nds::Console& console, std::vector<std::uint8_t>& indexes, std::array<std::uint16_t, 256>& palette);

  std::mutex mutex_;  // finder_ and found_.
  std::unique_ptr<gfx::TextFinder> finder_;
  int baseline_ = 11, cell_height_ = 12;
  // A sample of ordinary text, and how wide the DS font sets it (in DS
  // pixels): the HD text's size is the one that sets it as wide.
  static constexpr const char32_t* kSample = U"Sie sagten, dass es hier ganz in der Naehe sei, oder?";
  int ds_sample_ = 0;
  Found found_;
  // The emulation thread's: what the layer was made of when last read.
  std::uint64_t seen_ = 0, detected_ = 0;  // The layer read now, and the one whose text is in last_.
  bool hidden_ = false;
  Found last_;
  // Letters the font draws alike (I and l, the quotes) told apart by the
  // message itself: the run looked for in main memory, where the game keeps
  // its texts (UTF-16), once the layer has stood still for a frame; near
  // where the last was found first. What was read so is kept by the run.
  void tell_alike(nds::Console& console, Found& found, bool still);
  std::unordered_map<std::u32string, std::u32string> told_;
  std::uint32_t told_at_ = 0;
  std::uint64_t still_seen_ = 0;  // The layer as last seen, to tell when it stood still.
  bool told_still_ = false;
  ImFont* font_ = nullptr;  // M PLUS 1p, added to ImGui's atlas when first drawn.
};

}  // namespace bd::app
