#include "app/texture_pack.h"

#include <cinttypes>
#include <cstdio>
#include <string>
#include <system_error>

#include "core/log.h"
#include "gfx/png_file.h"

namespace bd::app {

std::string TexturePack::file_name(std::uint64_t hash, int width, int height) {
  char name[64];
  std::snprintf(name, sizeof name, "%016" PRIx64 "_%dx%d.png", hash, width, height);
  return name;
}

void TexturePack::scan(const std::filesystem::path& folder, bool more) {
  std::lock_guard lock(mutex_);
  if (!more) files_.clear();
  const std::size_t before = files_.size();
  std::error_code ec;
  if (!std::filesystem::is_directory(folder, ec)) return;
  for (std::filesystem::recursive_directory_iterator it(folder, ec), end; it != end && !ec; it.increment(ec)) {
    if (!it->is_regular_file(ec)) continue;
    const std::string name = it->path().filename().string();
    std::uint64_t hash = 0;
    int width = 0, height = 0;
    char rest[8] = {};
    // <16 hex digits>_<width>x<height>.png
    if (name.size() < 22 || std::sscanf(name.c_str(), "%16" SCNx64 "_%dx%d.%3s", &hash, &width, &height, rest) != 4 ||
        std::string(rest) != "png" || name[16] != '_' || width <= 0 || height <= 0 || width > 1024 || height > 1024)
      continue;
    Entry entry;
    entry.file = it->path();
    entry.width = width;
    entry.height = height;
    files_[hash] = std::move(entry);
  }
  if (files_.size() > before)
    log::info("3d", "texture pack: " + std::to_string(files_.size() - before) + " pictures in " + folder.string());
}

nds::PolygonRenderer::Replacement TexturePack::find(std::uint64_t hash, int width, int height) {
  std::lock_guard lock(mutex_);
  const auto it = files_.find(hash);
  if (it == files_.end() || it->second.width != width || it->second.height != height) return {};
  Entry& e = it->second;
  if (e.read) return e.replacement;
  e.read = true;
  auto picture = gfx::read_png(e.file);
  if (!picture) {
    log::warning("3d", "texture pack: " + picture.error().message);
    return {};
  }
  const gfx::PngPicture& p = picture.value();
  // Whole times the texture's size, the same each way: 1, 2, 4 or 8.
  int scale = 0;
  for (int k : {1, 2, 4, 8})
    if (p.width == width * k && p.height == height * k) scale = k;
  if (scale == 0) {
    log::warning("3d", "texture pack: " + e.file.string() + " is " + std::to_string(p.width) + " by " +
                           std::to_string(p.height) + ", not 1, 2, 4 or 8 times " + std::to_string(width) + " by " +
                           std::to_string(height));
    return {};
  }
  e.replacement.scale = scale;
  e.replacement.pixels = std::make_shared<const std::vector<std::uint32_t>>(p.rgba);
  return e.replacement;
}

}  // namespace bd::app
