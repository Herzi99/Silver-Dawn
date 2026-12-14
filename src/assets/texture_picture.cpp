#include "assets/texture_picture.h"

#include <string>
#include <vector>

#include "rom/compression.h"

namespace bd::assets {
namespace {

std::vector<std::uint8_t> contents(ByteSpan file) {
  if (!file.empty() && file[0] == 0x40)
    if (auto decoded = rom::lz40_decompress_file(file)) return std::move(decoded.value());
  return std::vector<std::uint8_t>(file.begin(), file.end());
}

Result<std::vector<std::uint8_t>> named(const rom::Rom& rom, std::string_view path) {
  const rom::NamedFile* file = rom.fs().find(path);
  if (file == nullptr) return Error{ErrorCode::NotFound, "the ROM has no " + std::string(path)};
  auto bytes = rom.file(file->file_id);
  if (!bytes) return bytes.error();
  return contents(bytes.value());
}

}  // namespace

Result<Picture> decode_texture(ByteSpan pixels, ByteSpan palette, int width, TextureFormat format) {
  const std::size_t per_byte = format == TextureFormat::Palette16 ? 2 : 1;
  const std::size_t count = pixels.size() * per_byte;
  if (width <= 0 || count == 0 || count % static_cast<std::size_t>(width) != 0)
    return Error{ErrorCode::Corrupt, "a texture of " + std::to_string(count) + " pixels, not rows of " + std::to_string(width)};
  const std::size_t colours = palette.size() / 2;
  Picture picture;
  picture.width = width;
  picture.height = static_cast<int>(count / static_cast<std::size_t>(width));
  picture.rgba.assign(count * 4, 0);
  for (std::size_t i = 0; i < count; ++i) {
    unsigned index = 0, alpha = 255;
    switch (format) {
      case TextureFormat::Palette16:
        index = (pixels[i / 2] >> (i % 2 * 4)) & 15;
        alpha = index == 0 ? 0 : 255;
        break;
      case TextureFormat::Palette256:
        index = pixels[i];
        alpha = index == 0 ? 0 : 255;
        break;
      case TextureFormat::A3I5:
        index = pixels[i] & 31;
        alpha = (pixels[i] >> 5) * 255 / 7;
        break;
    }
    if (index >= colours) continue;  // Left see-through.
    const unsigned colour = palette[index * 2] | static_cast<unsigned>(palette[index * 2 + 1]) << 8;
    picture.rgba[i * 4 + 0] = widen5(colour);
    picture.rgba[i * 4 + 1] = widen5(colour >> 5);
    picture.rgba[i * 4 + 2] = widen5(colour >> 10);
    picture.rgba[i * 4 + 3] = static_cast<std::uint8_t>(alpha);
  }
  return picture;
}

Result<Picture> read_texture(const rom::Rom& rom, std::string_view path, std::string_view palette_path, int width,
                             TextureFormat format) {
  auto pixels = named(rom, path);
  if (!pixels) return pixels.error();
  auto palette = named(rom, palette_path);
  if (!palette) return palette.error();
  auto picture = decode_texture(ByteSpan(pixels.value().data(), pixels.value().size()),
                                ByteSpan(palette.value().data(), palette.value().size()), width, format);
  if (!picture) return Error{picture.error().code, std::string(path) + ": " + picture.error().message};
  return picture;
}

}  // namespace bd::assets
