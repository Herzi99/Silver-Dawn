#include "app/mod_install.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <system_error>

#include "app/vcdiff.h"
#include "core/sha1.h"

extern "C" char* stbi_zlib_decode_noheader_malloc(const char* buffer, int len, int* outlen);

namespace bd::app {
namespace fs = std::filesystem;
namespace {

constexpr std::uint64_t kMostFile = 512ull * 1024 * 1024;  // No package holds anything larger.

bool read_file(const fs::path& path, std::vector<std::uint8_t>& out) {
  std::error_code ec;
  const auto size = fs::file_size(path, ec);
  if (ec || size > kMostFile) return false;
  std::ifstream in(path, std::ios::binary);
  if (!in) return false;
  out.resize(static_cast<std::size_t>(size));
  return size == 0 || static_cast<bool>(in.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(size)));
}

std::string lower(std::string text) {
  for (char& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return text;
}

std::uint32_t le16(const std::vector<std::uint8_t>& d, std::size_t o) { return d[o] | (d[o + 1] << 8); }
std::uint32_t le32(const std::vector<std::uint8_t>& d, std::size_t o) {
  return d[o] | (d[o + 1] << 8) | (d[o + 2] << 16) | (static_cast<std::uint32_t>(d[o + 3]) << 24);
}

std::string utf8_name(const fs::path& path) {
  const std::u8string s = path.u8string();
  return std::string(s.begin(), s.end());
}

// The manifest's file in a set of files: mod.json, else the one .sdmod.json.
const std::vector<std::uint8_t>* manifest_in(const std::map<std::string, std::vector<std::uint8_t>>& files) {
  if (auto it = files.find("mod.json"); it != files.end()) return &it->second;
  const std::vector<std::uint8_t>* found = nullptr;
  for (const auto& [name, data] : files) {
    if (!lower(name).ends_with(".sdmod.json")) continue;
    if (found != nullptr) return nullptr;
    found = &data;
  }
  return found;
}

bool from_files(std::map<std::string, std::vector<std::uint8_t>> files, ModPackage& package, std::string& error) {
  const std::vector<std::uint8_t>* json = manifest_in(files);
  if (json == nullptr) {
    error = "no manifest (mod.json or a .sdmod.json) in it";
    return false;
  }
  std::string why;
  const std::optional<ui::ModManifest> manifest =
      ui::parse_mod_manifest(std::string_view(reinterpret_cast<const char*>(json->data()), json->size()), &why);
  if (!manifest) {
    error = "its manifest cannot be used: " + why;
    return false;
  }
  package.manifest = *manifest;
  package.files.clear();
  for (const ui::ModPatch& p : manifest->patches)
    if (auto it = files.find(p.file); it != files.end()) package.files[p.file] = std::move(it->second);
  return true;
}

}  // namespace

bool is_mod_package(const fs::path& path) {
  const std::string name = lower(utf8_name(path.filename()));
  if (name.ends_with(".sdmod") || name.ends_with(".zip") || name.ends_with(".sdmod.json") || name == "mod.json") return true;
  std::error_code ec;
  if (!fs::is_directory(path, ec)) return false;
  for (const fs::directory_entry& e : fs::directory_iterator(path, ec)) {
    const std::string n = lower(utf8_name(e.path().filename()));
    if (n == "mod.json" || n.ends_with(".sdmod.json")) return true;
  }
  return false;
}

bool read_zip(const std::vector<std::uint8_t>& zip, std::map<std::string, std::vector<std::uint8_t>>& files,
              std::string& error) {
  // The end of the central directory: its signature within the last 64 KB.
  std::size_t end = std::string::npos;
  for (std::size_t o = zip.size() >= 22 ? zip.size() - 22 : 0; zip.size() >= 22; --o) {
    if (le32(zip, o) == 0x06054b50u) {
      end = o;
      break;
    }
    if (o == 0 || zip.size() - o > 0x10000 + 22) break;
  }
  if (end == std::string::npos) {
    error = "it is not a zip";
    return false;
  }
  const std::uint32_t count = le16(zip, end + 10);
  std::size_t at = le32(zip, end + 16);
  for (std::uint32_t i = 0; i < count; ++i) {
    if (at + 46 > zip.size() || le32(zip, at) != 0x02014b50u) {
      error = "its list of files is broken";
      return false;
    }
    const std::uint32_t method = le16(zip, at + 10), packed = le32(zip, at + 20), size = le32(zip, at + 24);
    const std::uint32_t name_len = le16(zip, at + 28), extra_len = le16(zip, at + 30), note_len = le16(zip, at + 32);
    const std::uint32_t local = le32(zip, at + 42);
    if (at + 46 + name_len > zip.size()) {
      error = "its list of files is broken";
      return false;
    }
    std::string name(reinterpret_cast<const char*>(zip.data() + at + 46), name_len);
    at += 46 + name_len + extra_len + note_len;
    // Only files at the top or in one folder (a zip of a folder): their
    // names without the folder.
    if (name.empty() || name.back() == '/') continue;
    if (const std::size_t slash = name.rfind('/'); slash != std::string::npos) name = name.substr(slash + 1);
    if (name.find("..") != std::string::npos || name.find('\\') != std::string::npos) continue;
    if (local + 30 > zip.size() || le32(zip, local) != 0x04034b50u || size > kMostFile) {
      error = "a file in it is broken";
      return false;
    }
    const std::size_t data = local + 30 + le16(zip, local + 26) + le16(zip, local + 28);
    if (data + packed > zip.size()) {
      error = "a file in it is cut short";
      return false;
    }
    std::vector<std::uint8_t> out;
    if (method == 0) {
      out.assign(zip.begin() + static_cast<std::ptrdiff_t>(data), zip.begin() + static_cast<std::ptrdiff_t>(data + packed));
    } else if (method == 8) {
      int length = 0;
      char* inflated = stbi_zlib_decode_noheader_malloc(reinterpret_cast<const char*>(zip.data() + data),
                                                        static_cast<int>(packed), &length);
      if (inflated == nullptr) {
        error = "a file in it cannot be unpacked";
        return false;
      }
      out.assign(inflated, inflated + length);
      std::free(inflated);
    } else {
      error = "a file in it is packed in a way this program does not know";
      return false;
    }
    if (out.size() != size) {
      error = "a file in it is broken";
      return false;
    }
    files[name] = std::move(out);
  }
  return true;
}

bool read_mod_package(const fs::path& path, ModPackage& package, std::string& error) {
  std::error_code ec;
  std::map<std::string, std::vector<std::uint8_t>> files;
  const std::string name = lower(utf8_name(path.filename()));
  if (fs::is_directory(path, ec)) {
    for (const fs::directory_entry& e : fs::directory_iterator(path, ec)) {
      const std::string n = utf8_name(e.path().filename()), ln = lower(n);
      if (!e.is_regular_file(ec)) continue;
      if (ln == "mod.json" || ln.ends_with(".sdmod.json") || ln.ends_with(".xdelta")) {
        std::vector<std::uint8_t> data;
        if (read_file(e.path(), data)) files[n] = std::move(data);
      }
    }
  } else if (name.ends_with(".json")) {
    std::vector<std::uint8_t> json;
    if (!read_file(path, json)) {
      error = "it cannot be read";
      return false;
    }
    files[utf8_name(path.filename())] = std::move(json);
    if (!from_files(files, package, error)) return false;
    // The patches beside the manifest.
    for (const ui::ModPatch& p : package.manifest.patches) {
      std::vector<std::uint8_t> data;
      if (read_file(path.parent_path() / fs::path(std::u8string(p.file.begin(), p.file.end())), data))
        package.files[p.file] = std::move(data);
    }
    return true;
  } else {
    std::vector<std::uint8_t> zip;
    if (!read_file(path, zip)) {
      error = "it cannot be read";
      return false;
    }
    if (!read_zip(zip, files, error)) return false;
  }
  return from_files(std::move(files), package, error);
}

std::optional<std::string> sha1_of_file(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return std::nullopt;
  Sha1 hash;
  std::vector<std::uint8_t> buffer(1 << 20);
  while (in) {
    in.read(reinterpret_cast<char*>(buffer.data()), static_cast<std::streamsize>(buffer.size()));
    hash.update(buffer.data(), static_cast<std::size_t>(in.gcount()));
  }
  if (in.bad()) return std::nullopt;
  static const char* digits = "0123456789abcdef";
  std::string text;
  for (std::uint8_t byte : hash.finish()) {
    text += digits[byte >> 4];
    text += digits[byte & 15];
  }
  return text;
}

fs::path mod_rom_path(const fs::path& clean_rom, const ui::ModPatch& patch) {
  std::string stem = patch.file;
  if (lower(stem).ends_with(".xdelta")) stem.resize(stem.size() - 7);
  if (stem.empty()) stem = "mod";
  return clean_rom.parent_path() / fs::path(std::u8string(stem.begin(), stem.end()) + u8".nds");
}

bool install_mod_patch(const fs::path& clean_rom, const ui::ModPatch& patch, const std::vector<std::uint8_t>& patch_bytes,
                       const fs::path& out, std::string& error) {
  if (sha1_hex(ByteSpan(patch_bytes.data(), patch_bytes.size())) != patch.sha1) {
    error = "the patch " + patch.file + " is not the one its manifest names (its SHA-1 differs)";
    return false;
  }
  std::vector<std::uint8_t> source, patched;
  if (!read_file(clean_rom, source)) {
    error = "the ROM " + utf8_name(clean_rom) + " cannot be read";
    return false;
  }
  if (sha1_hex(ByteSpan(source.data(), source.size())) != patch.source) {
    error = "the ROM is not the unchanged one the patch is made for";
    return false;
  }
  if (!apply_vcdiff(source, patch_bytes, patched, error)) return false;
  source.clear();
  source.shrink_to_fit();
  if (sha1_hex(ByteSpan(patched.data(), patched.size())) != patch.target) {
    error = "the patched ROM is not the one the manifest names";
    return false;
  }
  if (out == clean_rom) {
    error = "the mod's ROM would take the place of the unchanged one";
    return false;
  }
  const fs::path temp = out.string() + ".new";
  {
    std::ofstream file(temp, std::ios::binary | std::ios::trunc);
    if (!file || !file.write(reinterpret_cast<const char*>(patched.data()), static_cast<std::streamsize>(patched.size()))) {
      error = "the mod's ROM cannot be written next to the ROM";
      std::error_code ec;
      fs::remove(temp, ec);
      return false;
    }
  }
  std::error_code ec;
  fs::rename(temp, out, ec);
  if (ec) {
    error = "the mod's ROM cannot be put in place: " + ec.message();
    fs::remove(temp, ec);
    return false;
  }
  return true;
}

std::size_t back_up_mod_save(const fs::path& user_data, const std::string& save_name, const std::string& id,
                             const std::string& version, std::string& error) {
  const fs::path saves = user_data / "saves";
  const fs::path folder = saves / ("before-" + id + "-" + version);
  std::size_t copied = 0;
  for (const std::string& name : {save_name, save_name + ".backup"}) {
    std::error_code ec;
    const fs::path from = saves / name, to = folder / name;
    if (!fs::is_regular_file(from, ec) || fs::exists(to, ec)) continue;
    fs::create_directories(folder, ec);
    if (fs::copy_file(from, to, ec) && !ec) {
      ++copied;
    } else {
      error = "the save " + name + " could not be copied: " + ec.message();
    }
  }
  return copied;
}

}  // namespace bd::app
