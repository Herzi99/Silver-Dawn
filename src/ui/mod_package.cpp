#include "ui/mod_package.h"

#include <algorithm>
#include <cstdio>
#include <cctype>
#include <fstream>
#include <memory>
#include <sstream>
#include <system_error>
#include <utility>

namespace bd::ui {
namespace {

// A JSON value, as far as a manifest needs: objects, arrays, strings,
// numbers (kept as their text), true, false, null.
struct Json {
  enum Kind { Null, Bool, Number, String, Array, Object } kind = Null;
  bool boolean = false;
  std::string text;  // String or Number.
  std::vector<Json> items;
  // An object's members: their names, and their values in the same order.
  std::vector<std::string> keys;
  std::vector<Json> values;

  const Json* get(std::string_view key) const {
    for (std::size_t i = 0; i < keys.size(); ++i)
      if (keys[i] == key) return &values[i];
    return nullptr;
  }
  std::string str(std::string_view key) const {
    const Json* v = get(key);
    return v != nullptr && v->kind == String ? v->text : std::string();
  }
};

class JsonReader {
 public:
  explicit JsonReader(std::string_view text) : text_(text) {}

  std::optional<Json> document() {
    Json value;
    space();
    if (!read(value, 0)) return std::nullopt;
    space();
    if (at_ != text_.size()) return std::nullopt;
    return value;
  }

 private:
  bool read(Json& out, int depth) {
    if (depth > 32) return false;
    space();
    const char c = peek();
    if (c == '{') {
      ++at_;
      out.kind = Json::Object;
      space();
      if (take('}')) return true;
      for (;;) {
        std::string key;
        space();
        if (!string(key)) return false;
        space();
        if (!take(':')) return false;
        Json value;
        if (!read(value, depth + 1)) return false;
        out.keys.push_back(std::move(key));
        out.values.push_back(std::move(value));
        space();
        if (take('}')) return true;
        if (!take(',')) return false;
      }
    }
    if (c == '[') {
      ++at_;
      out.kind = Json::Array;
      space();
      if (take(']')) return true;
      for (;;) {
        Json value;
        if (!read(value, depth + 1)) return false;
        out.items.push_back(std::move(value));
        space();
        if (take(']')) return true;
        if (!take(',')) return false;
      }
    }
    if (c == '"') {
      out.kind = Json::String;
      return string(out.text);
    }
    if (text_.substr(at_, 4) == "true") {
      at_ += 4;
      out.kind = Json::Bool;
      out.boolean = true;
      return true;
    }
    if (text_.substr(at_, 5) == "false") {
      at_ += 5;
      out.kind = Json::Bool;
      return true;
    }
    if (text_.substr(at_, 4) == "null") {
      at_ += 4;
      return true;
    }
    const std::size_t start = at_;
    while (at_ < text_.size() && (std::isdigit(static_cast<unsigned char>(text_[at_])) != 0 || text_[at_] == '-' ||
                                  text_[at_] == '+' || text_[at_] == '.' || text_[at_] == 'e' || text_[at_] == 'E'))
      ++at_;
    if (at_ == start) return false;
    out.kind = Json::Number;
    out.text = std::string(text_.substr(start, at_ - start));
    return true;
  }

