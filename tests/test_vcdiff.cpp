#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "app/vcdiff.h"
#include "test.h"

namespace {

std::vector<std::uint8_t> bytes_of(std::string_view text) { return {text.begin(), text.end()}; }

const std::string_view kSource = "Golden Sun: Dark Dawn, the town of Patchpatch, built again and again.";
const std::string_view kTarget = "Golden Sun: Silver Dusk, the town of Patchpatch, built again and again and again!";

// kSource to kTarget, as Silver Dusk's town builder writes patches (one
// window, ADD and COPY, with xdelta3's Adler-32).
const std::vector<std::uint8_t> kPatch = {
    0xD6, 0xC3, 0xC4, 0x00, 0x00, 0x05, 0x45, 0x00, 0x32, 0x51, 0x00, 0x22, 0x06, 0x01, 0x8D, 0xE8,
    0x1C, 0x53, 0x47, 0x6F, 0x6C, 0x64, 0x65, 0x6E, 0x20, 0x53, 0x75, 0x6E, 0x3A, 0x20, 0x53, 0x69,
    0x6C, 0x76, 0x65, 0x72, 0x20, 0x44, 0x75, 0x73, 0x6B, 0x20, 0x61, 0x6E, 0x64, 0x20, 0x61, 0x67,
    0x61, 0x69, 0x6E, 0x21, 0x01, 0x17, 0x13, 0x2F, 0x01, 0x0B, 0x15};

}  // namespace

TEST(vcdiff_applies_a_town_builder_patch) {
  std::vector<std::uint8_t> out;
  std::string error;
  CHECK(bd::app::apply_vcdiff(bytes_of(kSource), kPatch, out, error));
  CHECK(out == bytes_of(kTarget));
}

TEST(vcdiff_refuses_a_patch_for_another_source) {
  std::vector<std::uint8_t> source = bytes_of(kSource);
  source[30] ^= 1;
  std::vector<std::uint8_t> out;
  std::string error;
  CHECK(!bd::app::apply_vcdiff(source, kPatch, out, error));
  CHECK(error == "this patch is for another ROM");
}

TEST(vcdiff_refuses_what_is_no_patch) {
  std::vector<std::uint8_t> out;
  std::string error;
  CHECK(!bd::app::apply_vcdiff(bytes_of(kSource), bytes_of("not a patch"), out, error));
  std::vector<std::uint8_t> cut(kPatch.begin(), kPatch.end() - 5);
  CHECK(!bd::app::apply_vcdiff(bytes_of(kSource), cut, out, error));
}
