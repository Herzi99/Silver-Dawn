// Writes a video file: an AVI of Motion JPEG pictures (stb_image_write,
// third_party/stb) with the sound beside them as 16-bit stereo PCM. For
// --record (app/scene_recorder.h): a format every system can play without
// a codec of its own (Windows' Media Foundation, VLC, ffmpeg), written
// without one either, as each picture is a JPEG file of its own.
//
// The file (RIFF "AVI "):
//
//	LIST hdrl  avih (the main header), a LIST strl for each stream: strh
//	           (its header) and strf (its format: BITMAPINFOHEADER "MJPG",
//	           WAVEFORMATEX PCM)
//	LIST movi  "00dc" a picture, "01wb" the sound since the one before, in
//	           turn
//	idx1       where each chunk is (from the "movi" of LIST movi), and a
//	           key frame mark for each (every picture is one)
//
// The counts in the headers and the sizes of RIFF and LIST movi are written
// when the file is finished. A file stops taking pictures before it would
// grow past kMostBytes (the plain AVI's limit of 1 GB, without the OpenDML
// extension).
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#include "core/result.h"

namespace bd::gfx {

class VideoFile {
 public:
  static constexpr std::uint64_t kMostBytes = 1000ull * 1000 * 1000;
  static constexpr int kChannels = 2;

  // The pictures' rate as a fraction (`rate` / `scale` a second, as AVI
  // keeps it), their size, the JPEG quality (1 to 100) and the sound's
  // samples a second (0: no sound).
  struct Format {
    int width = 0, height = 0;
    std::uint32_t rate = 30, scale = 1;
    int quality = 80;
    int sound_rate = 48000;
  };

  VideoFile() = default;
  ~VideoFile();
  VideoFile(const VideoFile&) = delete;
  VideoFile& operator=(const VideoFile&) = delete;

  // Starts the file (written to a ".part" file beside it until finish()).
  Status open(const std::filesystem::path& file, const Format& format);
  bool is_open() const { return file_ != nullptr; }

  // A picture: `rgba` `width` by `height` (the format's) pixels, red in the
  // first byte, `stride` bytes from one line to the next. False when it
  // could not be written (or the file is full).
  bool add_picture(const std::uint8_t* rgba, std::ptrdiff_t stride);
  // Sound for the next picture: interleaved left, right, full scale 1.
  void add_sound(const float* samples, std::size_t frames);

  // Writes the rest (the sound not yet written, the index, the counts) and
  // puts the file in its place.
  Status finish();

  std::uint32_t pictures() const { return pictures_; }
  std::uint64_t sound_frames() const { return sound_frames_; }
  std::uint64_t bytes() const { return written_; }
  bool full() const { return full_; }

 private:
  void write(const void* data, std::size_t size);
  void write32(std::uint32_t value);
  void write16(std::uint16_t value);
  void fourcc(const char* code);
  // A chunk of LIST movi, with its index entry.
  void chunk(const char* id, const std::uint8_t* data, std::size_t size, bool key);
  void write_sound_chunk();
  void write_headers();

  std::FILE* file_ = nullptr;
  std::filesystem::path path_, part_;
  Format format_;
  std::uint64_t written_ = 0;
  std::uint64_t movi_start_ = 0;  // Where "movi" of LIST movi is.
  std::uint32_t pictures_ = 0;
  std::uint32_t largest_chunk_ = 0;
  std::uint64_t sound_frames_ = 0;
  std::vector<std::int16_t> sound_;  // Not yet written.
  std::vector<std::uint8_t> jpeg_;
  struct IndexEntry {
    char id[4];
    std::uint32_t flags, offset, size;
  };
  std::vector<IndexEntry> index_;
  bool full_ = false;
  bool failed_ = false;
};

}  // namespace bd::gfx
