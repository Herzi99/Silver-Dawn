#include "gfx/video_file.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <system_error>

#include "stb_image_write.h"

namespace bd::gfx {

namespace {

void append(void* context, void* data, int size) {
  auto* bytes = static_cast<std::vector<std::uint8_t>*>(context);
  const auto* from = static_cast<const std::uint8_t*>(data);
  bytes->insert(bytes->end(), from, from + size);
}

// The flags of avih: an index (idx1) and the streams interleaved.
constexpr std::uint32_t kHasIndex = 0x10, kInterleaved = 0x100;
// An index entry's key frame mark.
constexpr std::uint32_t kKeyFrame = 0x10;
// Where the counts are written at the end (offsets in the file, as
// write_headers() lays it out).
constexpr std::uint32_t kRiffSize = 4, kTotalFrames = 48, kVideoLength = 140, kSoundLength = 264;
constexpr std::uint32_t kSuggestedMain = 60, kSuggestedVideo = 144;

}  // namespace

VideoFile::~VideoFile() {
  if (file_ != nullptr) {
    std::fclose(file_);
    std::error_code error;
    std::filesystem::remove(part_, error);
  }
}

void VideoFile::write(const void* data, std::size_t size) {
  if (size != 0 && std::fwrite(data, 1, size, file_) != size) failed_ = true;
  written_ += size;
}

void VideoFile::write32(std::uint32_t value) {
  const std::uint8_t b[4] = {static_cast<std::uint8_t>(value), static_cast<std::uint8_t>(value >> 8),
                             static_cast<std::uint8_t>(value >> 16), static_cast<std::uint8_t>(value >> 24)};
  write(b, 4);
}

void VideoFile::write16(std::uint16_t value) {
  const std::uint8_t b[2] = {static_cast<std::uint8_t>(value), static_cast<std::uint8_t>(value >> 8)};
  write(b, 2);
}

void VideoFile::fourcc(const char* code) { write(code, 4); }

Status VideoFile::open(const std::filesystem::path& file, const Format& format) {
  if (format.width <= 0 || format.height <= 0 || format.rate == 0 || format.scale == 0)
    return Error{ErrorCode::InvalidArgument, "a video needs a size and a rate"};
  path_ = file;
  part_ = file;
  part_ += ".part";
  format_ = format;
  format_.quality = std::clamp(format.quality, 1, 100);
#if defined(_WIN32)
  file_ = _wfopen(part_.c_str(), L"wb");
#else
  file_ = std::fopen(part_.c_str(), "wb");
#endif
  if (file_ == nullptr) return Error{ErrorCode::Io, "cannot write " + part_.string()};
  written_ = 0;
  pictures_ = 0;
  sound_frames_ = 0;
  largest_chunk_ = 0;
  index_.clear();
  sound_.clear();
  full_ = failed_ = false;
  write_headers();
  movi_start_ = written_ - 4;
  return {};
}

// The headers, with the counts that are not known yet as 0 (written by
// finish() at the offsets above).
void VideoFile::write_headers() {
  const bool sound = format_.sound_rate > 0;
  const std::uint32_t block = kChannels * 2;
  fourcc("RIFF");
  write32(0);
  fourcc("AVI ");
  fourcc("LIST");
  write32(sound ? 4 + 64 + 124 + 102 : 4 + 64 + 124);  // hdrl
  fourcc("hdrl");
  fourcc("avih");
  write32(56);
  write32(static_cast<std::uint32_t>(std::lround(1e6 * format_.scale / format_.rate)));  // µs a picture
  write32(0);  // The most bytes a second.
  write32(0);
  write32(kHasIndex | kInterleaved);
  write32(0);  // Pictures (kTotalFrames).
  write32(0);
  write32(sound ? 2 : 1);
  write32(0);  // The largest chunk (kSuggestedMain).
  write32(static_cast<std::uint32_t>(format_.width));
  write32(static_cast<std::uint32_t>(format_.height));
  for (int i = 0; i < 4; ++i) write32(0);
  // The pictures' stream.
  fourcc("LIST");
  write32(4 + 64 + 48);
  fourcc("strl");
  fourcc("strh");
  write32(56);
  fourcc("vids");
  fourcc("MJPG");
  write32(0);  // Flags.
  write32(0);  // Priority, language.
  write32(0);  // Initial frames.
  write32(format_.scale);
  write32(format_.rate);
  write32(0);  // Start.
  write32(0);  // Length (kVideoLength).
  write32(0);  // The largest chunk (kSuggestedVideo).
  write32(0xFFFFFFFFu);  // Quality: the default.
  write32(0);  // Sample size: each chunk a picture.
  write16(0);
  write16(0);
  write16(static_cast<std::uint16_t>(format_.width));
  write16(static_cast<std::uint16_t>(format_.height));
  fourcc("strf");
  write32(40);  // BITMAPINFOHEADER.
  write32(40);
  write32(static_cast<std::uint32_t>(format_.width));
  write32(static_cast<std::uint32_t>(format_.height));
  write16(1);
  write16(24);
  fourcc("MJPG");
  write32(static_cast<std::uint32_t>(format_.width * format_.height * 3));
  for (int i = 0; i < 4; ++i) write32(0);
  if (sound) {
    // The sound's stream: as many units a second as bytes, a block (a
    // sample of both channels) each.
    fourcc("LIST");
    write32(4 + 64 + 26);
    fourcc("strl");
    fourcc("strh");
    write32(56);
    fourcc("auds");
    write32(0);
    write32(0);
    write32(0);
    write32(0);
    write32(block);
    write32(static_cast<std::uint32_t>(format_.sound_rate) * block);
    write32(0);
    write32(0);  // Length in blocks (kSoundLength).
    write32(static_cast<std::uint32_t>(format_.sound_rate) * block);
    write32(0xFFFFFFFFu);
    write32(block);
    for (int i = 0; i < 4; ++i) write16(0);
    fourcc("strf");
    write32(18);  // WAVEFORMATEX.
    write16(1);   // PCM.
    write16(kChannels);
    write32(static_cast<std::uint32_t>(format_.sound_rate));
    write32(static_cast<std::uint32_t>(format_.sound_rate) * block);
    write16(static_cast<std::uint16_t>(block));
    write16(16);
    write16(0);
  }
  fourcc("LIST");
  write32(0);  // LIST movi's size, at the end.
  fourcc("movi");
}

void VideoFile::chunk(const char* id, const std::uint8_t* data, std::size_t size, bool key) {
  IndexEntry e{};
  std::memcpy(e.id, id, 4);
  e.flags = key ? kKeyFrame : 0;
  e.offset = static_cast<std::uint32_t>(written_ - movi_start_);
  e.size = static_cast<std::uint32_t>(size);
  index_.push_back(e);
  fourcc(id);
  write32(static_cast<std::uint32_t>(size));
  write(data, size);
  if ((size & 1) != 0) {
    const std::uint8_t pad = 0;
    write(&pad, 1);
  }
  largest_chunk_ = std::max(largest_chunk_, static_cast<std::uint32_t>(size));
}

void VideoFile::write_sound_chunk() {
  if (sound_.empty() || format_.sound_rate <= 0) return;
  chunk("01wb", reinterpret_cast<const std::uint8_t*>(sound_.data()), sound_.size() * 2, true);
  sound_.clear();
}

bool VideoFile::add_picture(const std::uint8_t* rgba, std::ptrdiff_t stride) {
  if (file_ == nullptr || full_ || failed_) return false;
  jpeg_.clear();
  if (stbi_write_jpg_strided_to_func(append, &jpeg_, format_.width, format_.height, 4, rgba, stride,
                                     format_.quality) == 0)
    return false;
  // Room for this, the sound and the index (16 bytes a chunk) to come.
  if (written_ + jpeg_.size() + sound_.size() * 2 + 16 * (index_.size() + 4) + 4096 > kMostBytes) {
    full_ = true;
    return false;
  }
  // The sound before the picture it goes with: a player starts both
  // together.
  write_sound_chunk();
  chunk("00dc", jpeg_.data(), jpeg_.size(), true);
  ++pictures_;
  return !failed_;
}

void VideoFile::add_sound(const float* samples, std::size_t frames) {
  if (file_ == nullptr || format_.sound_rate <= 0) return;
  // Little-endian 16-bit, as the systems that play it are.
  for (std::size_t i = 0; i < frames * kChannels; ++i) {
    const float v = std::clamp(samples[i], -1.0f, 1.0f);
    sound_.push_back(static_cast<std::int16_t>(std::lround(v * 32767.0f)));
  }
  sound_frames_ += frames;
}

Status VideoFile::finish() {
  if (file_ == nullptr) return Error{ErrorCode::InvalidArgument, "no video is being written"};
  write_sound_chunk();
  const std::uint64_t movi_end = written_;
  fourcc("idx1");
  write32(static_cast<std::uint32_t>(index_.size() * 16));
  for (const IndexEntry& e : index_) {
    write(e.id, 4);
    write32(e.flags);
    write32(e.offset);
    write32(e.size);
  }
  const auto at = [this](std::uint32_t offset, std::uint32_t value) {
    std::fseek(file_, static_cast<long>(offset), SEEK_SET);
    const std::uint64_t kept = written_;
    write32(value);
    written_ = kept;
  };
  const bool sound = format_.sound_rate > 0;
  at(kRiffSize, static_cast<std::uint32_t>(written_ - 8));
  at(kTotalFrames, pictures_);
  at(kSuggestedMain, largest_chunk_ + 8);
  at(kVideoLength, pictures_);
  at(kSuggestedVideo, largest_chunk_ + 8);
  if (sound) at(kSoundLength, static_cast<std::uint32_t>(sound_frames_));
  at(static_cast<std::uint32_t>(movi_start_ - 4), static_cast<std::uint32_t>(movi_end - movi_start_));
  const bool ok = !failed_ && std::fclose(file_) == 0;
  file_ = nullptr;
  std::error_code error;
  if (!ok) {
    std::filesystem::remove(part_, error);
    return Error{ErrorCode::Io, "cannot write " + part_.string()};
  }
  std::filesystem::rename(part_, path_, error);
  if (error) return Error{ErrorCode::Io, "cannot rename " + part_.string() + ": " + error.message()};
  return {};
}

}  // namespace bd::gfx
