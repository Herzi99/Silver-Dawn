#include "gfx/pixel_art_scale.h"

#include <algorithm>
#include <cmath>

namespace bd::gfx::pixel_art {

namespace {

// A colour as compared: luma and the two colour differences (BT.601), and
// alpha, each 0 to 255.
struct Key {
  float y = 0, u = 0, v = 0, a = 0;
};

Key key_of(std::uint32_t c) {
  const float r = static_cast<float>(c & 0xFF), g = static_cast<float>(c >> 8 & 0xFF),
              b = static_cast<float>(c >> 16 & 0xFF), a = static_cast<float>(c >> 24);
  return {0.299f * r + 0.587f * g + 0.114f * b, -0.169f * r - 0.331f * g + 0.5f * b,
          0.5f * r - 0.419f * g - 0.081f * b, a};
}

// xBR's weights: luma 48, the colour differences 7 and 6; here as parts of
// the luma's.
float apart(const Key& p, const Key& q) {
  return std::fabs(p.y - q.y) + 7.0f / 48.0f * std::fabs(p.u - q.u) + 6.0f / 48.0f * std::fabs(p.v - q.v) +
         std::fabs(p.a - q.a);
}

// One corner's edges. `apart(i1, j1, i2, j2)` gives how different two of
// the pixel's neighbours are, as if the corner were its bottom right (i
// across, j down; the pixel itself 0, 0).
template <typename Apart>
std::uint32_t corner_edges(const Apart& d) {
  // E (0, 0); B above, C above right, D left, F right, G below left, H
  // below, I below right; F4 right of F, I4 right of I, H5 below H, I5
  // below I.
  const auto same = [&](int i1, int j1, int i2, int j2) { return d(i1, j1, i2, j2) < kSame; };
  if (same(0, 0, 1, 0) || same(0, 0, 0, 1)) return 0;
  // Along the diagonal across the corner (H to F) the pixels are alike,
  // more than along the one through it (E to I): an edge there.
  const float across = d(0, 0, 1, -1) + d(0, 0, -1, 1) + d(1, 1, 2, 0) + d(1, 1, 0, 2) + 4 * d(0, 1, 1, 0);
  const float through = d(0, 1, -1, 0) + d(0, 1, 1, 2) + d(1, 0, 2, 1) + d(1, 0, 0, -1) + 4 * d(0, 0, 1, 1);
  if (!(across < through)) return 0;
  // Not where it would round off a corner of a shape that has one (a
  // square's corner, the end of a line), unless the pixels around say it is
  // part of a longer diagonal.
  const bool ei = same(0, 0, 1, 1);
  const bool takes = (!same(1, 0, 0, -1) && !same(0, 1, -1, 0)) ||
                     (ei && !same(1, 0, 2, 1) && !same(0, 1, 1, 2)) || same(0, 0, -1, 1) || same(0, 0, 1, -1);
  if (!takes) return 0;
  // Nor the corner of a block two pixels or more each way whose two sides
  // go on straight past it (a box's, a window's): it stays square.
  if (same(0, 0, 0, -1) && same(0, 0, -1, 0) && same(0, 0, -1, -1) && same(1, 0, 1, -1) && same(0, 1, -1, 1)) return 0;
  std::uint32_t edges = kEdge45;
  const float fg = d(1, 0, -1, 1), hc = d(0, 1, 1, -1);
  if (2 * fg <= hc && !same(0, 0, -1, 1) && !same(-1, 0, -1, 1)) edges |= kShallow;
  if (fg >= 2 * hc && !same(0, 0, 1, -1) && !same(0, -1, 1, -1)) edges |= kSteep;
  if (d(0, 0, 1, 0) <= d(0, 0, 0, 1)) edges |= kTakesSide;
  return edges;
}

}  // namespace

float difference(std::uint32_t a, std::uint32_t b) { return apart(key_of(a), key_of(b)); }

std::vector<std::uint16_t> corners(const std::uint32_t* pixels, int width, int height) {
  std::vector<std::uint16_t> out(static_cast<std::size_t>(std::max(width, 0)) * static_cast<std::size_t>(std::max(height, 0)));
  if (out.empty()) return out;
  // The keys with a border of two pixels each way, the edge pixels going
  // on: no neighbour needs its place clamped.
  constexpr int kBorder = 2;
  const int across = width + 2 * kBorder;
  std::vector<Key> keys(static_cast<std::size_t>(across) * static_cast<std::size_t>(height + 2 * kBorder));
  for (int y = -kBorder; y < height + kBorder; ++y)
    for (int x = -kBorder; x < width + kBorder; ++x)
      keys[static_cast<std::size_t>((y + kBorder) * across + x + kBorder)] =
          key_of(pixels[static_cast<std::size_t>(std::clamp(y, 0, height - 1)) * static_cast<std::size_t>(width) +
                        static_cast<std::size_t>(std::clamp(x, 0, width - 1))]);
  for (int y = 0; y < height; ++y)
    for (int x = 0; x < width; ++x) {
      const Key* e = keys.data() + (y + kBorder) * across + x + kBorder;
      // Alike all round: no corner can have an edge.
      if (apart(*e, e[-1]) < kSame && apart(*e, e[1]) < kSame && apart(*e, e[-across]) < kSame &&
          apart(*e, e[across]) < kSame)
        continue;
      std::uint16_t all = 0;
      for (int c = 0; c < 4; ++c) {
        const int step_x = kCorners[c].x, step_y = kCorners[c].y * across;
        const std::uint32_t edges = corner_edges([&](int i1, int j1, int i2, int j2) {
          return apart(e[i1 * step_x + j1 * step_y], e[i2 * step_x + j2 * step_y]);
        });
        all = static_cast<std::uint16_t>(all | edges << (4 * c));
      }
      out[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)] = all;
    }
  return out;
}

