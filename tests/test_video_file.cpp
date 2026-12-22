// The video file of --record (gfx/video_file.h): an AVI of Motion JPEG
// pictures and PCM sound, read back as a player reads it.
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "gfx/video_file.h"
#include "temp_dir.h"
#include "test.h"

namespace {

std::uint32_t u32(const std::string& b, std::size_t at) {
  return static_cast<std::uint32_t>(static_cast<unsigned char>(b[at])) |
         static_cast<std::uint32_t>(static_cast<unsigned char>(b[at + 1])) << 8 |
         static_cast<std::uint32_t>(static_cast<unsigned char>(b[at + 2])) << 16 |
         static_cast<std::uint32_t>(static_cast<unsigned char>(b[at + 3])) << 24;
}

// The chunks of a RIFF list's content, from `at` to `end`: id and where
// its data is.
struct Chunk {
  std::string id;
  std::size_t data = 0, size = 0;
};
std::vector<Chunk> chunks(const std::string& b, std::size_t at, std::size_t end) {
  std::vector<Chunk> out;
  while (at + 8 <= end) {
    Chunk c{b.substr(at, 4), at + 8, u32(b, at + 4)};
    out.push_back(c);
    at += 8 + c.size + (c.size & 1);
  }
  return out;
}

}  // namespace

TEST(video_file_is_an_avi_of_jpeg_pictures_and_pcm_sound) {
  bd_test::TempDir dir;
  const auto file = dir.path() / "scene.avi";
  bd::gfx::VideoFile video;
  bd::gfx::VideoFile::Format format;
  format.width = 32;
  format.height = 16;
  format.rate = 33513982;
  format.scale = 560190 * 2;
  REQUIRE(video.open(file, format));
  std::vector<std::uint8_t> red(32 * 16 * 4);
  for (std::size_t i = 0; i < red.size(); i += 4) {
    red[i] = 255;
    red[i + 3] = 255;
  }
  std::vector<float> sound(2 * 800, 0.5f);
  for (int k = 0; k < 3; ++k) {
    video.add_sound(sound.data(), 800);
    REQUIRE(video.add_picture(red.data(), 32 * 4));
  }
  video.add_sound(sound.data(), 100);  // After the last picture: written at the end.
  REQUIRE(video.finish());
  CHECK(!std::filesystem::exists(dir.path() / "scene.avi.part"));
  const std::string b = dir.read("scene.avi");
  REQUIRE(b.size() > 400);
  CHECK(b.substr(0, 4) == "RIFF");
  CHECK(u32(b, 4) == b.size() - 8);
  CHECK(b.substr(8, 4) == "AVI ");
  const std::vector<Chunk> top = chunks(b, 12, b.size());
  REQUIRE(top.size() == 3);
  CHECK(top[0].id == "LIST");
  CHECK(b.substr(top[0].data, 4) == "hdrl");
  CHECK(top[1].id == "LIST");
  CHECK(b.substr(top[1].data, 4) == "movi");
  CHECK(top[2].id == "idx1");
  // avih: 33.4 ms a picture, three pictures, two streams, 32 by 16.
  const std::vector<Chunk> hdrl = chunks(b, top[0].data + 4, top[0].data + top[0].size);
  REQUIRE(hdrl.size() == 3);
  CHECK(hdrl[0].id == "avih");
  CHECK(u32(b, hdrl[0].data) == 33430);
  CHECK(u32(b, hdrl[0].data + 16) == 3);
  CHECK(u32(b, hdrl[0].data + 24) == 2);
  CHECK(u32(b, hdrl[0].data + 32) == 32);
  CHECK(u32(b, hdrl[0].data + 36) == 16);
  // The streams: pictures (MJPG, rate/scale, 3 long), sound (PCM, 48,000
  // samples a second of 4 bytes, 2,500 long).
  const std::vector<Chunk> vids = chunks(b, hdrl[1].data + 4, hdrl[1].data + hdrl[1].size);
  REQUIRE(vids.size() == 2);
  CHECK(b.substr(vids[0].data, 8) == "vidsMJPG");
  CHECK(u32(b, vids[0].data + 20) == 560190u * 2);
  CHECK(u32(b, vids[0].data + 24) == 33513982u);
  CHECK(u32(b, vids[0].data + 32) == 3);
  CHECK(b.substr(vids[1].data + 16, 4) == "MJPG");
  const std::vector<Chunk> auds = chunks(b, hdrl[2].data + 4, hdrl[2].data + hdrl[2].size);
  REQUIRE(auds.size() == 2);
  CHECK(b.substr(auds[0].data, 4) == "auds");
  CHECK(u32(b, auds[0].data + 20) == 4);
  CHECK(u32(b, auds[0].data + 24) == 192000);
  CHECK(u32(b, auds[0].data + 32) == 2500);
  CHECK(u32(b, auds[1].data) == (2u << 16 | 1u));    // PCM, two channels.
  CHECK(u32(b, auds[1].data + 4) == 48000);
  // movi: sound, picture, in turn; the last sound at the end.
  const std::vector<Chunk> movi = chunks(b, top[1].data + 4, top[1].data + top[1].size);
  REQUIRE(movi.size() == 7);
  const char* order[] = {"01wb", "00dc", "01wb", "00dc", "01wb", "00dc", "01wb"};
  for (std::size_t i = 0; i < movi.size(); ++i) CHECK(movi[i].id == order[i]);
  CHECK(movi[0].size == 800 * 4);
  CHECK(movi[6].size == 100 * 4);
  // Half of full scale, 16-bit little-endian.
  CHECK((u32(b, movi[0].data) & 0xFFFF) == 16384);
  // Each picture a JPEG file.
  const std::string& jpeg = b;
  CHECK(static_cast<unsigned char>(jpeg[movi[1].data]) == 0xFF);
  CHECK(static_cast<unsigned char>(jpeg[movi[1].data + 1]) == 0xD8);
  CHECK(static_cast<unsigned char>(jpeg[movi[1].data + movi[1].size - 2]) == 0xFF);
  CHECK(static_cast<unsigned char>(jpeg[movi[1].data + movi[1].size - 1]) == 0xD9);
  // idx1: every chunk, from the "movi" of LIST movi, key frames.
  REQUIRE(top[2].size == 7 * 16);
  for (std::size_t i = 0; i < 7; ++i) {
    const std::size_t e = top[2].data + i * 16;
    CHECK(b.substr(e, 4) == movi[i].id);
    CHECK(u32(b, e + 4) == 0x10);
    CHECK(top[1].data + u32(b, e + 8) + 8 == movi[i].data);
    CHECK(u32(b, e + 12) == movi[i].size);
  }
}

TEST(video_file_needs_a_size) {
  bd_test::TempDir dir;
  bd::gfx::VideoFile video;
  CHECK(!video.open(dir.path() / "x.avi", bd::gfx::VideoFile::Format{}));
  CHECK(!video.is_open());
  CHECK(!video.finish());
}
