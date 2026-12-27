#include "app/clip_recorder.h"

#include <algorithm>
#include <cinttypes>
#include <cstring>
#include <ctime>
#include <system_error>

#include "app/app.h"
#include "app/build_tools.h"
#include "core/i18n.h"
#include "core/log.h"
#include "imgui.h"

namespace bd::app {

namespace {

// How long the toast shows (ns).
constexpr std::uint64_t kToastNs = 8000000000ull;
// Reading the window back costing more than this (on average) slows the
// game: then the clip steps down as when the encoder is behind.
constexpr double kMostReadNs = 6.0e6;

std::tm local_time_now() {
  const std::time_t now = std::time(nullptr);
  std::tm t{};
#if defined(_WIN32)
  localtime_s(&t, &now);
#else
  localtime_r(&now, &t);
#endif
  return t;
}

// Where the colours are in the bytes of a pixel of `format`; false for a
// format that is not four bytes of red, green, blue and one more.
bool order_of(SDL_PixelFormat format, media::PixelOrder& order) {
  switch (format) {
    case SDL_PIXELFORMAT_RGBA32:
    case SDL_PIXELFORMAT_RGBX32: order = {0, 1, 2}; return true;
    case SDL_PIXELFORMAT_BGRA32:
    case SDL_PIXELFORMAT_BGRX32: order = {2, 1, 0}; return true;
    case SDL_PIXELFORMAT_ARGB32:
    case SDL_PIXELFORMAT_XRGB32: order = {1, 2, 3}; return true;
    case SDL_PIXELFORMAT_ABGR32:
    case SDL_PIXELFORMAT_XBGR32: order = {3, 2, 1}; return true;
    default: return false;
  }
}

}  // namespace

ClipRecorder::~ClipRecorder() {
  if (recording()) (void)stop(End::GameEnded);
}

std::filesystem::path ClipRecorder::folder_of(const std::filesystem::path& user_data) {
  return user_data.empty() ? std::filesystem::path() : user_data / "videos";
}

std::uint64_t ClipRecorder::clock_ns(std::uint64_t game_ns) const {
  if (start_.game_clock) return game_ns > start_game_ns_ ? game_ns - start_game_ns_ : 0;
  const std::uint64_t now = SDL_GetTicksNS();
  return now > start_ticks_ ? now - start_ticks_ : 0;
}

std::uint64_t ClipRecorder::elapsed_ns(std::uint64_t game_ns) const {
  const std::lock_guard<std::mutex> lock(mutex_);
  return encoder_ ? clock_ns(game_ns) : 0;
}

void ClipRecorder::tell(const std::string& text, bool error) {
  toast_ = text;
  toast_error_ = error;
  toast_button_ = false;
  toast_until_ = SDL_GetTicksNS() + kToastNs;
}

bool ClipRecorder::start(SDL_Renderer* renderer, const Start& start, std::uint64_t game_ns) {
  if (recording()) return true;
  if (!media::ClipEncoder::available()) {
    log::warning("video", "this build cannot record videos (built without libvpx and libopus)");
    tell(i18n::tr("This build of Silver Dawn cannot record videos."), true);
    return false;
  }
  int w = 0, h = 0;
  if (!SDL_GetCurrentRenderOutputSize(renderer, &w, &h) || w < 16 || h < 16) {
    log::warning("video", std::string("cannot record: the window has no size: ") + SDL_GetError());
    tell(i18n::tr("The video could not be started. The log says why."), true);
    return false;
  }
  std::filesystem::path file = start.file;
  if (file.empty()) {
    if (start.folder.empty()) {
      log::warning("video", "cannot record: there is no user data folder to keep videos in");
      tell(i18n::tr("The video could not be started. The log says why."), true);
      return false;
    }
    std::error_code error;
    std::filesystem::create_directories(start.folder, error);
    file = media::free_clip_path(start.folder, local_time_now());
  }
  auto encoder = std::make_unique<media::ClipEncoder>();
  media::ClipEncoder::Settings settings;
  settings.file = file;
  settings.window_width = w;
  settings.window_height = h;
  settings.high = start.high;
  if (Status s = encoder->start(settings); !s) {
    log::warning("video", "cannot record: " + s.error().message);
    tell(i18n::tr("The video could not be started. The log says why."), true);
    return false;
  }
  const media::ClipSize size = encoder->size();
  {
    const std::lock_guard<std::mutex> lock(mutex_);
    encoder_ = std::move(encoder);
    start_ = start;
    file_ = file;
    start_ticks_ = SDL_GetTicksNS();
    start_game_ns_ = game_ns;
    clock_ = {};
    timeline_ = {};
    ladder_ = {};
    last_ns_ = 0;
    pictures_ = left_out_ = 0;
    read_ns_ = 0;
    ended_by_length_ = false;
  }
  toast_until_ = 0;
  log::writef(log::Level::Info, "video", "recording %dx%d%s at %.2f pictures a second, %s quality, to %s", size.width,
              size.height, size.halved ? " (the window halved)" : "", media::kGameRate, start.high ? "high" : "normal",
              utf8(file).c_str());
  return true;
}

void ClipRecorder::step_down(std::uint64_t ns, const char* why) {
  if (!ladder_.behind(ns)) return;
  encoder_->set_speed_boost(ladder_.speed_boost());
  encoder_->set_every(ladder_.every());
  clock_.set_every(ladder_.every());
  log::writef(log::Level::Info, "video", "%s at %s: the video goes on with %s", why,
              media::clip_time(ns).c_str(), ladder_.describe().c_str());
}

void ClipRecorder::picture(SDL_Renderer* renderer, std::uint64_t game_ns) {
  if (!recording()) return;
  std::uint64_t ns = 0;
  {
    const std::lock_guard<std::mutex> lock(mutex_);
    ns = clock_ns(game_ns);
    if (!clock_.due(ns)) return;
  }
  if (start_.longest_ns != 0 && ns >= start_.longest_ns) {
    ended_by_length_ = true;
    (void)stop(End::Longest);
    return;
  }
  if (!encoder_->failure().empty()) {
    (void)stop(End::Failed);
    return;
  }
  const std::uint64_t before = SDL_GetTicksNS();
  SDL_Surface* read = SDL_RenderReadPixels(renderer, nullptr);
  if (read == nullptr) return;
  media::PixelOrder order;
  if (!order_of(read->format, order)) {
    SDL_Surface* converted = SDL_ConvertSurface(read, SDL_PIXELFORMAT_RGBA32);
    SDL_DestroySurface(read);
    read = converted;
    if (read == nullptr) return;
    order = {0, 1, 2};
  }
  media::ClipPicture p;
  p.pixels = encoder_->spare_pixels();
  p.width = read->w;
  p.height = read->h;
  p.stride = static_cast<std::ptrdiff_t>(read->w) * 4;
  p.order = order;
  p.ms = static_cast<std::int64_t>(ns / 1000000ull);
  p.pixels.resize(static_cast<std::size_t>(p.stride) * static_cast<std::size_t>(read->h));
  for (int y = 0; y < read->h; ++y)
    std::memcpy(p.pixels.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(p.stride),
                static_cast<const std::uint8_t*>(read->pixels) + static_cast<std::size_t>(y) * static_cast<std::size_t>(read->pitch),
                static_cast<std::size_t>(p.stride));
  SDL_DestroySurface(read);
  const double cost = static_cast<double>(SDL_GetTicksNS() - before);
  // The rest is the main thread's alone (the game's thread uses only the
  // encoder's sound and the timeline, under the lock).
  read_ns_ = pictures_ + left_out_ == 0 ? cost : 0.95 * read_ns_ + 0.05 * cost;
  last_ns_ = ns;
  // By the game's clock the game may wait for the encoder, as it waits for
  // nothing else; by the real one never.
  if (encoder_->add_picture(std::move(p), start_.game_clock)) {
    ++pictures_;
  } else {
    ++left_out_;
    step_down(ns, "the video's encoder fell behind");
  }
  if (read_ns_ > kMostReadNs && pictures_ > 30 && !start_.game_clock) {
    step_down(ns, "reading the window back is slow");
    read_ns_ = 0;
  }
}

void ClipRecorder::sound(const std::vector<float>& mix, std::uint64_t game_ns) {
  const std::lock_guard<std::mutex> lock(mutex_);
  if (!encoder_ || mix.size() < 2) return;
  const std::size_t frames = mix.size() / 2;
  const media::SoundTimeline::Fit fit = timeline_.fit(clock_ns(game_ns), frames);
  encoder_->add_silence(fit.silence);
  if (fit.skip < frames) encoder_->add_sound(mix.data() + fit.skip * 2, frames - fit.skip);
}

Status ClipRecorder::stop(End why) {
  std::unique_ptr<media::ClipEncoder> encoder;
  std::uint64_t ns = 0;
  {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (!encoder_) return Error{ErrorCode::InvalidArgument, "no video is being recorded"};
    // The clip's end: the last picture's slot over; the sound to there.
    ns = std::max<std::uint64_t>(last_ns_ + static_cast<std::uint64_t>(clock_.slot_ns()), static_cast<std::uint64_t>(timeline_.written() * 1000000000ull / media::kSoundRate));
    encoder_->add_silence(timeline_.silence_until(ns));
    encoder = std::move(encoder_);
  }
  const std::uint64_t bytes = encoder->bytes();
  Status s = encoder->finish(static_cast<std::int64_t>(ns / 1000000ull));
  const char* reason = why == End::Asked       ? "ended"
                       : why == End::Longest   ? "ended at its longest"
                       : why == End::GameEnded ? "ended with the game"
                                               : "stopped";
  if (!s) {
    log::warning("video", std::string("the video ") + reason + " and could not be saved: " + s.error().message);
    tell(i18n::tr("The video could not be saved. The log says why."), true);
    return s;
  }
  std::error_code error;
  const auto size = std::filesystem::file_size(file_, error);
  log::writef(log::Level::Info, "video",
              "the video %s: %s, %" PRIu64 " pictures (%" PRIu64 " left out), %.1f MB, saved as %s", reason,
              media::clip_time(ns).c_str(), pictures_, left_out_,
              static_cast<double>(error ? bytes : size) / 1e6, utf8(file_).c_str());
  saved_ = file_;
  toast_ = why == End::Longest ? i18n::tr("Video saved: it reached its longest length.") : i18n::tr("Video saved");
  toast_error_ = false;
  toast_button_ = true;
  toast_folder_ = file_.parent_path();
  toast_until_ = SDL_GetTicksNS() + kToastNs;
  return {};
}

void ClipRecorder::draw(SDL_Window* window, bool toast, std::uint64_t game_ns) {
  ImDrawList* list = ImGui::GetForegroundDrawList();
  const ImGuiViewport* view = ImGui::GetMainViewport();
  const float em = ImGui::GetFontSize();
  if (recording()) {
    // The red dot and the time, in the top left corner.
    const std::string time = media::clip_time(elapsed_ns(game_ns));
    const ImVec2 text = ImGui::CalcTextSize(time.c_str());
    const ImVec2 at(view->WorkPos.x + em * 0.6f, view->WorkPos.y + em * 0.6f);
    const float pad = em * 0.35f, dot = em * 0.32f;
    const ImVec2 end(at.x + pad * 3 + dot * 2 + text.x, at.y + pad * 2 + std::max(text.y, dot * 2));
    list->AddRectFilled(at, end, IM_COL32(0, 0, 0, 150), em * 0.4f);
    list->AddCircleFilled(ImVec2(at.x + pad + dot, (at.y + end.y) * 0.5f), dot, IM_COL32(230, 40, 40, 255));
    list->AddText(ImVec2(at.x + pad * 2 + dot * 2, (at.y + end.y - text.y) * 0.5f), IM_COL32(255, 255, 255, 235),
                  time.c_str());
  }
  toast_rect_ = button_rect_ = SDL_FRect{};
  if (toast_until_ == 0 || !toast) return;
  const std::uint64_t now = SDL_GetTicksNS();
  if (now >= toast_until_) {
    toast_until_ = 0;
    return;
  }
  // The toast in the bottom right corner, fading out in its last second.
  const float shown = std::clamp(static_cast<float>(toast_until_ - now) / 1e9f, 0.0f, 1.0f);
  const auto alpha = [&](int a) { return static_cast<ImU32>(static_cast<float>(a) * shown) << IM_COL32_A_SHIFT; };
  const char* button = i18n::tr("Open folder");
  const ImVec2 text = ImGui::CalcTextSize(toast_.c_str());
  const ImVec2 label = ImGui::CalcTextSize(button);
  const float pad = em * 0.6f;
  const float width = pad * 2 + text.x + (toast_button_ ? pad + label.x + pad * 2 : 0);
  const float height = pad * 2 + std::max(text.y, label.y + (toast_button_ ? pad : 0));
  const ImVec2 end(view->WorkPos.x + view->WorkSize.x - em, view->WorkPos.y + view->WorkSize.y - em);
  const ImVec2 at(end.x - width, end.y - height);
  list->AddRectFilled(at, end, IM_COL32(20, 22, 30, 0) | alpha(225), em * 0.4f);
  list->AddRect(at, end, (toast_error_ ? IM_COL32(220, 90, 70, 0) : IM_COL32(190, 200, 220, 0)) | alpha(200),
                em * 0.4f);
  list->AddText(ImVec2(at.x + pad, (at.y + end.y - text.y) * 0.5f), IM_COL32(255, 255, 255, 0) | alpha(255),
                toast_.c_str());
  toast_rect_ = {at.x, at.y, width, height};
  if (toast_button_) {
    const ImVec2 b0(end.x - pad - label.x - pad * 2, at.y + pad * 0.5f);
    const ImVec2 b1(end.x - pad, end.y - pad * 0.5f);
    float mx = 0, my = 0;
    SDL_GetMouseState(&mx, &my);
    const bool over = SDL_GetMouseFocus() == window && mx >= b0.x && mx < b1.x && my >= b0.y && my < b1.y;
    list->AddRectFilled(b0, b1, (over ? IM_COL32(90, 110, 150, 0) : IM_COL32(60, 70, 95, 0)) | alpha(255), em * 0.3f);
    list->AddText(ImVec2(b0.x + pad, (b0.y + b1.y - label.y) * 0.5f), IM_COL32(255, 255, 255, 0) | alpha(255), button);
    button_rect_ = {b0.x, b0.y, b1.x - b0.x, b1.y - b0.y};
  }
}

bool ClipRecorder::on_button(float x, float y) const {
  const SDL_FPoint p{x, y};
  return toast_until_ != 0 && button_rect_.w > 0 && SDL_PointInRectFloat(&p, &button_rect_);
}

bool ClipRecorder::on_toast(float x, float y) const {
  const SDL_FPoint p{x, y};
  return toast_until_ != 0 && toast_rect_.w > 0 && SDL_PointInRectFloat(&p, &toast_rect_);
}

void ClipRecorder::open_folder_of_toast() {
  if (!toast_folder_.empty()) open_folder(toast_folder_);
  toast_until_ = 0;
}

}  // namespace bd::app
