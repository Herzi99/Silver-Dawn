#include "media/clip_encoder.h"

#if BD_HAVE_VIDEO_CLIPS
#include <opus/opus.h>
#include <vpx/vp8cx.h>
#include <vpx/vpx_encoder.h>
#endif

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <mutex>
#include <thread>

#include "media/webm_writer.h"

namespace bd::media {

#if BD_HAVE_VIDEO_CLIPS

namespace {

// Opus packets of 20 ms.
constexpr int kSoundFrame = kSoundRate / 50;
// VP9's real-time speeds (cpu-used, 5 to 9: faster and plainer as it
// rises), for Normal and High.
constexpr int kNormalSpeed = 8, kHighSpeed = 7, kFastestSpeed = 9;

}  // namespace

struct ClipEncoder::Impl {
  Settings settings;
  ClipSize size;
  WebmWriter writer;
  vpx_codec_ctx_t codec{};
  vpx_codec_enc_cfg_t config{};
  bool codec_open = false;
  vpx_image_t image{};
  bool image_open = false;
  OpusEncoder* opus = nullptr;
  std::thread thread;

  mutable std::mutex mutex;
  std::condition_variable wake;
  std::condition_variable room;  // A picture was taken from the queue.
  std::deque<ClipPicture> pictures;
  std::vector<std::vector<std::uint8_t>> spares;
  std::vector<float> sound;  // Waiting to be encoded.
  bool stopping = false;
  bool running = false;
  std::string failure;
  std::atomic<int> boost{0}, every{1};
  std::atomic<std::uint64_t> bytes{0};

  // The encoding thread's own.
  int boost_used = 0, every_used = 1;
  std::int64_t last_ms = -1;
  std::uint64_t sound_encoded = 0;  // Samples.
  std::vector<std::uint8_t> packet;

  ~Impl() { close(); }

  void close() {
    if (codec_open) vpx_codec_destroy(&codec);
    codec_open = false;
    if (image_open) vpx_img_free(&image);
    image_open = false;
    if (opus != nullptr) opus_encoder_destroy(opus);
    opus = nullptr;
  }

  void fail(const std::string& why) {
    const std::lock_guard<std::mutex> lock(mutex);
    if (failure.empty()) failure = why;
  }

  int speed() const { return std::min(kFastestSpeed, (settings.high ? kHighSpeed : kNormalSpeed) + boost_used); }

  void write_pictures() {
    const vpx_codec_cx_pkt_t* p = nullptr;
    vpx_codec_iter_t iter = nullptr;
    while ((p = vpx_codec_get_cx_data(&codec, &iter)) != nullptr) {
      if (p->kind != VPX_CODEC_CX_FRAME_PKT) continue;
      writer.add_picture(p->data.frame.pts, (p->data.frame.flags & VPX_FRAME_IS_KEY) != 0,
                         static_cast<const std::uint8_t*>(p->data.frame.buf), p->data.frame.sz);
    }
  }

  void encode_picture(const ClipPicture& picture) {
    // The settings changed by the ladder, between two pictures.
    if (boost.load() != boost_used) {
      boost_used = boost.load();
      vpx_codec_control(&codec, VP8E_SET_CPUUSED, speed());
    }
    if (every.load() != every_used) {
      every_used = every.load();
      config.rc_target_bitrate =
          static_cast<unsigned>(picture_kbps(size.width, size.height, every_used, settings.high));
      vpx_codec_enc_config_set(&codec, &config);
    }
    // A window that changed size since the start: its picture cut, or
    // filled with black, to the video's.
    const int factor = size.halved ? 2 : 1;
    const int w = std::min(size.width, picture.width / factor) & ~1;
    const int h = std::min(size.height, picture.height / factor) & ~1;
    if (w != size.width || h != size.height) {
      for (int plane = 0; plane < 3; ++plane) {
        const int ph = plane == 0 ? size.height : size.height / 2;
        std::memset(image.planes[plane], plane == 0 ? 16 : 128, static_cast<std::size_t>(image.stride[plane]) * ph);
      }
    }
    if (w > 0 && h > 0)
      to_i420(picture.pixels.data(), picture.stride, picture.order, size.halved, w, h, image.planes[VPX_PLANE_Y],
              image.stride[VPX_PLANE_Y], image.planes[VPX_PLANE_U], image.stride[VPX_PLANE_U],
              image.planes[VPX_PLANE_V], image.stride[VPX_PLANE_V]);
    // Each picture a millisecond later than the last at least.
    const std::int64_t ms = std::max(picture.ms, last_ms + 1);
    last_ms = ms;
    const auto lasts = static_cast<unsigned long>(std::max(1.0, 1000.0 * every_used / kGameRate));
    if (vpx_codec_encode(&codec, &image, ms, lasts, 0, VPX_DL_REALTIME) != VPX_CODEC_OK) {
      fail(std::string("the picture encoder failed: ") + vpx_codec_error(&codec));
      return;
    }
    write_pictures();
  }

