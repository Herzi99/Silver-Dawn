// Video clips (src/media): the WebM file as written, read back element by
// element; when pictures are taken and where the sound goes; what the
// encoder gives up when it falls behind; sizes, bit rates and names; the
// pictures' colours; and, where this build has the encoders, a short clip
// made of a test picture and a tone.
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

#include "media/clip_encoder.h"
#include "media/clip_plan.h"
#include "media/webm_writer.h"
#include "platform/settings.h"
#include "ui/game_settings.h"
#include "temp_dir.h"
#include "test.h"

using namespace bd::media;

namespace {

std::vector<std::uint8_t> read_file(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

// A tiny EBML reader: the elements of a range, with their IDs (as written,
// with their length marks), where their data is and how long.
struct Element {
  std::uint32_t id = 0;
  std::size_t data = 0, size = 0;
};

bool read_vint(const std::vector<std::uint8_t>& b, std::size_t& at, std::uint64_t& value, bool keep_marker) {
  if (at >= b.size()) return false;
  int length = 1;
  while (length <= 8 && (b[at] & (0x80 >> (length - 1))) == 0) ++length;
  if (length > 8 || at + static_cast<std::size_t>(length) > b.size()) return false;
  value = keep_marker ? b[at] : (b[at] & ((0x80 >> (length - 1)) - 1));
  for (int i = 1; i < length; ++i) value = value << 8 | b[at + static_cast<std::size_t>(i)];
  at += static_cast<std::size_t>(length);
  return true;
}

std::vector<Element> children(const std::vector<std::uint8_t>& b, std::size_t from, std::size_t to) {
  std::vector<Element> list;
  std::size_t at = from;
  while (at < to) {
    std::uint64_t id = 0, size = 0;
    if (!read_vint(b, at, id, true) || !read_vint(b, at, size, false)) break;
    if (at + size > to) break;
    list.push_back({static_cast<std::uint32_t>(id), at, static_cast<std::size_t>(size)});
    at += static_cast<std::size_t>(size);
  }
  return list;
}

const Element* find(const std::vector<Element>& list, std::uint32_t id) {
  for (const Element& e : list)
    if (e.id == id) return &e;
  return nullptr;
}

std::uint64_t uint_of(const std::vector<std::uint8_t>& b, const Element& e) {
  std::uint64_t v = 0;
  for (std::size_t i = 0; i < e.size; ++i) v = v << 8 | b[e.data + i];
  return v;
}

double float_of(const std::vector<std::uint8_t>& b, const Element& e) {
  const std::uint64_t bits = uint_of(b, e);
  double d = 0;
  std::memcpy(&d, &bits, sizeof d);
  return d;
}

struct Parsed {
  bool ok = false;
  std::string doc_type;
  std::vector<std::string> codecs;
  std::uint64_t width = 0, height = 0;
  double duration = 0;
  int pictures = 0, sounds = 0, clusters = 0, cues = 0;
  bool times_in_order = true;
  bool first_picture_key = false;
  std::uint64_t cues_position = 0, cues_found_at = 0;
};

Parsed parse(const std::vector<std::uint8_t>& b) {
  Parsed p;
  const std::vector<Element> top = children(b, 0, b.size());
  if (top.size() != 2 || top[0].id != 0x1A45DFA3 || top[1].id != 0x18538067) return p;
  if (top[1].data + top[1].size != b.size()) return p;  // The segment's size as written at the end.
  const std::vector<Element> header = children(b, top[0].data, top[0].data + top[0].size);
  if (const Element* t = find(header, 0x4282))
    p.doc_type.assign(b.begin() + static_cast<std::ptrdiff_t>(t->data),
                      b.begin() + static_cast<std::ptrdiff_t>(t->data + t->size));
  const std::size_t segment = top[1].data;
  std::int64_t last_time[3] = {-1, -1, -1};
  for (const Element& e : children(b, top[1].data, top[1].data + top[1].size)) {
    const std::vector<Element> inner = children(b, e.data, e.data + e.size);
    if (e.id == 0x114D9B74) {
      for (const Element& seek : inner) {
        const std::vector<Element> s = children(b, seek.data, seek.data + seek.size);
        const Element* id = find(s, 0x53AB);
        const Element* position = find(s, 0x53AC);
        if (id != nullptr && position != nullptr && uint_of(b, *id) == 0x1C53BB6B) p.cues_position = uint_of(b, *position);
      }
    } else if (e.id == 0x1549A966) {
      if (const Element* d = find(inner, 0x4489)) p.duration = float_of(b, *d);
    } else if (e.id == 0x1654AE6B) {
      for (const Element& track : inner) {
        const std::vector<Element> t = children(b, track.data, track.data + track.size);
        if (const Element* c = find(t, 0x86))
          p.codecs.emplace_back(b.begin() + static_cast<std::ptrdiff_t>(c->data),
                                b.begin() + static_cast<std::ptrdiff_t>(c->data + c->size));
        if (const Element* v = find(t, 0xE0)) {
          const std::vector<Element> video = children(b, v->data, v->data + v->size);
          if (const Element* w = find(video, 0xB0)) p.width = uint_of(b, *w);
          if (const Element* h = find(video, 0xBA)) p.height = uint_of(b, *h);
        }
      }
    } else if (e.id == 0x1F43B675) {
      ++p.clusters;
      const Element* time = find(inner, 0xE7);
      const std::int64_t base = time != nullptr ? static_cast<std::int64_t>(uint_of(b, *time)) : 0;
      for (const Element& block : inner) {
        if (block.id != 0xA3) continue;
        const int track = b[block.data] & 0x7F;
        const auto relative = static_cast<std::int16_t>(b[block.data + 1] << 8 | b[block.data + 2]);
        const std::int64_t ms = base + relative;
        if (track == 1 && p.pictures == 0) p.first_picture_key = (b[block.data + 3] & 0x80) != 0;
        (track == 1 ? p.pictures : p.sounds) += 1;
        if (track >= 1 && track <= 2 && ms < last_time[track]) p.times_in_order = false;
        if (track >= 1 && track <= 2) last_time[track] = ms;
      }
    } else if (e.id == 0x1C53BB6B) {
      p.cues = static_cast<int>(inner.size());
      // The element's start, from the segment's data: its ID (4) and size.
      std::size_t at = e.data;
      while (at > 0 && at > e.data - 12) {
        std::size_t probe = at - 4;
        std::uint64_t id = 0;
        if (read_vint(b, probe, id, true) && id == 0x1C53BB6B) {
          p.cues_found_at = at - 4 - segment;
          break;
        }
        --at;
      }
    }
  }
  p.ok = true;
  return p;
}

}  // namespace

TEST(webm_writer_lays_out_tracks_blocks_and_cues) {
  bd_test::TempDir dir;
  const std::filesystem::path file = dir.path() / "clip.webm";
  WebmWriter w;
  WebmWriter::Format f;
  f.width = 320;
  f.height = 240;
  REQUIRE(w.open(file, f).ok());
  CHECK(!std::filesystem::exists(file));  // Written as .part until finished.
  const std::uint8_t data[8] = {1, 2, 3, 4, 5, 6, 7, 8};
  // Three seconds: a picture each 17 ms (a key one each second), sound each
  // 20 ms, the sound coming a little later than the pictures.
  for (int ms = 0; ms < 3000; ms += 17) {
    w.add_picture(ms, ms % 1000 < 17, data, sizeof data);
    if (ms >= 40)
      for (int s = (ms - 40 - 17) / 20 * 20 + 20; s <= ms - 40; s += 20)
        if (s >= 0) w.add_sound(s, data, 4);
  }
  REQUIRE(w.finish(3000).ok());
  REQUIRE(std::filesystem::exists(file));
  CHECK(!std::filesystem::exists(dir.path() / "clip.webm.part"));
  const Parsed p = parse(read_file(file));
  REQUIRE(p.ok);
  CHECK(p.doc_type == "webm");
  REQUIRE(p.codecs.size() == 2);
  CHECK(p.codecs[0] == "V_VP9");
  CHECK(p.codecs[1] == "A_OPUS");
  CHECK(p.width == 320 && p.height == 240);
  CHECK(p.duration == 3000.0);
  CHECK(p.pictures == (3000 + 16) / 17);
  CHECK(p.sounds > 140);
  CHECK(p.first_picture_key);
  CHECK(p.times_in_order);
  CHECK(p.clusters >= 3);
  CHECK(p.cues == 3);  // One a key picture.
  CHECK(p.cues_position != 0 && p.cues_position == p.cues_found_at);
}

TEST(webm_writer_does_not_wait_for_a_track_that_stopped) {
  bd_test::TempDir dir;
  WebmWriter w;
  WebmWriter::Format f;
  f.width = 64;
  f.height = 64;
  REQUIRE(w.open(dir.path() / "a.webm", f).ok());
  const std::uint8_t data[4] = {};
  w.add_sound(0, data, 4);
  const std::uint64_t before = w.bytes();
  for (int ms = 0; ms < 3000; ms += 17) w.add_picture(ms, ms == 0, data, 4);
  // Pictures more than kMostHeldMs past the last sound are written anyway.
  CHECK(w.bytes() > before);
  REQUIRE(w.finish(3000).ok());
}

TEST(opus_head_is_as_rfc_7845_has_it) {
  const std::vector<std::uint8_t> h = WebmWriter::opus_head(2, 312, 48000);
  REQUIRE(h.size() == 19);
  CHECK(std::memcmp(h.data(), "OpusHead", 8) == 0);
  CHECK(h[8] == 1 && h[9] == 2);
  CHECK((h[10] | h[11] << 8) == 312);
  CHECK((h[12] | h[13] << 8 | h[14] << 16 | h[15] << 24) == 48000);
}

TEST(picture_clock_takes_one_a_slot) {
  PictureClock clock;
  int taken = 0;
  // A screen refreshing 144 times a second for two seconds.
  for (int i = 0; i < 288; ++i) taken += clock.due(static_cast<std::uint64_t>(i * 1e9 / 144)) ? 1 : 0;
  CHECK(taken >= 119 && taken <= 120);
  PictureClock half;
  half.set_every(2);
  taken = 0;
  for (int i = 0; i < 288; ++i) taken += half.due(static_cast<std::uint64_t>(i * 1e9 / 144)) ? 1 : 0;
  CHECK(taken >= 59 && taken <= 60);
  CHECK(!half.due(static_cast<std::uint64_t>(287 * 1e9 / 144)));  // The same slot again.
}

TEST(sound_timeline_keeps_steady_sound_and_fills_a_pause) {
  SoundTimeline t;
  // A frame's sound (800 samples) each 1/60 s: nothing changed.
  std::uint64_t ns = 0;
  for (int i = 1; i <= 600; ++i) {
    ns = static_cast<std::uint64_t>(i * 1e9 / 60);
    const SoundTimeline::Fit f = t.fit(ns, 800);
    CHECK(f.silence == 0 && f.skip == 0);
  }
  CHECK(t.written() == 480000);
  // A pause of two seconds: silence for it, then the sound at its place.
  ns += 2'000'000'000ull;
  const SoundTimeline::Fit pause = t.fit(ns, 800);
  CHECK(pause.silence >= 95000 && pause.silence <= 96000);
  CHECK(t.written() >= 576000 - 10 && t.written() <= 576000 + 10);
  // Far too much at once: what is ahead is left out.
  const SoundTimeline::Fit burst = t.fit(ns + 1'000'000, 20000);
  CHECK(burst.skip > 15000);
  CHECK(t.silence_until(ns + 1'000'000'000ull) > 40000);
  CHECK(t.silence_until(ns) == 0);
}

TEST(encode_ladder_steps_down_slowly_to_fifteen_pictures) {
  EncodeLadder l;
  CHECK(l.every() == 1 && l.speed_boost() == 0);
  CHECK(l.behind(1'000'000'000ull));
  CHECK(l.level() == 1 && l.speed_boost() == 1 && l.every() == 1);
  CHECK(!l.behind(1'500'000'000ull));  // Too soon after the last step.
  CHECK(l.behind(4'000'000'000ull));
  CHECK(l.every() == 2);
  CHECK(l.describe().find("30 pictures") != std::string::npos);
  CHECK(l.behind(7'000'000'000ull));
  CHECK(l.behind(10'000'000'000ull));
  CHECK(l.every() == 4);
  CHECK(!l.behind(20'000'000'000ull));  // The last step.
}

TEST(clip_size_bit_rate_names_and_times) {
  ClipSize s = clip_size(1025, 769, false);
  CHECK(s.width == 1024 && s.height == 768 && !s.halved);
  s = clip_size(3840, 2160, false);
  CHECK(s.width == 1920 && s.height == 1080 && s.halved);
  s = clip_size(3840, 2160, true);
  CHECK(s.width == 3840 && !s.halved);
  CHECK(picture_kbps(1024, 768, 1, true) > picture_kbps(1024, 768, 1, false));
  CHECK(picture_kbps(1024, 768, 2, false) < picture_kbps(1024, 768, 1, false));
  CHECK(picture_kbps(16, 16, 1, false) == 400);
  std::tm t{};
  t.tm_year = 126;
  t.tm_mon = 11;
  t.tm_mday = 27;
  t.tm_hour = 9;
  t.tm_min = 5;
  t.tm_sec = 3;
  CHECK(clip_file_name(t) == "Silver Dawn 2026-12-27 09-05-03.webm");
  bd_test::TempDir dir;
  CHECK(free_clip_path(dir.path(), t).filename() == "Silver Dawn 2026-12-27 09-05-03.webm");
  dir.write("Silver Dawn 2026-12-27 09-05-03.webm", "x");
  CHECK(free_clip_path(dir.path(), t).filename() == "Silver Dawn 2026-12-27 09-05-03 (2).webm");
  CHECK(clip_time(42'500'000'000ull) == "0:42");
  CHECK(clip_time(725'000'000'000ull) == "12:05");
  CHECK(clip_time(3723'000'000'000ull) == "1:02:03");
}

TEST(to_i420_gives_studio_range_colours) {
  // Four by two: white, black, red, blue in the left two by two, (a pair of
  // each per row), and grey on the right.
  std::vector<std::uint8_t> px(4 * 2 * 4, 0);
  const auto set = [&](int x, int y, int r, int g, int b) {
    std::uint8_t* p = px.data() + (y * 4 + x) * 4;
    p[0] = static_cast<std::uint8_t>(r);
    p[1] = static_cast<std::uint8_t>(g);
    p[2] = static_cast<std::uint8_t>(b);
  };
  set(0, 0, 255, 255, 255);
  set(1, 0, 0, 0, 0);
  set(0, 1, 255, 0, 0);
  set(1, 1, 0, 0, 255);
  for (int y = 0; y < 2; ++y)
    for (int x = 2; x < 4; ++x) set(x, y, 128, 128, 128);
  std::uint8_t yp[8], up[2], vp[2];
  to_i420(px.data(), 16, PixelOrder{0, 1, 2}, false, 4, 2, yp, 4, up, 2, vp, 2);
  CHECK(yp[0] == 235);
  CHECK(yp[1] == 16);
  CHECK(yp[4] >= 61 && yp[4] <= 64);  // Red: 63 in BT.709.
  CHECK(yp[5] >= 31 && yp[5] <= 33);  // Blue: 32.
  CHECK(up[1] == 128 && vp[1] == 128);  // Grey has no colour.
  CHECK(yp[2] >= 125 && yp[2] <= 127);
  // Halved: the four averaged into one; B and R swapped in memory.
  std::uint8_t u2[1], v2[1];
  std::vector<std::uint8_t> bgr = px;
  for (std::size_t i = 0; i < bgr.size(); i += 4) std::swap(bgr[i], bgr[i + 2]);
  // Halved, two by two output pixels take four by four: rows 0-1 twice.
  std::vector<std::uint8_t> tall(4 * 4 * 4);
  std::memcpy(tall.data(), bgr.data(), bgr.size());
  std::memcpy(tall.data() + bgr.size(), bgr.data(), bgr.size());
  std::uint8_t y4[4];
  to_i420(tall.data(), 16, PixelOrder{2, 1, 0}, true, 2, 2, y4, 2, u2, 1, v2, 1);
  CHECK(y4[1] >= 125 && y4[1] <= 127);  // The grey half.
  CHECK(y4[0] >= 85 && y4[0] <= 89);    // The mean of white, black, red and blue: 86.5.
}

TEST(clip_encoder_makes_a_webm_of_pictures_and_sound) {
  if (!ClipEncoder::available()) SKIP("built without libvpx and libopus");
  bd_test::TempDir dir;
  const std::filesystem::path file = dir.path() / "test.webm";
  ClipEncoder e;
  ClipEncoder::Settings s;
  s.file = file;
  s.window_width = 256;
  s.window_height = 192;
  s.threads = 1;
  REQUIRE(e.start(s).ok());
  CHECK(e.size().width == 256 && e.size().height == 192);
  // A second: a bar moving across, and a 440 Hz tone.
  std::vector<float> tone(800 * 2);
  int given = 0;
  for (int frame = 0; frame < 60; ++frame) {
    ClipPicture p;
    p.width = 256;
    p.height = 192;
    p.stride = 256 * 4;
    p.pixels.assign(static_cast<std::size_t>(p.stride) * 192, 40);
    for (int y = 0; y < 192; ++y)
      for (int x = frame * 4; x < frame * 4 + 16 && x < 256; ++x) p.pixels[static_cast<std::size_t>(y * p.stride + x * 4)] = 250;
    p.ms = frame * 1000 / 60;
    // The test waits for room rather than leave pictures out.
    for (int tries = 0; tries < 2000 && !e.add_picture(std::move(p)); ++tries) {
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    ++given;
    for (std::size_t i = 0; i < 800; ++i) {
      const float v = 0.3f * static_cast<float>(std::sin(2 * 3.14159265 * 440 * (frame * 800 + static_cast<int>(i)) / 48000.0));
      tone[2 * i] = v;
      tone[2 * i + 1] = v;
    }
    e.add_sound(tone.data(), 800);
  }
  REQUIRE(e.finish(1000).ok());
  const Parsed p = parse(read_file(file));
  REQUIRE(p.ok);
  CHECK(p.pictures == given);
  CHECK(p.sounds >= 49 && p.sounds <= 51);  // 20 ms each.
  CHECK(p.first_picture_key);
  CHECK(p.times_in_order);
  CHECK(p.duration == 1000.0);
}

TEST(the_video_key_moves_capture_this_frame_off_f8_once) {
  using bd::platform::Settings;
  const std::string capture = "controls.keyboard.debug_capture", clip = "controls.keyboard.record_clip",
                    bottom = "controls.keyboard.bottom_screen_only";
  // A new player: F8 records, F9 stays Bottom screen only, F2 is the debug
  // key Capture this frame.
  Settings fresh(bd::ui::game_setting_definitions());
  CHECK(fresh.value(clip) == "F8");
  CHECK(fresh.value(bottom) == "F9");
  CHECK(fresh.value(capture) == "F2");
  CHECK(!bd::ui::move_capture_frame_key(fresh));
  CHECK(bd::ui::bound_twice(fresh, true).empty());
  // A file of before video clips: F8 for Capture this frame, nothing for the
  // clip. Bottom screen only keeps F9.
  Settings old(bd::ui::game_setting_definitions());
  CHECK(old.from_text(capture + " = F8\n" + bottom + " = F9\n").empty());
  CHECK(bd::ui::move_capture_frame_key(old));
  CHECK(old.value(capture) == "F2");
  CHECK(old.value(clip) == "F8");
  CHECK(old.value(bottom) == "F9");
  CHECK(bd::ui::bound_twice(old, true).empty());
  // Read again as saved: the clip's key is in the file now; nothing moves.
  Settings again(bd::ui::game_setting_definitions());
  CHECK(again.from_text(old.to_text()).empty());
  CHECK(!bd::ui::move_capture_frame_key(again));
  // A player who chose F8 for Capture this frame and another key for the
  // clip keeps both.
  Settings chosen(bd::ui::game_setting_definitions());
  CHECK(chosen.from_text(capture + " = F8\n" + clip + " = F1\n").empty());
  CHECK(!bd::ui::move_capture_frame_key(chosen));
  CHECK(chosen.value(capture) == "F8");
}
