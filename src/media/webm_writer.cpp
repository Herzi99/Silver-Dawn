#include "media/webm_writer.h"

#include <algorithm>
#include <cstring>
#include <system_error>

namespace bd::media {

namespace {

using Bytes = std::vector<std::uint8_t>;

std::string utf8(const std::filesystem::path& path) {
  const std::u8string text = path.u8string();
  return std::string(text.begin(), text.end());
}

// Matroska's element IDs (with their length marks, as written).
constexpr std::uint32_t kEbml = 0x1A45DFA3, kEbmlVersion = 0x4286, kEbmlReadVersion = 0x42F7,
                        kEbmlMaxIdLength = 0x42F2, kEbmlMaxSizeLength = 0x42F3, kDocType = 0x4282,
                        kDocTypeVersion = 0x4287, kDocTypeReadVersion = 0x4285;
constexpr std::uint32_t kSegment = 0x18538067, kSeekHead = 0x114D9B74, kSeek = 0x4DBB, kSeekId = 0x53AB,
                        kSeekPosition = 0x53AC;
constexpr std::uint32_t kInfo = 0x1549A966, kTimestampScale = 0x2AD7B1, kMuxingApp = 0x4D80,
                        kWritingApp = 0x5741, kDuration = 0x4489;
constexpr std::uint32_t kTracks = 0x1654AE6B, kTrackEntry = 0xAE, kTrackNumber = 0xD7, kTrackUid = 0x73C5,
                        kTrackType = 0x83, kDefaultDuration = 0x23E383, kFlagLacing = 0x9C, kCodecId = 0x86, kCodecPrivate = 0x63A2,
                        kCodecDelay = 0x56AA, kSeekPreRoll = 0x56BB, kVideo = 0xE0, kPixelWidth = 0xB0,
                        kPixelHeight = 0xBA, kColour = 0x55B0, kMatrix = 0x55B1, kRange = 0x55B9,
                        kTransfer = 0x55BA, kPrimaries = 0x55BB, kAudio = 0xE1, kSamplingFrequency = 0xB5,
                        kChannels = 0x9F;
constexpr std::uint32_t kCluster = 0x1F43B675, kTimestamp = 0xE7, kSimpleBlock = 0xA3;
constexpr std::uint32_t kCues = 0x1C53BB6B, kCuePoint = 0xBB, kCueTime = 0xB3, kCueTrackPositions = 0xB7,
                        kCueTrack = 0xF7, kCueClusterPosition = 0xF1;
constexpr int kPictureTrack = 1, kSoundTrack = 2;

void put_id(Bytes& out, std::uint32_t id) {
  int bytes = id > 0xFFFFFF ? 4 : id > 0xFFFF ? 3 : id > 0xFF ? 2 : 1;
  while (bytes-- > 0) out.push_back(static_cast<std::uint8_t>(id >> (8 * bytes)));
}

// An element's size, in as few bytes as it takes (a size of all ones is
// "unknown", so one less fits a length).
void put_size(Bytes& out, std::uint64_t size) {
  int length = 1;
  while (length < 8 && size >= (std::uint64_t{1} << (7 * length)) - 1) ++length;
  for (int i = length - 1; i >= 0; --i) {
    std::uint8_t b = static_cast<std::uint8_t>(size >> (8 * i));
    if (i == length - 1) b |= static_cast<std::uint8_t>(0x80 >> (length - 1));
    out.push_back(b);
  }
}

void put_big(Bytes& out, std::uint64_t value, int bytes) {
  for (int i = bytes - 1; i >= 0; --i) out.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
}

void put_uint(Bytes& out, std::uint32_t id, std::uint64_t value) {
  int bytes = 1;
  while (bytes < 8 && (value >> (8 * bytes)) != 0) ++bytes;
  put_id(out, id);
  put_size(out, static_cast<std::uint64_t>(bytes));
  put_big(out, value, bytes);
}

void put_float(Bytes& out, std::uint32_t id, double value) {
  std::uint64_t bits = 0;
  std::memcpy(&bits, &value, sizeof bits);
  put_id(out, id);
  put_size(out, 8);
  put_big(out, bits, 8);
}

void put_bytes(Bytes& out, std::uint32_t id, const void* data, std::size_t size) {
  put_id(out, id);
  put_size(out, size);
  const auto* from = static_cast<const std::uint8_t*>(data);
  out.insert(out.end(), from, from + size);
}

void put_string(Bytes& out, std::uint32_t id, const std::string& text) { put_bytes(out, id, text.data(), text.size()); }

void put_master(Bytes& out, std::uint32_t id, const Bytes& children) {
  put_bytes(out, id, children.data(), children.size());
}

}  // namespace

std::vector<std::uint8_t> WebmWriter::opus_head(int channels, int pre_skip, int rate) {
  Bytes head = {'O', 'p', 'u', 's', 'H', 'e', 'a', 'd', 1, static_cast<std::uint8_t>(channels)};
  // Little-endian, as Ogg has it.
  head.push_back(static_cast<std::uint8_t>(pre_skip));
  head.push_back(static_cast<std::uint8_t>(pre_skip >> 8));
  for (int i = 0; i < 4; ++i) head.push_back(static_cast<std::uint8_t>(static_cast<std::uint32_t>(rate) >> (8 * i)));
  head.push_back(0);  // No gain.
  head.push_back(0);
  head.push_back(0);  // Mapping family 0: mono or stereo.
  return head;
}

WebmWriter::~WebmWriter() {
  if (file_ != nullptr) {
    std::fclose(file_);
    std::error_code error;
    std::filesystem::remove(part_, error);
  }
}

void WebmWriter::put(const void* data, std::size_t size) {
  if (size != 0 && std::fwrite(data, 1, size, file_) != size) failed_ = true;
  written_ += size;
}

Status WebmWriter::open(const std::filesystem::path& file, const Format& format) {
  if (format.width <= 0 || format.height <= 0) return Error{ErrorCode::InvalidArgument, "a video needs a size"};
  path_ = file;
  part_ = file;
  part_ += ".part";
  format_ = format;
#if defined(_WIN32)
  file_ = _wfopen(part_.c_str(), L"wb");
#else
  file_ = std::fopen(part_.c_str(), "wb");
#endif
  if (file_ == nullptr) return Error{ErrorCode::Io, "cannot write " + utf8(part_)};
  written_ = 0;
  failed_ = false;

  Bytes out;
  Bytes ebml;
  put_uint(ebml, kEbmlVersion, 1);
  put_uint(ebml, kEbmlReadVersion, 1);
  put_uint(ebml, kEbmlMaxIdLength, 4);
  put_uint(ebml, kEbmlMaxSizeLength, 8);
  put_string(ebml, kDocType, "webm");
  put_uint(ebml, kDocTypeVersion, 4);
  put_uint(ebml, kDocTypeReadVersion, 2);
  put_master(out, kEbml, ebml);
  // The segment's size as eight bytes, "unknown" until finish().
  put_id(out, kSegment);
  segment_size_at_ = out.size();
  out.push_back(0x01);
  for (int i = 0; i < 7; ++i) out.push_back(0xFF);
  segment_data_ = out.size();

  // Info and Tracks, then the SeekHead before them that points at them (its
  // positions are eight bytes each, so its size is known before them).
  Bytes info;
  put_uint(info, kTimestampScale, 1'000'000);  // A tick is a millisecond.
  put_string(info, kMuxingApp, "Silver Dawn");
  put_string(info, kWritingApp, "Silver Dawn");
  Bytes info_before_duration = info;
  put_float(info, kDuration, 0);
  const std::size_t duration_in_info = info_before_duration.size() + 3;  // After its ID (2) and size (1).

  Bytes tracks;
  {
    Bytes video, colour, entry;
    // BT.709 pictures in the studio range, as media/clip_encoder.h makes them.
    put_uint(colour, kMatrix, 1);
    put_uint(colour, kRange, 1);
    put_uint(colour, kTransfer, 1);
    put_uint(colour, kPrimaries, 1);
    put_uint(video, kPixelWidth, static_cast<std::uint64_t>(format.width));
    put_uint(video, kPixelHeight, static_cast<std::uint64_t>(format.height));
    put_master(video, kColour, colour);
    put_uint(entry, kTrackNumber, kPictureTrack);
    put_uint(entry, kTrackUid, kPictureTrack);
    put_uint(entry, kTrackType, 1);
    put_uint(entry, kFlagLacing, 0);
    if (format.picture_ns != 0) put_uint(entry, kDefaultDuration, format.picture_ns);
    put_string(entry, kCodecId, "V_VP9");
    put_master(entry, kVideo, video);
    put_master(tracks, kTrackEntry, entry);
  }
  {
    Bytes audio, entry;
    put_float(audio, kSamplingFrequency, format.sound_rate);
    put_uint(audio, kChannels, static_cast<std::uint64_t>(format.channels));
    put_uint(entry, kTrackNumber, kSoundTrack);
    put_uint(entry, kTrackUid, kSoundTrack);
    put_uint(entry, kTrackType, 2);
    put_uint(entry, kFlagLacing, 0);
    put_string(entry, kCodecId, "A_OPUS");
    const Bytes head = opus_head(format.channels, format.sound_delay, format.sound_rate);
    put_bytes(entry, kCodecPrivate, head.data(), head.size());
    put_uint(entry, kCodecDelay,
             static_cast<std::uint64_t>(format.sound_delay) * 1'000'000'000ull / static_cast<std::uint64_t>(format.sound_rate));
    put_uint(entry, kSeekPreRoll, 80'000'000);  // 80 ms, as RFC 7845 asks.
    put_master(entry, kAudio, audio);
    put_master(tracks, kTrackEntry, entry);
  }

  const auto seek = [](Bytes& head, std::uint32_t id, std::uint64_t position, std::size_t* position_at) {
    Bytes s, idbytes;
    put_id(idbytes, id);
    put_bytes(s, kSeekId, idbytes.data(), idbytes.size());
    put_id(s, kSeekPosition);
    put_size(s, 8);
    const std::size_t at = s.size();
    put_big(s, position, 8);
    Bytes element;
    put_master(element, kSeek, s);
    if (position_at != nullptr) *position_at = head.size() + (element.size() - s.size()) + at;
    head.insert(head.end(), element.begin(), element.end());
  };
  // Its size first, with placeholders; then with the real positions.
  Bytes seeks;
  seek(seeks, kInfo, 0, nullptr);
  seek(seeks, kTracks, 0, nullptr);
  seek(seeks, kCues, 0, nullptr);
  Bytes probe;
  put_master(probe, kSeekHead, seeks);
  const std::uint64_t info_at = probe.size();
  Bytes info_element;
  put_master(info_element, kInfo, info);
  const std::uint64_t tracks_at = info_at + info_element.size();
  seeks.clear();
  std::size_t cues_in_seeks = 0;
  seek(seeks, kInfo, info_at, nullptr);
  seek(seeks, kTracks, tracks_at, nullptr);
  seek(seeks, kCues, 0, &cues_in_seeks);
  Bytes seek_head;
  put_master(seek_head, kSeekHead, seeks);
  cues_seek_at_ = segment_data_ + (seek_head.size() - seeks.size()) + cues_in_seeks;
  out.insert(out.end(), seek_head.begin(), seek_head.end());
  duration_at_ = out.size() + (info_element.size() - info.size()) + duration_in_info;
  out.insert(out.end(), info_element.begin(), info_element.end());
  put_master(out, kTracks, tracks);
  put(out.data(), out.size());
  return failed_ ? Status{Error{ErrorCode::Io, "cannot write " + utf8(part_)}} : Status{};
}

void WebmWriter::add_picture(std::int64_t ms, bool key, const std::uint8_t* data, std::size_t size) {
  if (file_ == nullptr) return;
  pictures_.push_back({kPictureTrack, ms, key, Bytes(data, data + size)});
  held_bytes_ += size;
  last_picture_ms_ = std::max(last_picture_ms_, ms);
  flush_ready(false);
}

void WebmWriter::add_sound(std::int64_t ms, const std::uint8_t* data, std::size_t size) {
  if (file_ == nullptr) return;
  sounds_.push_back({kSoundTrack, ms, true, Bytes(data, data + size)});
  held_bytes_ += size;
  last_sound_ms_ = std::max(last_sound_ms_, ms);
  flush_ready(false);
}

// Both tracks' blocks by their times. A block waits for the other track's
// to be as late, but not longer than kMostHeldMs behind what has come.
void WebmWriter::flush_ready(bool all) {
  for (;;) {
    Block* next = nullptr;
    std::deque<Block>* from = nullptr;
    if (!pictures_.empty() && !sounds_.empty()) {
      from = pictures_.front().ms <= sounds_.front().ms ? &pictures_ : &sounds_;
    } else if (!pictures_.empty()) {
      if (all || pictures_.front().ms <= last_sound_ms_ || last_picture_ms_ - pictures_.front().ms > kMostHeldMs)
        from = &pictures_;
    } else if (!sounds_.empty()) {
      if (all || sounds_.front().ms <= last_picture_ms_ || last_sound_ms_ - sounds_.front().ms > kMostHeldMs)
        from = &sounds_;
    }
    if (from == nullptr) return;
    next = &from->front();
    write_block(*next);
    held_bytes_ -= next->data.size();
    from->pop_front();
  }
}

void WebmWriter::write_block(const Block& block) {
  // Never before the cluster's time (a block can come late only by much
  // more than a picture's time, which does not happen; but a cluster's
  // blocks must not go back before it).
  std::int64_t ms = std::max(block.ms, last_written_ms_);
  const bool key_picture = block.track == kPictureTrack && block.key;
  if (!in_cluster_ || (key_picture && !cluster_.empty()) || ms - cluster_ms_ >= kLongestClusterMs) {
    close_cluster();
    in_cluster_ = true;
    cluster_ms_ = ms;
    cluster_position_ = written_ - segment_data_;
    if (key_picture) cues_.push_back({ms, cluster_position_});
  }
  last_written_ms_ = ms;
  const auto relative = static_cast<std::int16_t>(ms - cluster_ms_);
  put_id(cluster_, kSimpleBlock);
  put_size(cluster_, block.data.size() + 4);
  cluster_.push_back(static_cast<std::uint8_t>(0x80 | block.track));
  cluster_.push_back(static_cast<std::uint8_t>(static_cast<std::uint16_t>(relative) >> 8));
  cluster_.push_back(static_cast<std::uint8_t>(relative));
  cluster_.push_back(block.key ? 0x80 : 0x00);
  cluster_.insert(cluster_.end(), block.data.begin(), block.data.end());
}

void WebmWriter::close_cluster() {
  if (!in_cluster_) return;
  Bytes head;
  Bytes time;
  put_uint(time, kTimestamp, static_cast<std::uint64_t>(cluster_ms_));
  put_id(head, kCluster);
  put_size(head, time.size() + cluster_.size());
  head.insert(head.end(), time.begin(), time.end());
  put(head.data(), head.size());
  put(cluster_.data(), cluster_.size());
  cluster_.clear();
  in_cluster_ = false;
}

Status WebmWriter::finish(std::int64_t duration_ms) {
  if (file_ == nullptr) return Error{ErrorCode::InvalidArgument, "no video is being written"};
  flush_ready(true);
  close_cluster();
  const std::uint64_t cues_position = written_ - segment_data_;
  Bytes cues;
  for (const Cue& c : cues_) {
    Bytes point, positions;
    put_uint(positions, kCueTrack, kPictureTrack);
    put_uint(positions, kCueClusterPosition, c.position);
    put_uint(point, kCueTime, static_cast<std::uint64_t>(c.ms));
    put_master(point, kCueTrackPositions, positions);
    put_master(cues, kCuePoint, point);
  }
  Bytes element;
  put_master(element, kCues, cues);
  put(element.data(), element.size());
  const std::uint64_t end = written_;
  // The counts known now, at their places.
  const auto patch = [this](std::uint64_t at, const Bytes& bytes) {
    if (std::fseek(file_, static_cast<long>(at), SEEK_SET) != 0 ||
        std::fwrite(bytes.data(), 1, bytes.size(), file_) != bytes.size())
      failed_ = true;
  };
  Bytes size;
  size.push_back(0x01);
  put_big(size, end - segment_data_, 7);
  patch(segment_size_at_, size);
  Bytes duration;
  double seconds_ms = static_cast<double>(std::max<std::int64_t>(duration_ms, 0));
  std::uint64_t bits = 0;
  std::memcpy(&bits, &seconds_ms, sizeof bits);
  put_big(duration, bits, 8);
  patch(duration_at_, duration);
  Bytes position;
  put_big(position, cues_position, 8);
  patch(cues_seek_at_, position);
  const bool ok = !failed_ && std::fclose(file_) == 0;
  file_ = nullptr;
  std::error_code error;
  if (!ok) {
    std::filesystem::remove(part_, error);
    return Error{ErrorCode::Io, "cannot write " + utf8(part_)};
  }
  std::filesystem::rename(part_, path_, error);
  if (error) return Error{ErrorCode::Io, "cannot rename " + utf8(part_) + ": " + error.message()};
  return {};
}

}  // namespace bd::media
