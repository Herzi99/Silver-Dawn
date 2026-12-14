#include "gfx/png_file.h"

#include <cstring>
#include <fstream>
#include <iterator>
#include <system_error>

#include "stb_image.h"
#include "stb_image_write.h"

namespace bd::gfx {

namespace {

void append(void* context, void* data, int size) {
  auto* bytes = static_cast<std::vector<std::uint8_t>*>(context);
  const auto* from = static_cast<const std::uint8_t*>(data);
  bytes->insert(bytes->end(), from, from + size);
}

}  // namespace

std::vector<std::uint8_t> png_bytes(int width, int height, const std::uint32_t* rgba) {
  std::vector<std::uint8_t> bytes;
  if (width <= 0 || height <= 0 || rgba == nullptr) return bytes;
  // Bytes in the order red, green, blue, alpha, whatever the computer's
  // byte order.
  std::vector<std::uint8_t> pixels(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4);
  for (std::size_t i = 0; i < pixels.size() / 4; ++i) {
    const std::uint32_t p = rgba[i];
    pixels[i * 4 + 0] = static_cast<std::uint8_t>(p);
    pixels[i * 4 + 1] = static_cast<std::uint8_t>(p >> 8);
    pixels[i * 4 + 2] = static_cast<std::uint8_t>(p >> 16);
    pixels[i * 4 + 3] = static_cast<std::uint8_t>(p >> 24);
  }
  if (stbi_write_png_to_func(append, &bytes, width, height, 4, pixels.data(), width * 4) == 0) bytes.clear();
  return bytes;
}

Status write_png(const std::filesystem::path& file, int width, int height, const std::uint32_t* rgba) {
  const std::vector<std::uint8_t> bytes = png_bytes(width, height, rgba);
  if (bytes.empty()) return Error{ErrorCode::InvalidArgument, file.filename().string() + ": no picture to write"};
  std::filesystem::path part = file;
  part += ".part";
  std::error_code ec;
  {
    std::ofstream out(part, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!out) {
      out.close();
      std::filesystem::remove(part, ec);
      return Error{ErrorCode::Io, "cannot write " + part.string()};
    }
  }
  std::filesystem::rename(part, file, ec);
  if (ec) {
    std::filesystem::remove(part, ec);
    return Error{ErrorCode::Io, "cannot rename " + part.string() + ": " + ec.message()};
  }
  return {};
}

Result<PngPicture> read_png(const std::filesystem::path& file) {
  std::ifstream in(file, std::ios::binary);
  if (!in) return Error{ErrorCode::Io, "cannot read " + file.string()};
  const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  if (bytes.empty() || bytes.size() > (64u << 20)) return Error{ErrorCode::Corrupt, file.string() + ": not a picture"};
  int width = 0, height = 0, channels = 0;
  stbi_uc* pixels = stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()), &width, &height, &channels, 4);
  if (pixels == nullptr) return Error{ErrorCode::Corrupt, file.string() + ": " + stbi_failure_reason()};
  PngPicture picture;
  picture.width = width;
  picture.height = height;
  picture.rgba.resize(static_cast<std::size_t>(width) * static_cast<std::size_t>(height));
  for (std::size_t i = 0; i < picture.rgba.size(); ++i)
    picture.rgba[i] = pixels[i * 4] | static_cast<std::uint32_t>(pixels[i * 4 + 1]) << 8 |
                      static_cast<std::uint32_t>(pixels[i * 4 + 2]) << 16 | static_cast<std::uint32_t>(pixels[i * 4 + 3]) << 24;
  stbi_image_free(pixels);
  return picture;
}

}  // namespace bd::gfx