  // A string, its escapes undone (\u as UTF-8; a surrogate pair joined).
  bool string(std::string& out) {
    if (!take('"')) return false;
    while (at_ < text_.size()) {
      const char c = text_[at_++];
      if (c == '"') return true;
      if (c != '\\') {
        out += c;
        continue;
      }
      if (at_ >= text_.size()) return false;
      const char e = text_[at_++];
      switch (e) {
        case 'n': out += '\n'; break;
        case 't': out += '\t'; break;
        case 'r': out += '\r'; break;
        case 'b': out += '\b'; break;
        case 'f': out += '\f'; break;
        case 'u': {
          std::uint32_t code = 0;
          if (!hex4(code)) return false;
          if (code >= 0xD800 && code < 0xDC00 && text_.substr(at_, 2) == "\\u") {
            at_ += 2;
            std::uint32_t low = 0;
            if (!hex4(low)) return false;
            code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00);
          }
          if (code < 0x80) {
            out += static_cast<char>(code);
          } else if (code < 0x800) {
            out += static_cast<char>(0xC0 | (code >> 6));
            out += static_cast<char>(0x80 | (code & 0x3F));
          } else if (code < 0x10000) {
            out += static_cast<char>(0xE0 | (code >> 12));
            out += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (code & 0x3F));
          } else {
            out += static_cast<char>(0xF0 | (code >> 18));
            out += static_cast<char>(0x80 | ((code >> 12) & 0x3F));
            out += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (code & 0x3F));
          }
          break;
        }
        default: out += e; break;  // \" \\ \/
      }
    }
    return false;
  }

  bool hex4(std::uint32_t& code) {
    if (at_ + 4 > text_.size()) return false;
    for (int i = 0; i < 4; ++i) {
      const char h = text_[at_++];
      code <<= 4;
      if (h >= '0' && h <= '9') code |= static_cast<std::uint32_t>(h - '0');
      else if (h >= 'a' && h <= 'f') code |= static_cast<std::uint32_t>(h - 'a' + 10);
      else if (h >= 'A' && h <= 'F') code |= static_cast<std::uint32_t>(h - 'A' + 10);
      else return false;
    }
    return true;
  }

  void space() {
    while (at_ < text_.size() && std::isspace(static_cast<unsigned char>(text_[at_])) != 0) ++at_;
  }
  char peek() const { return at_ < text_.size() ? text_[at_] : '\0'; }
  bool take(char c) {
    if (peek() != c) return false;
    ++at_;
    return true;
  }

  std::string_view text_;
  std::size_t at_ = 0;
};

bool is_sha1(std::string_view text) {
  return text.size() == 40 && std::all_of(text.begin(), text.end(), [](char c) {
           return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
         });
}

std::string lower(std::string text) {
  for (char& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return text;
}

bool fail(std::string* error, const std::string& why) {
  if (error != nullptr) *error = why;
  return false;
}

// The host of an http(s) URL, and its scheme.
bool split_url(std::string_view url, std::string_view& scheme, std::string_view& host) {
  const std::size_t colon = url.find("://");
  if (colon == std::string_view::npos) return false;
  scheme = url.substr(0, colon);
  const std::size_t start = colon + 3;
  std::size_t end = url.find_first_of("/?#", start);
  if (end == std::string_view::npos) end = url.size();
  host = url.substr(start, end - start);
  if (host.find('@') != std::string_view::npos) return false;  // No user names in a link.
  if (const std::size_t port = host.rfind(':'); port != std::string_view::npos && host.find(']') == std::string_view::npos)
    host = host.substr(0, port);
  return !host.empty();
}

}  // namespace

