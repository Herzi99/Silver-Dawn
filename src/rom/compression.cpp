#include "rom/compression.h"

#include <algorithm>
#include <cstddef>
#include <string>

namespace bd::rom {
namespace {

Error corrupt(const char* scheme, const char* what) {
  return Error{ErrorCode::Corrupt, std::string(scheme) + " stream is corrupt: " + what};
}

struct LzHeader {
  std::size_t size;      // Decompressed size.
  std::size_t data_pos;  // Offset of the first flag byte.
};

// Shared header of the forward LZ variants: a type byte, a 24-bit size, and a
// 32-bit size when the 24-bit field is zero.
Result<LzHeader> read_lz_header(ByteSpan in, std::uint8_t type, const char* scheme) {
  if (in.size() < 4) return corrupt(scheme, "missing header");
  if (in[0] != type) return corrupt(scheme, "wrong type byte");
  std::uint64_t size = le32(in, 0) >> 8;
  std::size_t pos = 4;
  if (size == 0) {
    if (in.size() < 8) return corrupt(scheme, "missing extended size");
    size = le32(in, 4);
    pos = 8;
  }
  if (size > kMaxDecompressedSize) {
    return Error{ErrorCode::Unsupported,
                 std::string(scheme) + " stream declares an implausibly large size"};
  }
  return LzHeader{static_cast<std::size_t>(size), pos};
}

// Appends `length` bytes copied from `distance` bytes behind the write
// position. Overlapping copies are legal and repeat the pattern.
bool copy_back(std::vector<std::uint8_t>& out, std::size_t size, std::size_t distance,
               std::size_t length) {
  if (distance > out.size() || length > size - out.size()) return false;
  for (std::size_t i = 0; i < length; ++i) out.push_back(out[out.size() - distance]);
  return true;
}

}  // namespace

Result<std::vector<std::uint8_t>> lz10_decompress(ByteSpan in) {
  static constexpr char kScheme[] = "LZ10";
  auto header = read_lz_header(in, 0x10, kScheme);
  if (!header) return header.error();
  const std::size_t size = header.value().size;
  std::size_t pos = header.value().data_pos;

  std::vector<std::uint8_t> out;
  out.reserve(size);
  while (out.size() < size) {
    if (pos >= in.size()) return corrupt(kScheme, "input ends early");
    const std::uint8_t flags = in[pos++];
    for (int bit = 7; bit >= 0 && out.size() < size; --bit) {
      if ((flags >> bit) & 1) {
        if (in.size() - pos < 2) return corrupt(kScheme, "input ends inside a back-reference");
        const std::uint8_t b0 = in[pos++];
        const std::uint8_t b1 = in[pos++];
        const std::size_t length = (b0 >> 4) + 3u;
        const std::size_t distance = (((b0 & 0x0Fu) << 8) | b1) + 1u;
        if (!copy_back(out, size, distance, length))
          return corrupt(kScheme, "back-reference out of bounds");
      } else {
        if (pos >= in.size()) return corrupt(kScheme, "input ends early");
        out.push_back(in[pos++]);
      }
    }
  }
  return out;
}

Result<std::vector<std::uint8_t>> lz11_decompress(ByteSpan in) {
  static constexpr char kScheme[] = "LZ11";
  auto header = read_lz_header(in, 0x11, kScheme);
  if (!header) return header.error();
  const std::size_t size = header.value().size;
  std::size_t pos = header.value().data_pos;

  std::vector<std::uint8_t> out;
  out.reserve(size);
  while (out.size() < size) {
    if (pos >= in.size()) return corrupt(kScheme, "input ends early");
    const std::uint8_t flags = in[pos++];
    for (int bit = 7; bit >= 0 && out.size() < size; --bit) {
      if (!((flags >> bit) & 1)) {
        if (pos >= in.size()) return corrupt(kScheme, "input ends early");
        out.push_back(in[pos++]);
        continue;
      }
      if (pos >= in.size()) return corrupt(kScheme, "input ends inside a back-reference");
      const std::uint8_t b0 = in[pos];
      // The top nibble selects one of three token widths.
      const std::size_t width = (b0 >> 4) == 0 ? 3u : (b0 >> 4) == 1 ? 4u : 2u;
      if (in.size() - pos < width) return corrupt(kScheme, "input ends inside a back-reference");
      const std::uint8_t b1 = in[pos + 1];
      std::size_t length = 0;
      std::size_t distance = 0;
      if (width == 3) {
        const std::uint8_t b2 = in[pos + 2];
        length = (((b0 & 0x0Fu) << 4) | (b1 >> 4)) + 0x11u;
        distance = (((b1 & 0x0Fu) << 8) | b2) + 1u;
      } else if (width == 4) {
        const std::uint8_t b2 = in[pos + 2];
        const std::uint8_t b3 = in[pos + 3];
        length = (((b0 & 0x0Fu) << 12) | (static_cast<std::size_t>(b1) << 4) | (b2 >> 4)) + 0x111u;
        distance = (((b2 & 0x0Fu) << 8) | b3) + 1u;
      } else {
        length = (b0 >> 4) + 1u;
        distance = (((b0 & 0x0Fu) << 8) | b1) + 1u;
      }
      pos += width;
      if (!copy_back(out, size, distance, length))
        return corrupt(kScheme, "back-reference out of bounds");
    }
  }
  return out;
}

Result<std::vector<std::uint8_t>> lz40_decompress(ByteSpan in, std::size_t* consumed) {
  static constexpr char kScheme[] = "LZ40";
  auto header = read_lz_header(in, 0x40, kScheme);
  if (!header) return header.error();
  const std::size_t size = header.value().size;
  std::size_t pos = header.value().data_pos;

  std::vector<std::uint8_t> out;
  out.reserve(size);
  while (out.size() < size) {
    if (pos >= in.size()) return corrupt(kScheme, "input ends early");
    // Flag bytes are stored negated; undo that so a set bit means
    // "back-reference", most significant bit first.
    const std::uint32_t flags = (0x100u - in[pos++]) & 0xFFu;
    for (int bit = 7; bit >= 0 && out.size() < size; --bit) {
      if (!((flags >> bit) & 1)) {
        if (pos >= in.size()) return corrupt(kScheme, "input ends early");
        out.push_back(in[pos++]);
        continue;
      }
      if (in.size() - pos < 2) return corrupt(kScheme, "input ends inside a back-reference");
      const std::uint32_t word = le16(in, pos);
      pos += 2;
      const std::size_t distance = word >> 4;
      std::size_t length = word & 0x0Fu;
      if (length == 0) {
        if (pos >= in.size()) return corrupt(kScheme, "input ends inside a back-reference");
        length = in[pos++] + 0x10u;
      } else if (length == 1) {
        if (in.size() - pos < 2) return corrupt(kScheme, "input ends inside a back-reference");
        length = le16(in, pos) + 0x110u;
        pos += 2;
      }
      // The final back-reference may run past the declared size; the excess
      // is discarded.
      length = std::min(length, size - out.size());
      if (distance == 0 || !copy_back(out, size, distance, length))
        return corrupt(kScheme, "back-reference out of bounds");
    }
  }
  if (consumed != nullptr) *consumed = pos;
  return out;
}

Result<std::vector<std::uint8_t>> lz40_decompress_file(ByteSpan in) {
  std::size_t consumed = 0;
  auto decoded = lz40_decompress(in, &consumed);
  if (decoded && in.size() - consumed > kLz40MaxPadding)
    return Error{ErrorCode::Corrupt, "LZ40 stream ends well before the end of the file"};
  return decoded;
}

std::vector<std::uint8_t> lz40_compress(ByteSpan in) {
  constexpr std::size_t kFarthest = 0xFFF, kLongest = 0x110 + 0xFFFF;
  const std::size_t n = in.size();
  // The longest match at each place, and how far back it is: of the last
  // kLz40ChainSteps places with the same two bytes.
  std::vector<std::int32_t> latest(1u << 16, -1), before(n, -1);
  std::vector<std::uint32_t> longest(n, 0), distance(n, 0);
  for (std::size_t at = 0; at + 1 < n; ++at) {
    const std::size_t pair = static_cast<std::size_t>(in[at]) | static_cast<std::size_t>(in[at + 1]) << 8;
    const std::size_t most = std::min(kLongest, n - at);
    std::size_t best = 0, steps = 0;
    for (std::int32_t from = latest[pair]; from >= 0 && at - static_cast<std::size_t>(from) <= kFarthest &&
                                           steps < kLz40ChainSteps;
         from = before[static_cast<std::size_t>(from)], ++steps) {
      std::size_t length = 0;
      while (length < most && in[static_cast<std::size_t>(from) + length] == in[at + length]) ++length;
      if (length > best) {
        best = length;
        distance[at] = static_cast<std::uint32_t>(at - static_cast<std::size_t>(from));
        if (length == most) break;
      }
    }
    longest[at] = static_cast<std::uint32_t>(best);
    before[at] = latest[pair];
    latest[pair] = static_cast<std::int32_t>(at);
  }
  // The fewest bits from each place to the end, from the end back: a
  // literal is 9 (its flag and its byte), a back-reference 17, 25 or 33 by
  // its length (2 to 15, to 271, longer). Any length up to the longest match
  // can be taken; within a kind of length, the cost is the same.
  const auto bits = [](std::size_t length) -> std::uint64_t { return length < 0x10 ? 17 : length < 0x110 ? 25 : 33; };
  std::vector<std::uint64_t> cost(n + 1, 0);
  std::vector<std::uint32_t> take(n, 1);
  for (std::size_t at = n; at-- > 0;) {
    std::uint64_t best = 9 + cost[at + 1];
    std::uint32_t taken = 1;
    const std::size_t most = longest[at];
    const auto consider = [&](std::size_t length) {
      const std::uint64_t c = bits(length) + cost[at + length];
      if (c < best) {
        best = c;
        taken = static_cast<std::uint32_t>(length);
      }
    };
    for (std::size_t length = 2; length <= std::min<std::size_t>(most, 0x10F); ++length) consider(length);
    if (most >= 0x110) {
      consider(0x110);
      consider(most);
    }
    cost[at] = best;
    take[at] = taken;
  }

  std::vector<std::uint8_t> out;
  out.reserve(n / 2 + 16);
  // The header: the type, and the size in 24 bits, or 0 and the size in 32.
  const bool extended = n == 0 || n > 0xFFFFFF;
  out.push_back(0x40);
  for (int shift = 0; shift < 24; shift += 8) out.push_back(static_cast<std::uint8_t>(extended ? 0 : n >> shift));
  if (extended)
    for (int shift = 0; shift < 32; shift += 8) out.push_back(static_cast<std::uint8_t>(n >> shift));
  std::size_t flags_at = 0;
  unsigned bit = 0;
  std::vector<std::size_t> flag_bytes;
  const auto token = [&](bool reference) {
    if (bit == 0) {
      flags_at = out.size();
      flag_bytes.push_back(flags_at);
      out.push_back(0);
      bit = 0x80;
    }
    if (reference) out[flags_at] = static_cast<std::uint8_t>(out[flags_at] | bit);
    bit >>= 1;
  };
  for (std::size_t at = 0; at < n;) {
    const std::size_t length = take[at];
    if (length == 1) {
      token(false);
      out.push_back(in[at++]);
      continue;
    }
    token(true);
    // Lengths 2 to 15 in the word; longer ones in one byte more (+16) or
    // two (+272).
    const std::size_t code = length < 0x10 ? length : length < 0x110 ? 0 : 1;
    const std::size_t word = static_cast<std::size_t>(distance[at]) << 4 | code;
    out.push_back(static_cast<std::uint8_t>(word));
    out.push_back(static_cast<std::uint8_t>(word >> 8));
    if (code == 0) {
      out.push_back(static_cast<std::uint8_t>(length - 0x10));
    } else if (code == 1) {
      out.push_back(static_cast<std::uint8_t>(length - 0x110));
      out.push_back(static_cast<std::uint8_t>((length - 0x110) >> 8));
    }
    at += length;
  }
  // The end: a back-reference of distance 0 (the word 0), as the game's own
  // files end; the game's decoder stops there.
  token(true);
  out.push_back(0);
  out.push_back(0);
  // Flag bytes are stored negated.
  for (const std::size_t at : flag_bytes) out[at] = static_cast<std::uint8_t>(0x100u - out[at]);
  return out;
}

Result<std::vector<std::uint8_t>> blz_decompress(ByteSpan in) {
  static constexpr char kScheme[] = "BLZ";
  if (in.size() < 8) return corrupt(kScheme, "missing trailer");

  // Trailer: [compressed length : 24][trailer length : 8][extra length : 32].
  // Lengths are measured back from the end of the input.
  const std::uint32_t word = le32(in, in.size() - 8);
  const std::uint64_t extra = le32(in, in.size() - 4);
  const std::size_t trailer_len = word >> 24;
  const std::size_t region_len = word & 0x00FFFFFFu;
  if (trailer_len < 8 || trailer_len > region_len || region_len > in.size())
    return corrupt(kScheme, "trailer lengths are inconsistent");

  const std::uint64_t out_size = in.size() + extra;
  if (out_size > kMaxDecompressedSize)
    return Error{ErrorCode::Unsupported, "BLZ stream declares an implausibly large size"};

  const std::size_t prefix_len = in.size() - region_len;  // Stored uncompressed.
  std::vector<std::uint8_t> out(static_cast<std::size_t>(out_size));
  for (std::size_t i = 0; i < prefix_len; ++i) out[i] = in[i];

  // Both cursors move towards the start of their buffers.
  std::size_t src = in.size() - trailer_len;
  std::size_t dst = out.size();
  while (src > prefix_len) {
    const std::uint8_t flags = in[--src];
    for (int bit = 7; bit >= 0 && src > prefix_len; --bit) {
      if (!((flags >> bit) & 1)) {
        if (dst <= prefix_len) return corrupt(kScheme, "output overruns the uncompressed prefix");
        out[--dst] = in[--src];
        continue;
      }
      if (src - prefix_len < 2) return corrupt(kScheme, "input ends inside a back-reference");
      const std::uint32_t pair = (static_cast<std::uint32_t>(in[src - 1]) << 8) | in[src - 2];
      src -= 2;
      const std::size_t length = (pair >> 12) + 3u;
      const std::size_t distance = (pair & 0x0FFFu) + 3u;
      if (length > dst - prefix_len)
        return corrupt(kScheme, "output overruns the uncompressed prefix");
      if (distance > out.size() - dst) return corrupt(kScheme, "back-reference out of bounds");
      for (std::size_t i = 0; i < length; ++i) {
        --dst;
        out[dst] = out[dst + distance];
      }
    }
  }
  if (dst != prefix_len) return corrupt(kScheme, "decoded size does not match the trailer");
  return out;
}

}  // namespace bd::rom
