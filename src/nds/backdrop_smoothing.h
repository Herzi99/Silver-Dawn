// Silver Dawn: smoothed backgrounds (Settings, Picture, "Smooth
// backgrounds"). Drawn by the graphics hardware at 12 times the DS's
// resolution, the game's skies, far landscapes, ground and the pictures
// round a battle show each texel as a large square, next to sharp models and
// text. Such textures are made larger here, on the player's computer and
// from their own ROM, while the game runs: four times as wide and high,
// smoothly but keeping the edges of drawn shapes (upscale()); the graphics hardware
// then mixes their texels (bilinear) where the game draws them. Nothing is
// made beforehand or kept on disk.
//
// Which textures: those a scene uses as a background (looks_like_backdrop):
// repeated over a large part of the screen (a sky, a field of clouds, the
// ground), or shown many times larger than the DS's own pixels (a panorama
// close to the camera). The figures' textures (the party, the people, the
// enemies) are used once over a smaller part of the screen, at about one
// texel to a pixel, and keep the setting "Textures in 3D scenes", as do the
// HUD and the menus drawn in 3D (polygons without perspective).
//
// The pictures behind the 3D scene that are 2D (a battle's sky and land, a
// field's far view: a background layer under the 3D layer) are smoothed
// where the screens are put together (app/shaders/compose.frag,
// backdrop()), between the DS's pixels; the layers over the 3D (text, the
// HUD, menus) stay sharp.
//
// The work is done on a thread of its own (BackdropSmoother), so that a
// scene comes in without a pause: the texture is drawn as it is until its
// larger picture is ready, a few frames later. What is made is kept by the
// texture's contents up to kMostBytes; past that, the longest unused goes.
#pragma once

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <vector>

namespace bd::nds::backdrop {

// How many times as wide and high a smoothed texture is.
inline constexpr int kScale = 4;

// `rgba` (red in the low byte, then green, blue, alpha; `width` by `height`
// texels, row after row) made kScale times as wide and high. The colours go
// smoothly from texel to texel (Catmull-Rom's cubic, of the texels that are
// drawn), but where flat areas of a drawn picture meet at a slant: there an
// edge-keeping doubling, twice (Scale2x, AdvMAME2x), turns its steps into a
// finer line. The alpha of each pixel is that of the texel it came from (or
// the doubling's). The texture is taken to repeat at its edges, as the
// game's backgrounds do.
std::vector<std::uint32_t> upscale(const std::vector<std::uint32_t>& rgba, int width, int height);

// How a scene uses one texture: summed over its polygons with perspective.
struct Use {
  double screen = 0;  // The DS pixels its polygons cover.
  double texels = 0;  // The texels they show (each time it repeats counted again).
};
// The DS's screen, in pixels.
inline constexpr double kScreen = 256.0 * 192.0;
// Whether a texture of `width` by `height` used so is a background: shown
// over more than kTiledCover of the screen, with its picture repeated more
// than kTiled times; or over more than kMagnifiedCover of it, at more than
// kMagnified DS pixels a texel. Textures of fewer than kSmallest texels
// (dots, gradients, small effects) are not.
inline constexpr double kTiled = 1.6, kTiledCover = 0.05;
inline constexpr double kMagnified = 2.5, kMagnifiedCover = 0.02;
inline constexpr int kSmallest = 32 * 32;
bool looks_like_backdrop(const Use& use, int width, int height);

// Makes the larger pictures on a thread of its own. Safe from any thread.
class BackdropSmoother {
 public:
  static constexpr std::size_t kMostBytes = std::size_t{192} << 20;
  explicit BackdropSmoother(std::size_t most_bytes = kMostBytes) : most_bytes_(most_bytes) {}
  BackdropSmoother(const BackdropSmoother&) = delete;
  BackdropSmoother& operator=(const BackdropSmoother&) = delete;
  ~BackdropSmoother();

  // The larger picture of the texture named `hash` (its contents: `width`
  // by `height` texels, `pixels`), kScale times as wide and high, once it
  // is made; until then null, and it is made (once).
  std::shared_ptr<const std::vector<std::uint32_t>> find(std::uint64_t hash, int width, int height,
                                                         const std::shared_ptr<const std::vector<std::uint32_t>>& pixels);
  // Waits until every picture asked for is made (for tests).
  void wait();

  struct Statistics {
    std::size_t made = 0;        // Pictures made.
    std::size_t bytes = 0;       // Kept now.
    std::uint64_t nanoseconds = 0;  // Spent making them.
  };
  Statistics statistics();

 private:
  struct Entry {
    std::shared_ptr<const std::vector<std::uint32_t>> made;  // Null while it is being made.
    std::uint64_t last_used = 0;
  };
  struct Job {
    std::uint64_t hash = 0;
    int width = 0, height = 0;
    std::shared_ptr<const std::vector<std::uint32_t>> pixels;
  };
  void run();
  void trim();  // Under the mutex.

  std::size_t most_bytes_;
  std::mutex mutex_;
  std::condition_variable wake_, done_;
  std::deque<Job> jobs_;
  bool busy_ = false, stop_ = false;
  std::thread thread_;
  std::unordered_map<std::uint64_t, Entry> entries_;
  std::uint64_t uses_ = 0;
  Statistics statistics_;
};

}  // namespace bd::nds::backdrop