std::optional<ModManifest> parse_mod_manifest(std::string_view json, std::string* error) {
  const std::optional<Json> doc = JsonReader(json).document();
  if (!doc || doc->kind != Json::Object) {
    fail(error, "it is not JSON");
    return std::nullopt;
  }
  const Json& d = *doc;
  if (d.str("format") != kModFormat) {
    fail(error, "it is not a Silver Dusk mod manifest");
    return std::nullopt;
  }
  const Json* format_version = d.get("formatVersion");
  if (format_version == nullptr || format_version->kind != Json::Number || format_version->text != "1") {
    fail(error, "its format is of a newer Silver Dusk");
    return std::nullopt;
  }
  ModManifest m;
  m.id = d.str("id");
  m.name = d.str("name");
  m.author = d.str("author");
  m.version = d.str("version");
  m.update = d.str("update");
  m.kind = d.str("kind");
  if (m.id.empty() || m.name.empty()) {
    fail(error, "it has no name");
    return std::nullopt;
  }
  if (!parse_mod_version(m.version)) {
    fail(error, "its version is not one");
    return std::nullopt;
  }
  if (!m.update.empty() && parse_update_source(m.update).kind == ModUpdateSource::None) {
    fail(error, "its update source is not a GitHub repository or an https address");
    return std::nullopt;
  }
  if (const Json* desc = d.get("description"); desc != nullptr && desc->kind == Json::Object)
    for (std::size_t i = 0; i < desc->keys.size(); ++i)
      if (desc->values[i].kind == Json::String && !desc->values[i].text.empty())
        m.description[desc->keys[i]] = desc->values[i].text;
  const Json* patches = d.get("patches");
  if (patches == nullptr || patches->kind != Json::Array || patches->items.empty()) {
    fail(error, "it has no patches");
    return std::nullopt;
  }
  for (const Json& p : patches->items) {
    if (p.kind != Json::Object) {
      fail(error, "a patch is not described");
      return std::nullopt;
    }
    ModPatch patch;
    patch.release = p.str("release");
    patch.game = p.str("game");
    patch.file = p.str("file");
    patch.url = p.str("url");
    patch.sha1 = lower(p.str("sha1"));
    patch.source = lower(p.str("source"));
    patch.target = lower(p.str("target"));
    if (const Json* size = p.get("size"); size != nullptr && size->kind == Json::Number)
      patch.size = std::strtoull(size->text.c_str(), nullptr, 10);
    if (release_of_game(patch.game) != patch.release || patch.release.empty()) {
      fail(error, "a patch is for no release of the game");
      return std::nullopt;
    }
    if (patch.file.empty() || patch.file.find_first_of("/\\:") != std::string::npos || patch.file == "." ||
        patch.file == "..") {
      fail(error, "a patch's file name has a folder in it");
      return std::nullopt;
    }
    if (!is_sha1(patch.sha1) || !is_sha1(patch.source) || !is_sha1(patch.target)) {
      fail(error, "a patch has no checksums");
      return std::nullopt;
    }
    if (!patch.url.empty() && !allowed_url(patch.url)) {
      fail(error, "a patch's address is not https");
      return std::nullopt;
    }
    if (patch_for_release(m, patch.release) != nullptr) {
      fail(error, "it has two patches for one release");
      return std::nullopt;
    }
    m.patches.push_back(std::move(patch));
  }
  return m;
}

std::string release_of_game(std::string_view game_code) {
  if (game_code == "BO5P") return "EU";
  if (game_code == "BO5E") return "US";
  return {};
}

std::string release_of_clean_sha1(std::string_view sha1) {
  if (sha1 == kCleanEuropeSha1) return "EU";
  if (sha1 == kCleanAmericaSha1) return "US";
  return {};
}

const ModPatch* patch_for_release(const ModManifest& manifest, std::string_view release) {
  for (const ModPatch& p : manifest.patches)
    if (p.release == release) return &p;
  return nullptr;
}

std::string releases_text(const ModManifest& manifest) {
  std::string text;
  for (const ModPatch& p : manifest.patches) text += (text.empty() ? "" : ", ") + p.release;
  return text;
}

std::string description_in(const ModManifest& manifest, std::string_view language) {
  if (auto it = manifest.description.find(std::string(language)); it != manifest.description.end()) return it->second;
  if (auto it = manifest.description.find("en"); it != manifest.description.end()) return it->second;
  return manifest.description.empty() ? std::string() : manifest.description.begin()->second;
}

