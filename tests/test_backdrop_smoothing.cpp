// Smoothed backgrounds (nds/backdrop_smoothing.h): the scaler, which
// textures count as backgrounds, and the smoother's thread.
#include <cstdint>
#include <memory>
#include <vector>

#include "nds/backdrop_smoothing.h"
#include "test.h"

namespace {

namespace backdrop = bd::nds::backdrop;
using u32 = std::uint32_t;

constexpr u32 kOpaque = 0xFF000000u;
constexpr u32 kRed = kOpaque | 0x0000FF, kBlue = kOpaque | 0xFF0000;

}  // namespace

TEST(backdrop_upscale_is_four_times_as_large) {
  const std::vector<u32> texture(8 * 4, kRed);
  const std::vector<u32> made = backdrop::upscale(texture, 8, 4);
  REQUIRE(made.size() == std::size_t{8 * 4 * 16});
  // One colour stays that colour.
  for (u32 p : made) CHECK(p == kRed);
  CHECK(backdrop::upscale(texture, 4, 4).empty());  // Not the size it says.
}

TEST(backdrop_upscale_keeps_alpha_and_does_not_mix_in_undrawn_texels) {
  // Left half red, right half not drawn.
  std::vector<u32> texture(8 * 8);
  for (int y = 0; y < 8; ++y)
    for (int x = 0; x < 8; ++x) texture[static_cast<std::size_t>(y * 8 + x)] = x < 4 ? kRed : 0x00FFFFFFu;
  const std::vector<u32> made = backdrop::upscale(texture, 8, 8);
  REQUIRE(made.size() == std::size_t{32 * 32});
  for (int y = 0; y < 32; ++y) {
    for (int x = 0; x < 32; ++x) {
      const u32 p = made[static_cast<std::size_t>(y * 32 + x)];
      if (x < 16) CHECK(p == kRed);
      else CHECK((p >> 24) == 0);
    }
  }
}

TEST(backdrop_upscale_rounds_a_diagonal_edge) {
  // A staircase: red below the diagonal, blue above. Doubled with edges
  // kept, the pixel of a red texel at the step's corner turns blue, where
  // plain enlarging would leave it red.
  std::vector<u32> texture(8 * 8);
  for (int y = 0; y < 8; ++y)
    for (int x = 0; x < 8; ++x) texture[static_cast<std::size_t>(y * 8 + x)] = x > y ? kBlue : kRed;
  const std::vector<u32> made = backdrop::upscale(texture, 8, 8);
  REQUIRE(made.size() == std::size_t{32 * 32});
  // Texel (3, 3) is red, with blue above and to the right of it: its top
  // right pixel is mostly blue.
  const u32 corner = made[static_cast<std::size_t>(3 * 4 * 32 + 3 * 4 + 3)];
  CHECK(((corner >> 16) & 0xFF) > (corner & 0xFF));
  // Its bottom left stays red.
  const u32 inside = made[static_cast<std::size_t>((3 * 4 + 3) * 32 + 3 * 4)];
  CHECK((inside & 0xFF) > ((inside >> 16) & 0xFF));
}

TEST(backdrop_detection_takes_repeated_or_magnified_textures) {
  // A sky: the whole screen, its 128 by 128 picture shown more than twice.
  CHECK(backdrop::looks_like_backdrop({backdrop::kScreen, 2.3 * 128 * 128}, 128, 128));
  // Ground of small tiles, repeated many times over most of the screen.
  CHECK(backdrop::looks_like_backdrop({0.9 * backdrop::kScreen, 18.0 * 64 * 64}, 64, 64));
  // A panorama close to the camera: half the screen, eight pixels a texel.
  CHECK(backdrop::looks_like_backdrop({0.5 * backdrop::kScreen, 0.5 * backdrop::kScreen / 8}, 256, 256));
  // A figure: its texture once, a quarter of the screen, under a pixel a texel.
  CHECK(!backdrop::looks_like_backdrop({0.23 * backdrop::kScreen, 1.0 * 128 * 128}, 128, 128));
  // Small textures and tiny uses are not.
  CHECK(!backdrop::looks_like_backdrop({backdrop::kScreen, 1000.0}, 8, 8));
  CHECK(!backdrop::looks_like_backdrop({100.0, 10.0}, 128, 128));
  CHECK(!backdrop::looks_like_backdrop({}, 128, 128));
}

TEST(backdrop_smoother_makes_each_picture_once_and_keeps_within_its_limit) {
  // Room for one 16 by 16 texture's picture (64 by 64 pixels, 16 KB).
  backdrop::BackdropSmoother smoother(64 * 64 * 4);
  auto a = std::make_shared<const std::vector<u32>>(16 * 16, kRed);
  auto b = std::make_shared<const std::vector<u32>>(16 * 16, kBlue);
  CHECK(smoother.find(1, 16, 16, a) == nullptr);  // Asked for: not yet made.
  smoother.wait();
  const auto made = smoother.find(1, 16, 16, a);
  REQUIRE(made != nullptr);
  CHECK(made->size() == std::size_t{64 * 64});
  CHECK(smoother.statistics().made == 1);
  CHECK(smoother.find(1, 16, 16, a) == made);  // Not made again.
  smoother.find(2, 16, 16, b);
  smoother.wait();
  CHECK(smoother.find(2, 16, 16, b) != nullptr);
  // The first went to make room; asked again, it is made again.
  CHECK(smoother.statistics().bytes == std::size_t{64 * 64 * 4});
  CHECK(smoother.find(1, 16, 16, a) == nullptr);
  smoother.wait();
  CHECK(smoother.find(1, 16, 16, a) != nullptr);
}
