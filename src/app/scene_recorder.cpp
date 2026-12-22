#include "app/scene_recorder.h"

#include <algorithm>
#include <cinttypes>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "audio/mixer.h"
#include "core/log.h"
#include "nds/console.h"

namespace bd::app {

namespace {

constexpr std::uint64_t kHashStart = 14695981039346656037ull;

void mix(std::uint64_t& hash, std::uint64_t value) {
  hash ^= value;
  hash *= 1099511628211ull;
}

game::SceneWatch::Options watch_options(const RecordOptions& o) {
  game::SceneWatch::Options w;
  w.through_title = o.advance_text;
  w.until_scene_end = o.until_scene_end;
  w.advance_text = o.advance_text;
  w.area = o.area;
  w.most_frames = o.most_seconds > 0 ? static_cast<std::uint64_t>(o.most_seconds * SceneRecorder::kGameRate) : 0;
  return w;
}

const char* end_name(game::SceneWatch::End end) {
  switch (end) {
    case game::SceneWatch::End::SceneEnded: return "scene-ended";
    case game::SceneWatch::End::NoScene: return "no-scene";
    case game::SceneWatch::End::Limit: return "time-limit";
    case game::SceneWatch::End::None: break;
  }
  return "stopped";
}

}  // namespace

int SceneRecorder::frames_per_picture(int fps) {
  // A divisor of the game's 60: each picture a whole number of its frames,
  // so that none is shown longer than the others.
  for (int every : {1, 2, 3, 4, 5, 6})
    if (fps >= 60 / every) return every;
  return 6;
}

SceneRecorder::SceneRecorder(const RecordOptions& options)
    : options_(options),
      watch_(watch_options(options)),
      every_(frames_per_picture(options.fps)) {}

std::uint64_t SceneRecorder::text_layers_hash(nds::Console& console) {
  nds::DisplayEngine& e = console.display().main_engine();
  const nds::VideoMemory& video = console.bus().video_memory();
  const std::uint32_t control = e.control();
  const unsigned mode = control & 7;
  std::uint64_t hash = kHashStart;
  mix(hash, control & 0xF0Fu);
  for (unsigned n = 0; n < 4; ++n) {
    if ((control & (nds::DisplayEngine::kShowBackground0 << n)) == 0) continue;
    if (n == 0 && (control & nds::DisplayEngine::kBackground0Is3D) != 0) continue;
    const bool tiled = n < 2 || mode == 0 || (n == 2 && (mode == 1 || mode == 3));
    const std::uint16_t bg = e.background_control(n);
    if (!tiled || mode > 5 || (bg & 0x80) != 0) continue;  // 256 colours: no text.
    mix(hash, n << 16 | bg);
    mix(hash, e.scroll_x(n) | std::uint32_t{e.scroll_y(n)} << 16);
    const std::uint32_t chars = 0x06000000 + ((bg >> 2) & 15u) * 0x4000 + ((control >> 24) & 7u) * 0x10000;
    const std::uint32_t screens = 0x06000000 + ((bg >> 8) & 31u) * 0x800 + ((control >> 27) & 7u) * 0x10000;
    const unsigned size = bg >> 14;
    const int across = (size & 1) != 0 ? 512 : 256, down = (size & 2) != 0 ? 512 : 256;
    const int sx = e.scroll_x(n) & 511, sy = e.scroll_y(n) & 511;
    // Each tile seen (the screen's 32 by 24, and one more each way for the
    // scroll): its map entry and its 32 bytes.
    for (int ty = 0; ty <= 24; ++ty) {
      const int ly = (sy + ty * 8) % down;
      for (int tx = 0; tx <= 32; ++tx) {
        const int lx = (sx + tx * 8) % across;
        const int block = lx / 256 + (ly / 256) * (across / 256);
        const std::uint32_t at = screens + static_cast<std::uint32_t>(block) * 0x800 +
                                 static_cast<std::uint32_t>(((ly % 256) / 8) * 32 + (lx % 256) / 8) * 2;
        const std::uint32_t entry = video.peek(at, 2);
        mix(hash, entry);
        if ((entry & 1023u) == 0) continue;  // Most often the empty tile.
        const std::uint32_t tile = chars + (entry & 1023u) * 32;
        for (std::uint32_t k = 0; k < 32; k += 4) mix(hash, video.peek(tile + k, 4));
      }
    }
  }
  return hash;
}

std::uint32_t SceneRecorder::frame(nds::Console& console, game::GuestMemory& memory, std::uint64_t number,
                                   bool title, bool free) {
  wants_ = false;
  if (done_) return 0;
  std::uint32_t buttons = 0;
  std::uint64_t start = 1;
  if (options_.until_scene_end || options_.advance_text) {
    const game::ControlProbe::Seen seen = probe_.frame(memory);
    if (seen.on_field != on_field_) {
      on_field_ = seen.on_field;
      log::debug("record", std::string(on_field_ ? "the field is the game's scene" : "the field is not the game's scene") +
                               " from frame " + std::to_string(number));
    }
    const std::uint64_t layers = text_layers_hash(console);
    const bool changed = layers != layers_;
    layers_ = layers;
    const bool was = watch_.recording();
    buttons = watch_.frame({number, seen.on_field, seen.control_ran || (free && seen.on_field), changed, title, seen.area});
    recording_ = watch_.recording();
    if (recording_ && !was) log::info("record", "the field is up: recording from frame " + std::to_string(number));
    if (watch_.end() != game::SceneWatch::End::None) done_ = true;
    start = watch_.started();
  } else {
    recording_ = true;
    if (options_.most_seconds > 0 && static_cast<double>(number) > options_.most_seconds * kGameRate) {
      recording_ = false;
      done_ = true;
    }
  }
  wants_ = recording_ && (number - start) % static_cast<std::uint64_t>(every_) == 0;
  return buttons;
}

void SceneRecorder::add_picture(SDL_Renderer* renderer) {
  wants_ = false;
  if (done_) return;
  int w = 0, h = 0;
  if (!SDL_GetCurrentRenderOutputSize(renderer, &w, &h) || w < 2 || h < 2) return;
  if (!video_.is_open()) {
    gfx::VideoFile::Format format;
    // Even sizes: what players of Motion JPEG expect.
    format.width = w & ~1;
    format.height = h & ~1;
    // 59.83 pictures a second, one in `every_`: the console's frame rate as
    // its clock gives it.
    format.rate = 33513982u;
    format.scale = 560190u * static_cast<std::uint32_t>(every_);
    format.quality = options_.quality;
    format.sound_rate = audio::Mixer::kRate;
    if (Status s = video_.open(options_.file, format); !s) {
      failure_ = s.error().message;
      done_ = true;
      return;
    }
    first_width_ = format.width;
    first_height_ = format.height;
    log::writef(log::Level::Info, "record", "recording %dx%d at %.2f pictures a second to %s", format.width,
                format.height, kGameRate / every_, options_.file.string().c_str());
  }
  SDL_Surface* read = SDL_RenderReadPixels(renderer, nullptr);
  if (read == nullptr) {
    failure_ = std::string("cannot read the window back: ") + SDL_GetError();
    done_ = true;
    return;
  }
  SDL_Surface* rgba = SDL_ConvertSurface(read, SDL_PIXELFORMAT_RGBA32);
  SDL_DestroySurface(read);
  if (rgba == nullptr) {
    failure_ = std::string("cannot convert the window's picture: ") + SDL_GetError();
    done_ = true;
    return;
  }
  // The window as the first picture was: cut or filled (black) to its size.
  bool ok = false;
  if (rgba->w >= first_width_ && rgba->h >= first_height_) {
    ok = video_.add_picture(static_cast<const std::uint8_t*>(rgba->pixels), rgba->pitch);
  } else {
    picture_.assign(static_cast<std::size_t>(first_width_) * static_cast<std::size_t>(first_height_) * 4, 0);
    for (int y = 0; y < std::min(rgba->h, first_height_); ++y)
      std::memcpy(picture_.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(first_width_) * 4,
                  static_cast<const std::uint8_t*>(rgba->pixels) + static_cast<std::size_t>(y) * static_cast<std::size_t>(rgba->pitch),
                  static_cast<std::size_t>(std::min(rgba->w, first_width_)) * 4);
    ok = video_.add_picture(picture_.data(), first_width_ * 4);
  }
  SDL_DestroySurface(rgba);
  if (!ok) {
    failure_ = video_.full() ? "the video reached its largest size" : "cannot write the video";
    done_ = true;
    return;
  }
  const auto seconds = static_cast<std::uint32_t>(video_.pictures() * every_ / kGameRate);
  if (seconds != printed_seconds_) {
    printed_seconds_ = seconds;
    std::printf("record: %u s\n", seconds);
    std::fflush(stdout);
  }
}

void SceneRecorder::add_sound(const std::vector<float>& mix) {
  if (!recording_ || done_ || !video_.is_open()) return;
  video_.add_sound(mix.data(), mix.size() / 2);
}

Status SceneRecorder::finish() {
  if (finished_) return {};
  finished_ = true;
  const char* why = !failure_.empty() ? "error" : end_name(watch_.end());
  if (!video_.is_open()) {
    const std::string message = failure_.empty() ? "nothing was recorded (the field never came up)" : failure_;
    log::warning("record", message);
    std::printf("record: done error %s\n", message.c_str());
    std::fflush(stdout);
    return Error{ErrorCode::Io, message};
  }
  const std::uint32_t pictures = video_.pictures();
  const std::uint64_t sound = video_.sound_frames();
  Status s = video_.finish();
  const double seconds = pictures * every_ / kGameRate;
  if (!s) {
    log::warning("record", s.error().message);
    std::printf("record: done error %s\n", s.error().message.c_str());
  } else {
    log::writef(log::Level::Info, "record",
                "the video ended (%s): %u pictures, %.1f s, %" PRIu64 " samples of sound, %d presses of A",
                why, pictures, seconds, sound, watch_.presses());
    if (!failure_.empty()) log::warning("record", failure_);
    std::printf("record: done %s %u pictures %.1f s\n", why, pictures, seconds);
  }
  std::fflush(stdout);
  return s;
}

}  // namespace bd::app