std::optional<ModVersion> parse_mod_version(std::string_view text) {
  if (!text.empty() && (text[0] == 'v' || text[0] == 'V')) text.remove_prefix(1);
  ModVersion v;
  int* parts[3] = {&v.major, &v.minor, &v.patch};
  std::size_t at = 0;
  for (int i = 0; i < 3; ++i) {
    if (i > 0 && (at >= text.size() || text[at++] != '.')) return std::nullopt;
    const std::size_t start = at;
    long value = 0;
    while (at < text.size() && std::isdigit(static_cast<unsigned char>(text[at])) != 0 && at - start < 9)
      value = value * 10 + (text[at++] - '0');
    if (at == start || (text[start] == '0' && at - start > 1)) return std::nullopt;
    *parts[i] = static_cast<int>(value);
  }
  if (at < text.size() && text[at] == '-') {
    ++at;
    std::string part;
    for (; at <= text.size(); ++at) {
      const char c = at < text.size() ? text[at] : '.';
      if (c == '.' || c == '+') {
        if (part.empty()) return std::nullopt;
        v.pre.push_back(part);
        part.clear();
        if (c == '+') break;
        continue;
      }
      if (std::isalnum(static_cast<unsigned char>(c)) == 0 && c != '-') return std::nullopt;
      part += c;
    }
    if (at < text.size() && text[at] == '+') at = text.size();  // Build data: not compared.
  } else if (at < text.size() && text[at] == '+') {
    at = text.size();
  }
  if (at < text.size()) return std::nullopt;
  return v;
}

bool mod_version_newer(const ModVersion& a, const ModVersion& b) {
  if (a.major != b.major) return a.major > b.major;
  if (a.minor != b.minor) return a.minor > b.minor;
  if (a.patch != b.patch) return a.patch > b.patch;
  if (a.pre.empty() != b.pre.empty()) return a.pre.empty();  // A release, after its pre-releases.
  const auto numeric = [](const std::string& s) {
    return !s.empty() && std::all_of(s.begin(), s.end(), [](char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; });
  };
  for (std::size_t i = 0; i < std::min(a.pre.size(), b.pre.size()); ++i) {
    const std::string &x = a.pre[i], &y = b.pre[i];
    if (x == y) continue;
    const bool nx = numeric(x), ny = numeric(y);
    if (nx && ny) return x.size() != y.size() ? x.size() > y.size() : x > y;
    if (nx != ny) return !nx;  // Words after numbers.
    return x > y;
  }
  return a.pre.size() > b.pre.size();
}

bool mod_version_newer(std::string_view a, std::string_view b) {
  const std::optional<ModVersion> va = parse_mod_version(a), vb = parse_mod_version(b);
  return va && vb && mod_version_newer(*va, *vb);
}

bool allowed_url(std::string_view url, bool local) {
  std::string_view scheme, host;
  if (!split_url(url, scheme, host)) return false;
  if (scheme == "https") return true;
  return local && scheme == "http" && (host == "127.0.0.1" || host == "localhost");
}

ModUpdateSource parse_update_source(std::string_view text, bool local) {
  ModUpdateSource source;
  while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back())) != 0) text.remove_suffix(1);
  while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front())) != 0) text.remove_prefix(1);
  const auto name_ok = [](std::string_view s) {
    return !s.empty() && s != "." && s != ".." && std::all_of(s.begin(), s.end(), [](char c) {
      return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '-' || c == '_' || c == '.';
    });
  };
  std::string_view path;
  if (text.starts_with("github:")) {
    path = text.substr(7);
  } else if (text.starts_with("https://github.com/")) {
    path = text.substr(19);
  } else {
    std::string_view scheme, host;
    if (allowed_url(text, local) && split_url(text, scheme, host)) {
      std::string_view bare = text.substr(0, text.find_first_of("?#"));
      if (lower(std::string(bare)).ends_with(".json")) {
        source.kind = ModUpdateSource::Manifest;
        source.url = std::string(text);
      }
    }
    return source;
  }
  const std::size_t slash = path.find('/');
  if (slash == std::string_view::npos) return source;
  std::string_view owner = path.substr(0, slash), repo = path.substr(slash + 1);
  repo = repo.substr(0, repo.find('/'));
  if (repo.ends_with(".git")) repo.remove_suffix(4);
  if (!name_ok(owner) || !name_ok(repo)) return source;
  source.kind = ModUpdateSource::GitHub;
  source.owner = std::string(owner);
  source.repo = std::string(repo);
  return source;
}