  // Every whole Opus packet of what waits; with `all`, the rest too,
  // filled with silence.
  void encode_sound(std::vector<float>& pending, bool all) {
    std::size_t at = 0;
    const std::size_t frame = static_cast<std::size_t>(kSoundFrame) * 2;
    if (all && pending.size() % frame != 0) pending.resize((pending.size() / frame + 1) * frame, 0.0f);
    packet.resize(4000);
    for (; at + frame <= pending.size(); at += frame) {
      const opus_int32 n =
          opus_encode_float(opus, pending.data() + at, kSoundFrame, packet.data(), static_cast<opus_int32>(packet.size()));
      if (n < 0) {
        fail(std::string("the sound encoder failed: ") + opus_strerror(n));
        break;
      }
      writer.add_sound(static_cast<std::int64_t>(sound_encoded * 1000 / kSoundRate), packet.data(),
                       static_cast<std::size_t>(n));
      sound_encoded += kSoundFrame;
    }
    pending.erase(pending.begin(), pending.begin() + static_cast<std::ptrdiff_t>(std::min(at, pending.size())));
  }

  void run() {
    std::vector<float> pending;
    for (;;) {
      ClipPicture picture;
      bool have_picture = false, last = false;
      {
        std::unique_lock<std::mutex> lock(mutex);
        wake.wait(lock, [&] {
          return stopping || !pictures.empty() || sound.size() >= static_cast<std::size_t>(kSoundFrame) * 2;
        });
        if (!pictures.empty()) {
          picture = std::move(pictures.front());
          pictures.pop_front();
          have_picture = true;
          room.notify_all();
        }
        pending.insert(pending.end(), sound.begin(), sound.end());
        sound.clear();
        last = stopping && pictures.empty();
        if (!failure.empty()) last = stopping;
      }
      if (failure_seen()) {
        pending.clear();
        if (last) break;
        continue;
      }
      if (have_picture) {
        encode_picture(picture);
        const std::lock_guard<std::mutex> lock(mutex);
        if (spares.size() < 2) spares.push_back(std::move(picture.pixels));
      }
      encode_sound(pending, last);
      bytes.store(writer.bytes());
      if (writer.failed()) fail("cannot write the video file (is the disk full?)");
      if (last) break;
    }
    // The pictures the encoder still holds.
    if (!failure_seen() && vpx_codec_encode(&codec, nullptr, -1, 1, 0, VPX_DL_REALTIME) == VPX_CODEC_OK)
      write_pictures();
  }