std::vector<std::uint32_t> scaled(const std::uint32_t* pixels, int width, int height, int factor) {
  factor = std::clamp(factor, 1, 8);
  const std::size_t out_w = static_cast<std::size_t>(std::max(width, 0)) * static_cast<std::size_t>(factor);
  std::vector<std::uint32_t> out(out_w * static_cast<std::size_t>(std::max(height, 0)) * static_cast<std::size_t>(factor));
  if (out.empty()) return out;
  const std::vector<std::uint16_t> edges = corners(pixels, width, height);
  const auto pixel = [&](int x, int y) {
    return pixels[static_cast<std::size_t>(std::clamp(y, 0, height - 1)) * static_cast<std::size_t>(width) +
                  static_cast<std::size_t>(std::clamp(x, 0, width - 1))];
  };
  // For each corner, each set of its edges' lines and each output pixel of
  // a source pixel: the share past the lines (one output pixel wide), in
  // 256ths. The same for every pixel at this factor.
  const int n = factor * factor;
  std::vector<std::uint16_t> shares(static_cast<std::size_t>(4 * 8 * n));
  const float k = static_cast<float>(factor);
  const float kRoot2 = std::sqrt(2.0f), kRoot5_4 = std::sqrt(1.25f);
  for (int c = 0; c < 4; ++c)
    for (std::uint32_t lines = 0; lines < 8; ++lines)
      for (int b = 0; b < factor; ++b)
        for (int a = 0; a < factor; ++a) {
          // Where in the pixel (its middle 0, its edges -0.5 and 0.5), as
          // if the corner were its bottom right.
          const float u = ((static_cast<float>(a) + 0.5f) / k - 0.5f) * static_cast<float>(kCorners[c].x);
          const float v = ((static_cast<float>(b) + 0.5f) / k - 0.5f) * static_cast<float>(kCorners[c].y);
          float d = (u + v - 0.5f) / kRoot2;
          if (lines & kShallow) d = std::max(d, (v + 0.5f * u - 0.25f) / kRoot5_4);
          if (lines & kSteep) d = std::max(d, (u + 0.5f * v - 0.25f) / kRoot5_4);
          const float share = (lines & kEdge45) != 0 ? std::clamp(0.5f + d * k, 0.0f, 1.0f) : 0.0f;
          shares[static_cast<std::size_t>((c * 8 + static_cast<int>(lines)) * n + b * factor + a)] =
              static_cast<std::uint16_t>(std::lround(share * 256.0f));
        }
  const auto mixed = [](std::uint32_t p, std::uint32_t q, std::uint32_t t) {
    const std::uint32_t rb = ((p & 0x00FF00FFu) * (256 - t) + (q & 0x00FF00FFu) * t + 0x00800080u) >> 8 & 0x00FF00FFu;
    const std::uint32_t ga =
        (((p >> 8) & 0x00FF00FFu) * (256 - t) + ((q >> 8) & 0x00FF00FFu) * t + 0x00800080u) >> 8 & 0x00FF00FFu;
    return rb | ga << 8;
  };
  for (int y = 0; y < height; ++y)
    for (int x = 0; x < width; ++x) {
      const std::size_t i = static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x);
      const std::uint32_t e = pixels[i];
      std::uint32_t* first = out.data() + static_cast<std::size_t>(y * factor) * out_w + static_cast<std::size_t>(x * factor);
      const std::uint16_t all = edges[i];
      if (all == 0) {
        for (int b = 0; b < factor; ++b) std::fill(first + static_cast<std::size_t>(b) * out_w, first + static_cast<std::size_t>(b) * out_w + factor, e);
        continue;
      }
      // The corners with an edge: their shares, and the colour past it.
      const std::uint16_t* share_of[4];
      std::uint32_t past[4];
      int count = 0;
      for (int c = 0; c < 4; ++c) {
        const std::uint32_t bits = all >> (4 * c) & 0xF;
        if ((bits & kEdge45) == 0) continue;
        share_of[count] = shares.data() + static_cast<std::size_t>((c * 8 + static_cast<int>(bits & 7)) * n);
        past[count] = (bits & kTakesSide) ? pixel(x + kCorners[c].x, y) : pixel(x, y + kCorners[c].y);
        ++count;
      }
      for (int b = 0; b < factor; ++b) {
        std::uint32_t* row = first + static_cast<std::size_t>(b) * out_w;
        for (int a = 0; a < factor; ++a) {
          const int at = b * factor + a;
          std::uint32_t best = 0, colour = e;
          for (int c = 0; c < count; ++c) {
            const std::uint32_t share = share_of[c][at];
            if (share == 0) continue;
            if (share > best) {
              best = share;
              colour = past[c];
            } else if (share == best) {
              // As far past two corners' edges: half of each, so that a
              // picture the same mirrored stays so.
              colour = mixed(colour, past[c], 128);
            }
          }
          row[a] = best != 0 ? mixed(e, colour, best) : e;
        }
      }
    }
  return out;
}

}  // namespace bd::gfx::pixel_art