std::string github_latest_api(const ModUpdateSource& source) {
  return "https://api.github.com/repos/" + source.owner + "/" + source.repo + "/releases/latest";
}

std::string url_beside(std::string_view manifest_url, std::string_view file) {
  std::string_view bare = manifest_url.substr(0, manifest_url.find_first_of("?#"));
  const std::size_t slash = bare.rfind('/');
  if (slash == std::string_view::npos || slash < bare.find("://") + 3) return {};
  return std::string(bare.substr(0, slash + 1)) + std::string(file);
}

const ReleaseAsset* manifest_asset(const Release& release) {
  for (const ReleaseAsset& a : release.assets)
    if (lower(a.name).ends_with(".sdmod.json")) return &a;
  return nullptr;
}

std::optional<Release> parse_latest_release(std::string_view json) {
  const std::optional<std::vector<Release>> list = parse_releases("[" + std::string(json) + "]");
  if (!list || list->size() != 1 || (*list)[0].tag.empty()) return std::nullopt;
  return (*list)[0];
}

std::string patch_download_url(const ModPatch& patch, const std::string& manifest_url, const Release* release) {
  if (!patch.url.empty()) return patch.url;
  if (release != nullptr) {
    const ReleaseAsset* asset = asset_named(*release, patch.file);
    return asset != nullptr ? asset->url : std::string();
  }
  return url_beside(manifest_url, patch.file);
}

std::filesystem::path installed_mods_file(const std::filesystem::path& user_data) { return user_data / "mods.txt"; }

std::vector<InstalledMod> parse_installed_mods(std::string_view text) {
  std::vector<InstalledMod> mods;
  std::size_t at = 0;
  while (at < text.size()) {
    std::size_t end = text.find('\n', at);
    if (end == std::string_view::npos) end = text.size();
    std::string_view line = text.substr(at, end - at);
    at = end + 1;
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    std::vector<std::string> fields;
    std::size_t from = 0;
    for (;;) {
      const std::size_t tab = line.find('\t', from);
      fields.emplace_back(line.substr(from, tab == std::string_view::npos ? std::string_view::npos : tab - from));
      if (tab == std::string_view::npos) break;
      from = tab + 1;
    }
    if (fields.size() == 7) {
      if (fields[6] != "story" && !fields[6].empty()) continue;
    } else if (fields.size() != 6) {
      continue;
    }
    if (fields[0].empty() || !parse_mod_version(fields[1]) ||
        (fields[2] != "EU" && fields[2] != "US") || fields[5].empty())
      continue;
    InstalledMod mod;
    mod.id = fields[0];
    mod.version = fields[1];
    mod.release = fields[2];
    mod.update = fields[3];
    mod.name = fields[4];
    mod.rom = std::filesystem::path(std::u8string(fields[5].begin(), fields[5].end()));
    if (fields.size() == 7) mod.kind = fields[6];
    mods.push_back(std::move(mod));
  }
  return mods;
}

std::string installed_mods_text(const std::vector<InstalledMod>& mods) {
  const auto clean = [](std::string s) {
    std::replace(s.begin(), s.end(), '\t', ' ');
    std::replace(s.begin(), s.end(), '\n', ' ');
    std::replace(s.begin(), s.end(), '\r', ' ');
    return s;
  };
  std::string text;
  for (const InstalledMod& m : mods) {
    const std::u8string rom = m.rom.u8string();
    text += clean(m.id) + '\t' + clean(m.version) + '\t' + clean(m.release) + '\t' + clean(m.update) + '\t' +
            clean(m.name) + '\t' + clean(std::string(rom.begin(), rom.end())) +
            (m.kind.empty() ? std::string() : '\t' + clean(m.kind)) + '\n';
  }
  return text;
}

std::vector<InstalledMod> read_installed_mods(const std::filesystem::path& file) {
  std::ifstream in(file, std::ios::binary);
  if (!in) return {};
  std::ostringstream text;
  text << in.rdbuf();
  return parse_installed_mods(text.str());
}

