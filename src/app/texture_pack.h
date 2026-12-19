// Texture packs (Silver Dawn): pictures the player puts in the "textures"
// folder of the user data folder, each drawn in place of one of the game's
// 3D textures. A picture is named as the asset dump names the texture
// (debug/asset_dump.h): <hash>_<width>x<height>.png, the hash and the size
// the DS's, and is 2, 4 or 8 times that size each way (or the same size, as
// a picture painted over at the DS's resolution). Pictures go in any
// folder below "textures", so that a pack can be kept in a folder of its
// own.
//
// Nothing of the game comes with the program: a pack is made by the player
// from the textures the dump writes, on their own computer.
#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

#include "nds/polygon_renderer.h"

namespace bd::app {

class TexturePack {
 public:
  // Finds the pictures in `folder` (and below); none when there is none.
  // With `more`, they are added to those found before.
  void scan(const std::filesystem::path& folder, bool more = false);
  std::size_t size() const { return files_.size(); }

  // The picture for a texture, read on first use; nothing when there is
  // none or it cannot be used (logged once). Safe from any thread.
  nds::PolygonRenderer::Replacement find(std::uint64_t hash, int width, int height);

  // The name a picture for that texture has.
  static std::string file_name(std::uint64_t hash, int width, int height);

 private:
  struct Entry {
    std::filesystem::path file;
    int width = 0, height = 0;
    bool read = false;
    nds::PolygonRenderer::Replacement replacement;
  };
  std::mutex mutex_;
  std::unordered_map<std::uint64_t, Entry> files_;
};

}  // namespace bd::app
