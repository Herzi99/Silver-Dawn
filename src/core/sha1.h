// SHA-1 (FIPS 180-4), for the mod packages of Silver Dusk, which name a ROM
// and a patch by their SHA-1 (as the lists of ROM dumps do). Not for
// anything where SHA-1's weakness against made collisions would matter: a
// patch is checked against the manifest that came with it.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

#include "core/bytes.h"

namespace bd {

class Sha1 {
 public:
  Sha1();
  void update(const std::uint8_t* data, std::size_t size);
  void update(ByteSpan data) { update(data.data(), data.size()); }
  // The digest; the hash cannot be updated after.
  std::array<std::uint8_t, 20> finish();

 private:
  void block(const std::uint8_t* p);
  std::array<std::uint32_t, 5> state_;
  std::array<std::uint8_t, 64> buffer_{};
  std::size_t buffered_ = 0;
  std::uint64_t length_ = 0;  // In bytes.
};

// The SHA-1 of `data` as 40 lowercase hexadecimal digits.
std::string sha1_hex(ByteSpan data);

}  // namespace bd
