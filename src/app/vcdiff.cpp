#include "app/vcdiff.h"

#include <array>
#include <cstddef>

namespace bd::app {

namespace {

// RFC 3284's default code table: per code, two instructions (type, size,
// mode). Types: 0 none, 1 ADD, 2 RUN, 3 COPY.
struct Half {
  std::uint8_t type = 0, size = 0, mode = 0;
};
struct Code {
  Half first, second;
};

std::array<Code, 256> default_code_table() {
  std::array<Code, 256> t{};
  int i = 0;
  t[i++] = {{2, 0, 0}, {}};                                             // RUN
  for (int s = 0; s <= 17; ++s) t[i++] = {{1, std::uint8_t(s), 0}, {}};  // ADD 0, 1..17
  for (int m = 0; m <= 8; ++m) {
    t[i++] = {{3, 0, std::uint8_t(m)}, {}};                              // COPY size 0
    for (int s = 4; s <= 18; ++s) t[i++] = {{3, std::uint8_t(s), std::uint8_t(m)}, {}};
  }
  for (int m = 0; m <= 5; ++m)
    for (int a = 1; a <= 4; ++a)
      for (int c = 4; c <= 6; ++c) t[i++] = {{1, std::uint8_t(a), 0}, {3, std::uint8_t(c), std::uint8_t(m)}};
  for (int m = 6; m <= 8; ++m)
    for (int a = 1; a <= 4; ++a) t[i++] = {{1, std::uint8_t(a), 0}, {3, 4, std::uint8_t(m)}};
  for (int m = 0; m <= 8; ++m) t[i++] = {{3, 4, std::uint8_t(m)}, {1, 1, 0}};
  return t;
}

struct Reader {
  const std::uint8_t* p;
  const std::uint8_t* end;
  bool ok = true;
  std::uint8_t byte() {
    if (p >= end) {
      ok = false;
      return 0;
    }
    return *p++;
  }
  std::uint64_t number() {
    std::uint64_t v = 0;
    for (int i = 0; i < 10; ++i) {
      const std::uint8_t c = byte();
      if (!ok) return 0;
      v = (v << 7) | (c & 0x7Fu);
      if ((c & 0x80u) == 0) return v;
    }
    ok = false;
    return 0;
  }
};

std::uint32_t adler32(const std::uint8_t* data, std::size_t size) {
  std::uint32_t a = 1, b = 0;
  for (std::size_t i = 0; i < size; ++i) {
    a = (a + data[i]) % 65521u;
    b = (b + a) % 65521u;
  }
  return (b << 16) | a;
}

}  // namespace

bool apply_vcdiff(const std::vector<std::uint8_t>& source, const std::vector<std::uint8_t>& patch,
                  std::vector<std::uint8_t>& out, std::string& error) {
  out.clear();
  if (patch.size() < 5 || patch[0] != 0xD6 || patch[1] != 0xC3 || patch[2] != 0xC4) {
    error = "it is not a VCDIFF (.xdelta) patch";
    return false;
  }
  Reader r{patch.data() + 4, patch.data() + patch.size()};
  const std::uint8_t header = r.byte();
  if ((header & 0x03) != 0) {
    error = "the patch is compressed or uses its own code table, which is not supported";
    return false;
  }
  if (header & 0x04) {  // application data, skipped
    const std::uint64_t size = r.number();
    if (!r.ok || size > std::uint64_t(r.end - r.p)) {
      error = "the patch ends early";
      return false;
    }
    r.p += size;
  }
  static const std::array<Code, 256> table = default_code_table();
  while (r.ok && r.p < r.end) {
    const std::uint8_t indicator = r.byte();
    std::uint64_t segment_size = 0, segment_pos = 0;
    const bool from_target = (indicator & 0x02) != 0;
    if (indicator & 0x03) {
      segment_size = r.number();
      segment_pos = r.number();
    }
    r.number();  // length of the delta encoding
    const std::uint64_t target_size = r.number();
    const std::uint8_t delta = r.byte();
    const std::uint64_t data_size = r.number(), inst_size = r.number(), addr_size = r.number();
    std::uint32_t checksum = 0;
    if (indicator & 0x04) {
      for (int i = 0; i < 4; ++i) checksum = (checksum << 8) | r.byte();
    }
    if (!r.ok || delta != 0 || std::uint64_t(r.end - r.p) < data_size + inst_size + addr_size) {
      error = !r.ok ? "the patch ends early" : delta != 0 ? "the patch is compressed, which is not supported"
                                                          : "the patch ends early";
      return false;
    }
    const std::vector<std::uint8_t>& base = from_target ? out : source;
    if (segment_pos + segment_size > base.size()) {
      error = "this patch is for another ROM";
      return false;
    }
    const std::uint8_t* segment = base.data() + segment_pos;
    Reader data{r.p, r.p + data_size};
    Reader inst{data.end, data.end + inst_size};
    Reader addr{inst.end, inst.end + addr_size};
    r.p = addr.end;
    std::vector<std::uint8_t> window;
    window.reserve(target_size);
    std::array<std::uint64_t, 4> near{};
    std::array<std::uint64_t, 768> same{};
    std::size_t near_next = 0;
    const auto remember = [&](std::uint64_t a) {
      near[near_next] = a;
      near_next = (near_next + 1) % near.size();
      same[a % same.size()] = a;
    };
    while (inst.ok && inst.p < inst.end) {
      const Code& code = table[inst.byte()];
      for (const Half& h : {code.first, code.second}) {
        if (h.type == 0) continue;
        const std::uint64_t size = h.size != 0 ? h.size : inst.number();
        if (h.type == 1) {  // ADD
          for (std::uint64_t k = 0; k < size; ++k) window.push_back(data.byte());
        } else if (h.type == 2) {  // RUN
          const std::uint8_t b = data.byte();
          window.insert(window.end(), size, b);
        } else {  // COPY
          const std::uint64_t here = segment_size + window.size();
          std::uint64_t a = 0;
          if (h.mode == 0) a = addr.number();
          else if (h.mode == 1) a = here - addr.number();
          else if (h.mode < 6) a = near[h.mode - 2] + addr.number();
          else a = same[(h.mode - 6) * 256 + addr.byte()];
          remember(a);
          for (std::uint64_t k = 0; k < size; ++k) {
            const std::uint64_t at = a + k;
            if (at < segment_size) window.push_back(segment[at]);
            else if (at - segment_size < window.size()) window.push_back(window[at - segment_size]);
            else {
              error = "the patch is damaged";
              return false;
            }
          }
        }
      }
    }
    if (!inst.ok || !data.ok || !addr.ok || window.size() != target_size) {
      error = "the patch is damaged";
      return false;
    }
    if ((indicator & 0x04) && adler32(window.data(), window.size()) != checksum) {
      error = "this patch is for another ROM";
      return false;
    }
    out.insert(out.end(), window.begin(), window.end());
  }
  if (!r.ok) {
    error = "the patch ends early";
    return false;
  }
  return true;
}

}  // namespace bd::app
