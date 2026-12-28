#include "media/clip_plan.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <system_error>

namespace bd::media {

bool PictureClock::due(std::uint64_t ns) {
  const auto slot = static_cast<std::uint64_t>(static_cast<double>(ns) / slot_ns());
  if (slot == last_slot_) return false;
  last_slot_ = slot;
  return true;
}

SoundTimeline::Fit SoundTimeline::fit(std::uint64_t ns, std::size_t frames) {
  Fit f;
  const auto end = static_cast<std::int64_t>(static_cast<double>(ns) * kSoundRate / 1e9);
  const std::int64_t start = end - static_cast<std::int64_t>(frames);
  const auto at = static_cast<std::int64_t>(written_);
  if (at + static_cast<std::int64_t>(kMostBehind) < start) {
    f.silence = static_cast<std::size_t>(start - at);
    written_ += f.silence;
  } else if (at > start + static_cast<std::int64_t>(kMostAhead)) {
    f.skip = static_cast<std::size_t>(std::min<std::int64_t>(static_cast<std::int64_t>(frames), at - start));
  }
  written_ += frames - f.skip;
  return f;
}

std::size_t SoundTimeline::silence_until(std::uint64_t ns) {
  const auto end = static_cast<std::uint64_t>(static_cast<double>(ns) * kSoundRate / 1e9);
  if (end <= written_) return 0;
  const std::size_t silence = static_cast<std::size_t>(end - written_);
  written_ = end;
  return silence;
}

bool EncodeLadder::behind(std::uint64_t ns) {
  if (level_ >= kTop) return false;
  if (stepped_ && ns - stepped_at_ < kStepGapNs) return false;
  ++level_;
  stepped_ = true;
  stepped_at_ = ns;
  return true;
}

std::string EncodeLadder::describe() const {
  switch (level_) {
    case 0: return "full quality";
    case 1: return "a faster setting of the encoder";
    default: break;
  }
  char text[64];
  std::snprintf(text, sizeof text, "a faster setting of the encoder, %.0f pictures a second", kGameRate / every());
  return text;
}

ClipSize clip_size(int window_width, int window_height, bool high) {
  ClipSize s{window_width, window_height, false};
  if (s.height > (high ? 2160 : 1080)) {
    s.width /= 2;
    s.height /= 2;
    s.halved = true;
  }
  s.width &= ~1;
  s.height &= ~1;
  return s;
}

int picture_kbps(int width, int height, int every, bool high) {
  // Bits a pixel of each picture: the game's pictures are mostly calm, so
  // a little goes a long way.
  const double bits = high ? 0.09 : 0.035;
  const double kbps = static_cast<double>(width) * height * (kGameRate / std::max(every, 1)) * bits / 1000.0;
  return std::clamp(static_cast<int>(std::lround(kbps)), 400, 25000);
}

std::string clip_file_name(const std::tm& t) {
  char name[96];
  std::snprintf(name, sizeof name, "Silver Dawn %04d-%02d-%02d %02d-%02d-%02d.webm", t.tm_year + 1900, t.tm_mon + 1,
                t.tm_mday, t.tm_hour, t.tm_min, t.tm_sec);
  return name;
}

std::filesystem::path free_clip_path(const std::filesystem::path& folder, const std::tm& time) {
  const std::string name = clip_file_name(time);
  std::filesystem::path path = folder / std::filesystem::path(name);
  std::error_code error;
  const std::string stem = name.substr(0, name.size() - 5);
  for (int n = 2; std::filesystem::exists(path, error) && n < 1000; ++n)
    path = folder / std::filesystem::path(stem + " (" + std::to_string(n) + ").webm");
  return path;
}

std::string clip_time(std::uint64_t ns) {
  const std::uint64_t seconds = ns / 1'000'000'000ull;
  char text[32];
  if (seconds >= 3600)
    std::snprintf(text, sizeof text, "%llu:%02llu:%02llu", static_cast<unsigned long long>(seconds / 3600),
                  static_cast<unsigned long long>(seconds / 60 % 60), static_cast<unsigned long long>(seconds % 60));
  else
    std::snprintf(text, sizeof text, "%llu:%02llu", static_cast<unsigned long long>(seconds / 60),
                  static_cast<unsigned long long>(seconds % 60));
  return text;
}

void to_i420(const std::uint8_t* pixels, std::ptrdiff_t stride, PixelOrder order, bool halve, int width, int height,
             std::uint8_t* y_plane, int y_stride, std::uint8_t* u_plane, int u_stride, std::uint8_t* v_plane,
             int v_stride) {
  // A pixel of the output, as red, green and blue each times 4 (halved:
  // the sum of two by two; else the pixel times 4).
  const auto sample = [&](int x, int y, int& r, int& g, int& b) {
    if (!halve) {
      const std::uint8_t* p = pixels + y * stride + x * 4;
      r = p[order.r] * 4;
      g = p[order.g] * 4;
      b = p[order.b] * 4;
      return;
    }
    const std::uint8_t* p = pixels + 2 * y * stride + 2 * x * 4;
    const std::uint8_t* q = p + stride;
    r = p[order.r] + p[4 + order.r] + q[order.r] + q[4 + order.r];
    g = p[order.g] + p[4 + order.g] + q[order.g] + q[4 + order.g];
    b = p[order.b] + p[4 + order.b] + q[order.b] + q[4 + order.b];
  };
  // BT.709, studio range (16 to 235, colours 16 to 240), in 1/256ths:
  // Y = 16 + (47 R + 157 G + 16 B) / 256, from values times 4 below.
  for (int y = 0; y < height; y += 2) {
    std::uint8_t* y0 = y_plane + y * y_stride;
    std::uint8_t* y1 = y0 + y_stride;
    std::uint8_t* u = u_plane + (y / 2) * u_stride;
    std::uint8_t* v = v_plane + (y / 2) * v_stride;
    for (int x = 0; x < width; x += 2) {
      int rs = 0, gs = 0, bs = 0;
      for (int k = 0; k < 4; ++k) {
        const int px = x + (k & 1), py = y + (k >> 1);
        int r, g, b;
        sample(px, py, r, g, b);
        rs += r;
        gs += g;
        bs += b;
        const int luma = 16 + ((47 * r + 157 * g + 16 * b + 512) >> 10);
        (k >> 1 ? y1 : y0)[px] = static_cast<std::uint8_t>(luma);
      }
      // rs, gs, bs: the four pixels' sums, times 4 (16 times the mean).
      const int cb = 128 + ((-26 * rs - 86 * gs + 112 * bs + 2048) >> 12);
      const int cr = 128 + ((112 * rs - 102 * gs - 10 * bs + 2048) >> 12);
      u[x / 2] = static_cast<std::uint8_t>(std::clamp(cb, 16, 240));
      v[x / 2] = static_cast<std::uint8_t>(std::clamp(cr, 16, 240));
    }
  }
}

}  // namespace bd::media