bool write_installed_mods(const std::filesystem::path& file, const std::vector<InstalledMod>& mods) {
  std::error_code ec;
  std::filesystem::create_directories(file.parent_path(), ec);
  const std::filesystem::path temp = file.string() + ".new";
  {
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out << installed_mods_text(mods);
    if (!out) return false;
  }
  std::filesystem::rename(temp, file, ec);
  return !ec;
}

std::vector<InstalledMod> with_installed_mod(std::vector<InstalledMod> mods, const InstalledMod& mod) {
  std::erase_if(mods, [&](const InstalledMod& m) { return m.id == mod.id && m.release == mod.release; });
  mods.insert(mods.begin(), mod);
  return mods;
}

std::optional<ModUpdateFound> mod_update_from(const InstalledMod& installed, const ModManifest& manifest,
                                              const std::string& manifest_url, const Release* release,
                                              std::string* why) {
  const auto no = [&](const std::string& text) -> std::optional<ModUpdateFound> {
    if (why != nullptr) *why = text;
    return std::nullopt;
  };
  if (manifest.id != installed.id) return no("its source names another mod (" + manifest.id + ")");
  if (!mod_version_newer(manifest.version, installed.version))
    return no("up to date (" + installed.version + ", newest " + manifest.version + ")");
  const ModPatch* patch = patch_for_release(manifest, installed.release);
  if (patch == nullptr)
    return no("version " + manifest.version + " has no patch for the " + installed.release + " release");
  ModUpdateFound found;
  found.installed = installed;
  found.manifest = manifest;
  found.patch_url = patch_download_url(*patch, manifest_url, release);
  if (release != nullptr)
    if (const ReleaseAsset* asset = asset_named(*release, patch->file); asset != nullptr) found.patch_sha256 = asset->sha256;
  if (found.patch_url.empty()) return no("version " + manifest.version + "'s patch is not published");
  if (!allowed_url(found.patch_url, manifest_url.starts_with("http://")))
    return no("version " + manifest.version + "'s patch is not on https");
  return found;
}

bool newest_save_flags(const std::vector<std::uint8_t>& save, std::vector<std::uint8_t>& flags, int& area) {
  const auto u32 = [&](std::size_t o) {
    return save[o] | (save[o + 1] << 8) | (save[o + 2] << 16) | (static_cast<std::uint32_t>(save[o + 3]) << 24);
  };
  std::size_t best = std::string::npos;
  std::uint32_t newest = 0;
  for (std::size_t o = 0; o + kSaveBlock <= save.size(); o += kSaveBlock) {
    if (std::string_view(reinterpret_cast<const char*>(save.data() + o), 8) != "TLMCDDSG") continue;
    const std::uint32_t n = u32(o + 0x14);
    if (best == std::string::npos || n > newest) {
      best = o;
      newest = n;
    }
  }
  if (best == std::string::npos) return false;
  flags.assign(save.begin() + static_cast<std::ptrdiff_t>(best + kSaveFlagsAt),
               save.begin() + static_cast<std::ptrdiff_t>(best + kSaveFlagsAt + 1024));
  area = save[best + kSaveAreaAt] | (save[best + kSaveAreaAt + 1] << 8);
  return true;
}

std::string original_save_problem(const std::vector<std::uint8_t>& save) {
  std::vector<std::uint8_t> flags;
  int area = 0;
  if (!newest_save_flags(save, flags, area)) return "it holds no saved game";
  for (std::uint32_t n = 0; n < 8192; ++n) {
    const bool own = (n >= 0x1000 && n < 0x1400) || (n >= 0x1C00 && n < 0x1E00);
    if (own && ((flags[n / 8] >> (n % 8)) & 1u) != 0) {
      char text[96];
      std::snprintf(text, sizeof text, "it was played with a mod (story flag %#x, which only mods set)", n);
      return text;
    }
  }
  if (area >= 448 && area <= 463 && area != 458) return "it was saved in a mod's own town";
  return {};
}

}  // namespace bd::ui
