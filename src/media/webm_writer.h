// Writes a WebM file (Matroska's subset for the web): one VP9 video track
// and one Opus sound track, as browsers, Discord and video players play
// them. The pictures and the sound come encoded (media/clip_encoder.h);
// this lays them out:
//
//   EBML header        "webm"
//   Segment            its size written at the end
//     SeekHead         where Info, Tracks and Cues are
//     Info             a millisecond a tick, the duration (at the end)
//     Tracks           1: V_VP9 with its size; 2: A_OPUS, 48,000 a second,
//                      stereo, its OpusHead and the encoder's delay
//     Cluster ...      the blocks of about two seconds, each cluster
//                      beginning at a key picture
//     Cues             each cluster's key picture, for seeking
//
// Blocks are written in the order of their times, whichever track they
// are of: each is held until the other track has one as late (or the other
// has fallen far behind), so that a player reads both together. The file
// is written as NAME.part and renamed to NAME by finish(), so that a file
// with the name is always whole.
#pragma once

#include <cstdint>
#include <cstdio>
#include <deque>
#include <filesystem>
#include <string>
#include <vector>

#include "core/result.h"

namespace bd::media {

class WebmWriter {
 public:
  struct Format {
    int width = 0, height = 0;  // The pictures'.
    // A picture's usual time in nanoseconds, as a hint to players (0: none).
    std::uint64_t picture_ns = 0;
    int sound_rate = 48000;     // Opus is always 48,000 a second.
    int channels = 2;
    // The Opus encoder's lookahead in samples (its pre-skip): what a player
    // drops at the start.
    int sound_delay = 312;
  };

  WebmWriter() = default;
  ~WebmWriter();
  WebmWriter(const WebmWriter&) = delete;
  WebmWriter& operator=(const WebmWriter&) = delete;

  Status open(const std::filesystem::path& file, const Format& format);
  bool is_open() const { return file_ != nullptr; }

  // A picture's packet, `ms` from the start; `key`: a key picture (the
  // first must be one).
  void add_picture(std::int64_t ms, bool key, const std::uint8_t* data, std::size_t size);
  // A packet of sound, `ms` from the start.
  void add_sound(std::int64_t ms, const std::uint8_t* data, std::size_t size);

  // Writes what is held, the cues and the counts, and renames the file.
  // `duration_ms`: the video's length.
  Status finish(std::int64_t duration_ms);

  // The bytes written so far (with what is held, about the file's size).
  std::uint64_t bytes() const { return written_ + held_bytes_; }
  bool failed() const { return failed_; }

  // The OpusHead (RFC 7845) of `channels` and `pre_skip`, as CodecPrivate.
  static std::vector<std::uint8_t> opus_head(int channels, int pre_skip, int rate);

  // A block held this much later than the other track's last is written
  // anyway (the other track has stopped, as sound does in a pause).
  static constexpr std::int64_t kMostHeldMs = 1500;
  // A cluster is closed at the next key picture, or at this length.
  static constexpr std::int64_t kLongestClusterMs = 5000;

 private:
  struct Block {
    int track = 1;
    std::int64_t ms = 0;
    bool key = false;
    std::vector<std::uint8_t> data;
  };
  struct Cue {
    std::int64_t ms;
    std::uint64_t position;  // Of its cluster, from the segment's data.
  };

  void put(const void* data, std::size_t size);
  void flush_ready(bool all);
  void write_block(const Block& block);
  void close_cluster();

  std::FILE* file_ = nullptr;
  std::filesystem::path path_, part_;
  Format format_;
  bool failed_ = false;
  std::uint64_t written_ = 0;
  std::uint64_t segment_data_ = 0;   // Where the segment's data begins.
  std::uint64_t segment_size_at_ = 0;
  std::uint64_t duration_at_ = 0;    // The Duration's float.
  std::uint64_t cues_seek_at_ = 0;   // The SeekHead's position of the Cues.
  std::deque<Block> pictures_, sounds_;
  std::uint64_t held_bytes_ = 0;
  std::int64_t last_picture_ms_ = -1, last_sound_ms_ = -1;
  // The cluster being made: its time, and its blocks as bytes.
  bool in_cluster_ = false;
  std::int64_t cluster_ms_ = 0;
  std::uint64_t cluster_position_ = 0;
  std::vector<std::uint8_t> cluster_;
  std::vector<Cue> cues_;
  std::int64_t last_written_ms_ = 0;
};

}  // namespace bd::media
