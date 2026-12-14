// Pictures the game keeps as 3D textures with their palette in another
// file: the faces of its characters (data/faces/NAME.bin, 64 by 64, a byte
// a pixel, with NAME_pltt.bin), and the pieces of its windows
// (data/window/NAME.bin with NAME.ntfp.bin). Each file is LZ40 compressed;
// the pixels are in rows from the top left, as the DS's texture formats lay
// them out. Colour 0 is see-through.
#pragma once

#include <string_view>

#include "assets/screen_picture.h"
#include "core/bytes.h"
#include "core/result.h"
#include "rom/rom.h"

namespace bd::assets {

enum class TextureFormat {
  Palette16,   // Four bits a pixel, the low ones first.
  Palette256,  // A byte a pixel.
  A3I5,        // A byte a pixel: the colour in the low five bits, how opaque in the top three.
};

Result<Picture> decode_texture(ByteSpan pixels, ByteSpan palette, int width, TextureFormat format);
Result<Picture> read_texture(const rom::Rom& rom, std::string_view path, std::string_view palette_path, int width,
                             TextureFormat format);
// The menus keep a texture and its palette in one file (data/menu): a count
// of parts, then for each its place (from that word) and size, 32 bits
// each; the pixels the first part, the palette the second.
Result<Picture> decode_chunked_texture(ByteSpan file, int width, TextureFormat format);
Result<Picture> read_chunked_texture(const rom::Rom& rom, std::string_view path, int width, TextureFormat format);

}  // namespace bd::assets
