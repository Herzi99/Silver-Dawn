#include "nds/backdrop_smoothing.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>

#include "core/log.h"

namespace bd::nds::backdrop {

namespace {

using u32 = std::uint32_t;

int part(u32 c, int shift) { return static_cast<int>((c >> shift) & 0xFF); }

// Whether two texels count as the same colour for the doubling: both not
// drawn (alpha 0), or both drawn and of nearly the same colour (the flat
// areas of drawn pictures; the soft shades of painted ones are not).
bool same(u32 a, u32 b) {
  if (a == b) return true;
  const bool drawn_a = (a >> 24) != 0, drawn_b = (b >> 24) != 0;
  if (drawn_a != drawn_b) return false;
  if (!drawn_a) return true;
  return std::abs(part(a, 0) - part(b, 0)) <= 6 && std::abs(part(a, 8) - part(b, 8)) <= 6 &&
         std::abs(part(a, 16) - part(b, 16)) <= 6;
}

// Scale2x (AdvMAME2x) with same(): each texel P becomes four, each the
// colour of a neighbour where two neighbours that meet at that corner are
// the same and the other two are not (an edge across the corner), else P's.
// Repeated at the edges.
std::vector<u32> doubled(const std::vector<u32>& in, int width, int height) {
  std::vector<u32> out(static_cast<std::size_t>(width) * height * 4);
  const auto at = [&](int x, int y) {
    x = ((x % width) + width) % width;
    y = ((y % height) + height) % height;
    return in[static_cast<std::size_t>(y) * width + x];
  };
  const int wide = width * 2;
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      const u32 p = at(x, y), a = at(x, y - 1), b = at(x + 1, y), c = at(x - 1, y), d = at(x, y + 1);
      u32 e0 = p, e1 = p, e2 = p, e3 = p;
      if (!same(a, d) && !same(c, b)) {
        if (same(c, a)) e0 = a;
        if (same(a, b)) e1 = b;
        if (same(c, d)) e2 = c;
        if (same(d, b)) e3 = d;
      }
      const std::size_t o = static_cast<std::size_t>(y * 2) * wide + x * 2;
      out[o] = e0;
      out[o + 1] = e1;
      out[o + wide] = e2;
      out[o + wide + 1] = e3;
    }
  }
  return out;
}

// Catmull-Rom's weights for the four texels around a point `t` (0 to 1)
// past the second of them.
std::array<float, 4> cubic_weights(float t) {
  const float t2 = t * t, t3 = t2 * t;
  return {(-t3 + 2 * t2 - t) / 2, (3 * t3 - 5 * t2 + 2) / 2, (-3 * t3 + 4 * t2 + t) / 2, (t3 - t2) / 2};
}

}  // namespace

std::vector<std::uint32_t> upscale(const std::vector<std::uint32_t>& rgba, int width, int height) {
  if (width <= 0 || height <= 0 || rgba.size() != static_cast<std::size_t>(width) * height) return {};
  // The edges of flat areas, doubled twice.
  const std::vector<u32> edges = doubled(doubled(rgba, width, height), width * 2, height * 2);
  // Each pixel's place in the texels: (X + 0.5) / kScale - 0.5, so a pixel
  // is one of kScale points between two texels' middles, at the same
  // distances in each texel.
  std::array<std::array<float, 4>, kScale> weights{};
  std::array<int, kScale> back{};
  for (int i = 0; i < kScale; ++i) {
    const float at = (static_cast<float>(i) + 0.5f) / kScale - 0.5f;
    back[i] = at < 0 ? -1 : 0;
    weights[i] = cubic_weights(at - static_cast<float>(back[i]));
  }
  const auto texel = [&](int x, int y) {
    x = ((x % width) + width) % width;
    y = ((y % height) + height) % height;
    return rgba[static_cast<std::size_t>(y) * width + x];
  };
  const int wide = width * kScale, high = height * kScale;
  std::vector<u32> out(static_cast<std::size_t>(wide) * high);
  for (int y = 0; y < high; ++y) {
    const int ty = y / kScale, fy = y % kScale;
    for (int x = 0; x < wide; ++x) {
      const int tx = x / kScale, fx = x % kScale;
      const std::size_t o = static_cast<std::size_t>(y) * wide + x;
      const u32 own = texel(tx, ty);
      // Where the doubling turned a corner of an edge, its colour; where the
      // texel is not drawn, as it is.
      if (edges[o] != own || (own >> 24) == 0) {
        out[o] = edges[o];
        continue;
      }
      // Else the colour between the 4 by 4 texels around, by Catmull-Rom,
      // of those drawn; the alpha the texel's.
      float sum[3] = {}, weight = 0;
      for (int j = 0; j < 4; ++j) {
        const float wy = weights[fy][j];
        for (int i = 0; i < 4; ++i) {
          const u32 q = texel(tx + back[fx] - 1 + i, ty + back[fy] - 1 + j);
          if ((q >> 24) == 0) continue;
          const float w = wy * weights[fx][i];
          for (int k = 0; k < 3; ++k) sum[k] += w * static_cast<float>(part(q, 8 * k));
          weight += w;
        }
      }
      if (weight < 0.5f) {
        out[o] = own;
        continue;
      }
      u32 c = own & 0xFF000000u;
      for (int k = 0; k < 3; ++k)
        c |= static_cast<u32>(std::clamp(static_cast<int>(sum[k] / weight + 0.5f), 0, 255)) << (8 * k);
      out[o] = c;
    }
  }
  return out;
}