  bool failure_seen() {
    const std::lock_guard<std::mutex> lock(mutex);
    return !failure.empty();
  }
};

bool ClipEncoder::available() { return true; }

Status ClipEncoder::start(const Settings& settings) {
  impl_ = std::make_unique<Impl>();
  Impl& m = *impl_;
  m.settings = settings;
  m.size = clip_size(settings.window_width, settings.window_height, settings.high);
  if (m.size.width < 16 || m.size.height < 16) return Error{ErrorCode::InvalidArgument, "the window is too small"};
  vpx_codec_iface_t* vp9 = vpx_codec_vp9_cx();
  if (vpx_codec_enc_config_default(vp9, &m.config, 0) != VPX_CODEC_OK)
    return Error{ErrorCode::Unsupported, "no VP9 encoder"};
  unsigned threads = settings.threads > 0 ? static_cast<unsigned>(settings.threads)
                                          : std::clamp(std::thread::hardware_concurrency() / 2, 1u, 4u);
  m.config.g_w = static_cast<unsigned>(m.size.width);
  m.config.g_h = static_cast<unsigned>(m.size.height);
  m.config.g_timebase = {1, 1000};  // Milliseconds, as the file's.
  m.config.g_threads = threads;
  m.config.g_lag_in_frames = 0;
  m.config.g_error_resilient = 0;
  m.config.rc_end_usage = VPX_VBR;
  m.config.rc_target_bitrate = static_cast<unsigned>(picture_kbps(m.size.width, m.size.height, 1, settings.high));
  m.config.rc_min_quantizer = settings.high ? 2 : 4;
  m.config.rc_max_quantizer = settings.high ? 48 : 56;
  m.config.rc_undershoot_pct = 50;
  m.config.rc_overshoot_pct = 50;
  m.config.kf_mode = VPX_KF_AUTO;
  m.config.kf_max_dist = 120;  // A key picture every two seconds: seeking.
  if (vpx_codec_enc_init(&m.codec, vp9, &m.config, 0) != VPX_CODEC_OK)
    return Error{ErrorCode::Unsupported, std::string("cannot start the picture encoder: ") + vpx_codec_error(&m.codec)};
  m.codec_open = true;
  vpx_codec_control(&m.codec, VP8E_SET_CPUUSED, m.speed());
  vpx_codec_control(&m.codec, VP9E_SET_ROW_MT, 1);
  vpx_codec_control(&m.codec, VP9E_SET_TILE_COLUMNS, threads >= 4 ? 2 : threads >= 2 ? 1 : 0);
  vpx_codec_control(&m.codec, VP9E_SET_COLOR_SPACE, VPX_CS_BT_709);
  vpx_codec_control(&m.codec, VP9E_SET_COLOR_RANGE, VPX_CR_STUDIO_RANGE);
  vpx_codec_control(&m.codec, VP9E_SET_AQ_MODE, 0);
  if (vpx_img_alloc(&m.image, VPX_IMG_FMT_I420, m.config.g_w, m.config.g_h, 32) == nullptr)
    return Error{ErrorCode::Unsupported, "not enough memory for the video"};
  m.image_open = true;
  m.image.cs = VPX_CS_BT_709;
  m.image.range = VPX_CR_STUDIO_RANGE;

  int error = 0;
  m.opus = opus_encoder_create(kSoundRate, 2, OPUS_APPLICATION_AUDIO, &error);
  if (m.opus == nullptr) return Error{ErrorCode::Unsupported, std::string("cannot start the sound encoder: ") + opus_strerror(error)};
  opus_encoder_ctl(m.opus, OPUS_SET_BITRATE(sound_bps(settings.high)));
  opus_int32 lookahead = 312;
  opus_encoder_ctl(m.opus, OPUS_GET_LOOKAHEAD(&lookahead));

  WebmWriter::Format format;
  format.width = m.size.width;
  format.height = m.size.height;
  format.picture_ns = static_cast<std::uint64_t>(1e9 / kGameRate);
  format.sound_rate = kSoundRate;
  format.channels = 2;
  format.sound_delay = lookahead;
  if (Status s = m.writer.open(settings.file, format); !s) return s;
  m.running = true;
  m.thread = std::thread([&m] { m.run(); });
  return {};
}

bool ClipEncoder::running() const { return impl_ && impl_->running; }

ClipSize ClipEncoder::size() const { return impl_ ? impl_->size : ClipSize{}; }

bool ClipEncoder::add_picture(ClipPicture&& picture, bool wait) {
  if (!running()) return false;
  {
    std::unique_lock<std::mutex> lock(impl_->mutex);
    if (wait)
      impl_->room.wait_for(lock, std::chrono::seconds(5),
                           [&] { return impl_->pictures.size() < kQueue || !impl_->failure.empty(); });
    if (impl_->pictures.size() >= kQueue) return false;
    impl_->pictures.push_back(std::move(picture));
  }
  impl_->wake.notify_one();
  return true;
}

std::vector<std::uint8_t> ClipEncoder::spare_pixels() {
  if (!impl_) return {};
  const std::lock_guard<std::mutex> lock(impl_->mutex);
  if (impl_->spares.empty()) return {};
  std::vector<std::uint8_t> pixels = std::move(impl_->spares.back());
  impl_->spares.pop_back();
  return pixels;
}

void ClipEncoder::add_sound(const float* samples, std::size_t frames) {
  if (!running() || frames == 0) return;
  bool enough = false;
  {
    const std::lock_guard<std::mutex> lock(impl_->mutex);
    impl_->sound.insert(impl_->sound.end(), samples, samples + frames * 2);
    enough = impl_->sound.size() >= static_cast<std::size_t>(kSoundFrame) * 2;
  }
  if (enough) impl_->wake.notify_one();
}

void ClipEncoder::add_silence(std::size_t frames) {
  if (!running() || frames == 0) return;
  {
    const std::lock_guard<std::mutex> lock(impl_->mutex);
    impl_->sound.resize(impl_->sound.size() + frames * 2, 0.0f);
  }
  impl_->wake.notify_one();
}

void ClipEncoder::set_speed_boost(int boost) {
  if (impl_) impl_->boost.store(boost);
}

void ClipEncoder::set_every(int every) {
  if (impl_) impl_->every.store(std::max(every, 1));
}

Status ClipEncoder::finish(std::int64_t duration_ms) {
  if (!running()) return Error{ErrorCode::InvalidArgument, "no video is being made"};
  {
    const std::lock_guard<std::mutex> lock(impl_->mutex);
    impl_->stopping = true;
  }
  impl_->wake.notify_one();
  impl_->thread.join();
  impl_->running = false;
  const std::string why = failure();
  Status written = impl_->writer.finish(duration_ms);
  impl_->close();
  if (!why.empty()) return Error{ErrorCode::Io, why};
  return written;
}

std::uint64_t ClipEncoder::bytes() const { return impl_ ? impl_->bytes.load() : 0; }

std::string ClipEncoder::failure() const {
  if (!impl_) return {};
  const std::lock_guard<std::mutex> lock(impl_->mutex);
  return impl_->failure;
}

#else  // Without libvpx and libopus.

struct ClipEncoder::Impl {};

bool ClipEncoder::available() { return false; }
Status ClipEncoder::start(const Settings&) {
  return Error{ErrorCode::Unsupported, "this build of Silver Dawn cannot record videos"};
}
bool ClipEncoder::running() const { return false; }
ClipSize ClipEncoder::size() const { return {}; }
bool ClipEncoder::add_picture(ClipPicture&&, bool) { return false; }
std::vector<std::uint8_t> ClipEncoder::spare_pixels() { return {}; }
void ClipEncoder::add_sound(const float*, std::size_t) {}
void ClipEncoder::add_silence(std::size_t) {}
void ClipEncoder::set_speed_boost(int) {}
void ClipEncoder::set_every(int) {}
Status ClipEncoder::finish(std::int64_t) { return Error{ErrorCode::InvalidArgument, "no video is being made"}; }
std::uint64_t ClipEncoder::bytes() const { return 0; }
std::string ClipEncoder::failure() const { return {}; }

#endif

ClipEncoder::ClipEncoder() = default;
ClipEncoder::~ClipEncoder() {
  // A clip not finished (the program ends): its thread stopped, its part
  // file removed by the writer.
#if BD_HAVE_VIDEO_CLIPS
  if (impl_ && impl_->running) {
    {
      const std::lock_guard<std::mutex> lock(impl_->mutex);
      impl_->stopping = true;
    }
    impl_->wake.notify_one();
    impl_->thread.join();
  }
#endif
}

}  // namespace bd::media
