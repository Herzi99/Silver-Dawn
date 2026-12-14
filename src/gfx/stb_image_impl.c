/* The PNG reader of the stb libraries (third_party/stb/stb_image.h), for
   texture packs (src/nds/texture_pack.cpp through src/gfx/png_file.cpp):
   PNG only, from memory, compiled as it comes with the PNG writer. */
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#include "stb_image.h"