bool looks_like_backdrop(const Use& use, int width, int height) {
  if (width * height < kSmallest || use.texels <= 0) return false;
  const double cover = use.screen / kScreen;
  const double repeats = use.texels / (static_cast<double>(width) * height);
  const double magnified = use.screen / use.texels;
  return (cover > kTiledCover && repeats > kTiled) || (cover > kMagnifiedCover && magnified > kMagnified);
}

BackdropSmoother::~BackdropSmoother() {
  {
    std::lock_guard lock(mutex_);
    stop_ = true;
    jobs_.clear();
  }
  wake_.notify_all();
  if (thread_.joinable()) thread_.join();
}

std::shared_ptr<const std::vector<std::uint32_t>> BackdropSmoother::find(
    std::uint64_t hash, int width, int height, const std::shared_ptr<const std::vector<std::uint32_t>>& pixels) {
  if (pixels == nullptr || width <= 0 || height <= 0) return nullptr;
  std::lock_guard lock(mutex_);
  auto [it, added] = entries_.try_emplace(hash);
  it->second.last_used = ++uses_;
  if (!added) return it->second.made;
  jobs_.push_back({hash, width, height, pixels});
  if (!thread_.joinable()) thread_ = std::thread([this] { run(); });
  wake_.notify_one();
  return nullptr;
}

void BackdropSmoother::wait() {
  std::unique_lock lock(mutex_);
  done_.wait(lock, [this] { return jobs_.empty() && !busy_; });
}

BackdropSmoother::Statistics BackdropSmoother::statistics() {
  std::lock_guard lock(mutex_);
  return statistics_;
}

void BackdropSmoother::run() {
  std::unique_lock lock(mutex_);
  for (;;) {
    wake_.wait(lock, [this] { return stop_ || !jobs_.empty(); });
    if (stop_) return;
    Job job = std::move(jobs_.front());
    jobs_.pop_front();
    busy_ = true;
    lock.unlock();
    const auto start = std::chrono::steady_clock::now();
    auto made = std::make_shared<const std::vector<u32>>(upscale(*job.pixels, job.width, job.height));
    const auto spent = std::chrono::steady_clock::now() - start;
    lock.lock();
    busy_ = false;
    statistics_.nanoseconds += static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(spent).count());
    if (const auto it = entries_.find(job.hash); it != entries_.end() && !made->empty()) {
      statistics_.bytes += made->size() * 4;
      ++statistics_.made;
      it->second.made = std::move(made);
      trim();
      // How many so far, how large and how long they took: logged at the
      // 1st, 2nd, 4th, 8th ... picture.
      if ((statistics_.made & (statistics_.made - 1)) == 0)
        log::writef(log::Level::Info, "3d", "smoothed backgrounds: %zu picture(s), %.1f MB kept, %.1f ms in all, the last %dx%d",
                    statistics_.made, static_cast<double>(statistics_.bytes) / 1048576.0,
                    static_cast<double>(statistics_.nanoseconds) / 1e6, job.width, job.height);
    }
    if (jobs_.empty()) done_.notify_all();
  }
}

void BackdropSmoother::trim() {
  // The longest unused first, until what is kept fits; one being made stays.
  while (statistics_.bytes > most_bytes_) {
    auto oldest = entries_.end();
    for (auto it = entries_.begin(); it != entries_.end(); ++it)
      if (it->second.made != nullptr && (oldest == entries_.end() || it->second.last_used < oldest->second.last_used))
        oldest = it;
    if (oldest == entries_.end()) return;
    statistics_.bytes -= oldest->second.made->size() * 4;
    entries_.erase(oldest);
  }
}

}  // namespace bd::nds::backdrop
