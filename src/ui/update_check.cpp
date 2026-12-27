#include "ui/update_check.h"

#include <cctype>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace bd::ui {
namespace {

// A whole number at `at` (at most 9 digits), moving `at` past it.
std::optional<int> number(std::string_view text, std::size_t& at) {
  const std::size_t start = at;
  int value = 0;
  while (at < text.size() && std::isdigit(static_cast<unsigned char>(text[at])) != 0 && at - start < 9)
    value = value * 10 + (text[at++] - '0');
  if (at == start) return std::nullopt;
  return value;
}

// Reads JSON as far as the API's list of releases needs: the strings and
// true/false of each object's own members, at the top level of the array.
class Reader {
 public:
  explicit Reader(std::string_view text) : text_(text) {}

  std::optional<std::vector<Release>> releases() {
    std::vector<Release> list;
    space();
    if (!take('[')) return std::nullopt;
    space();
    if (take(']')) return finished(list);
    for (;;) {
      Release release;
      if (!object(release)) return std::nullopt;
      list.push_back(std::move(release));
      space();
      if (take(']')) return finished(list);
      if (!take(',')) return std::nullopt;
      space();
    }
  }

 private:
  std::optional<std::vector<Release>> finished(std::vector<Release>& list) {
    space();
    if (at_ != text_.size()) return std::nullopt;
    return std::move(list);
  }

  bool object(Release& release) {
    if (!take('{')) return false;
    space();
    if (take('}')) return true;
    for (;;) {
      std::string key;
      if (!string(key)) return false;
      space();
      if (!take(':')) return false;
      space();
      if (key == "tag_name" || key == "html_url" || key == "body") {
        std::string value;
        if (peek() == '"') {
          if (!string(value)) return false;
        } else if (!skip_value(0)) {
          return false;
        }
        (key == "tag_name" ? release.tag : key == "html_url" ? release.page : release.notes) = value;
      } else if (key == "draft" && text_.substr(at_, 4) == "true") {
        release.draft = true;
        at_ += 4;
      } else if (key == "assets" && peek() == '[') {
        if (!assets(release.assets)) return false;
      } else if (!skip_value(0)) {
        return false;
      }
      space();
      if (take('}')) return true;
      if (!take(',')) return false;
      space();
    }
  }

  // The release's files: an array of objects, of which the name, the link,
  // the size and the digest are read.
  bool assets(std::vector<ReleaseAsset>& list) {
    if (!take('[')) return false;
    space();
    if (take(']')) return true;
    for (;;) {
      ReleaseAsset asset;
      if (!take('{')) return false;
      space();
      if (!take('}')) {
        for (;;) {
          std::string key;
          if (!string(key)) return false;
          space();
          if (!take(':')) return false;
          space();
          if ((key == "name" || key == "browser_download_url" || key == "digest") && peek() == '"') {
            std::string value;
            if (!string(value)) return false;
            if (key == "name") asset.name = value;
            else if (key == "browser_download_url") asset.url = value;
            else if (value.starts_with("sha256:")) asset.sha256 = lower(value.substr(7));
          } else if (key == "size" && std::isdigit(static_cast<unsigned char>(peek())) != 0) {
            std::uint64_t size = 0;
            while (std::isdigit(static_cast<unsigned char>(peek())) != 0 && size < (std::uint64_t{1} << 56))
              size = size * 10 + static_cast<std::uint64_t>(text_[at_++] - '0');
            asset.size = size;
          } else if (!skip_value(1)) {
            return false;
          }
          space();
          if (take('}')) break;
          if (!take(',')) return false;
          space();
        }
      }
      list.push_back(std::move(asset));
      space();
      if (take(']')) return true;
      if (!take(',')) return false;
      space();
    }
  }

  static std::string lower(std::string text) {
    for (char& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return text;
  }

  // A value of any kind, unread.
  bool skip_value(int depth) {
    if (depth > 64) return false;
    space();
    const char c = peek();
    if (c == '"') {
      std::string ignored;
      return string(ignored);
    }
    if (c == '{' || c == '[') {
      const char close = c == '{' ? '}' : ']';
      ++at_;
      space();
      if (take(close)) return true;
      for (;;) {
        if (c == '{') {
          std::string key;
          if (!string(key)) return false;
          space();
          if (!take(':')) return false;
        }
        if (!skip_value(depth + 1)) return false;
        space();
        if (take(close)) return true;
        if (!take(',')) return false;
        space();
      }
    }
    // A number, true, false or null.
    const std::size_t start = at_;
    while (at_ < text_.size() && (std::isalnum(static_cast<unsigned char>(text_[at_])) != 0 || text_[at_] == '-' ||
                                  text_[at_] == '+' || text_[at_] == '.'))
      ++at_;
    return at_ != start;
  }

  // A string, its escapes undone (\u as UTF-8, without joining surrogates).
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
          if (at_ + 4 > text_.size()) return false;
          std::uint32_t code = 0;
          for (int i = 0; i < 4; ++i) {
            const char h = text_[at_++];
            code <<= 4;
            if (h >= '0' && h <= '9') code |= static_cast<std::uint32_t>(h - '0');
            else if (h >= 'a' && h <= 'f') code |= static_cast<std::uint32_t>(h - 'a' + 10);
            else if (h >= 'A' && h <= 'F') code |= static_cast<std::uint32_t>(h - 'A' + 10);
            else return false;
          }
          if (code < 0x80) {
            out += static_cast<char>(code);
          } else if (code < 0x800) {
            out += static_cast<char>(0xC0 | (code >> 6));
            out += static_cast<char>(0x80 | (code & 0x3F));
          } else {
            out += static_cast<char>(0xE0 | (code >> 12));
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

}  // namespace

std::optional<ReleaseVersion> parse_release_version(std::string_view text) {
  std::size_t at = 0;
  if (at < text.size() && (text[at] == 'v' || text[at] == 'V')) ++at;
  ReleaseVersion v;
  int* parts[3] = {&v.major, &v.minor, &v.patch};
  for (int i = 0; i < 3; ++i) {
    if (i > 0 && (at >= text.size() || text[at++] != '.')) return std::nullopt;
    const std::optional<int> n = number(text, at);
    if (!n) return std::nullopt;
    *parts[i] = *n;
  }
  if (text.substr(at, 5) == "-pre.") {
    at += 5;
    const std::optional<int> n = number(text, at);
    if (!n) return std::nullopt;
    v.pre = *n;
  }
  // The end, or the commit after a space: "0.1.0-pre.218 (abc1234)".
  if (at != text.size() && text[at] != ' ') return std::nullopt;
  return v;
}

bool newer(const ReleaseVersion& a, const ReleaseVersion& b) {
  if (a.major != b.major) return a.major > b.major;
  if (a.minor != b.minor) return a.minor > b.minor;
  if (a.patch != b.patch) return a.patch > b.patch;
  if (a.pre == b.pre) return false;
  if (a.pre < 0) return true;  // A release, after its pre-releases.
  if (b.pre < 0) return false;
  return a.pre > b.pre;
}

std::string version_text(const ReleaseVersion& v) {
  std::string text = "v" + std::to_string(v.major) + "." + std::to_string(v.minor) + "." + std::to_string(v.patch);
  if (v.pre >= 0) text += "-pre." + std::to_string(v.pre);
  return text;
}

std::optional<std::vector<Release>> parse_releases(std::string_view json) { return Reader(json).releases(); }

UpdateResult compare_releases(std::string_view current_version, std::string_view json) {
  UpdateResult result;
  const std::optional<std::vector<Release>> releases = parse_releases(json);
  if (!releases) return result;
  std::optional<ReleaseVersion> best;
  for (const Release& r : *releases) {
    if (r.draft) continue;
    const std::optional<ReleaseVersion> v = parse_release_version(r.tag);
    if (!v || (best && !newer(*v, *best))) continue;
    best = v;
    result.latest = r;
  }
  if (!best) {
    result.kind = UpdateResult::NoRelease;
    return result;
  }
  if (result.latest.page.empty()) result.latest.page = std::string(kReleasesPage);
  const std::optional<ReleaseVersion> current = parse_release_version(current_version);
  if (!current) result.kind = UpdateResult::NotRelease;
  else result.kind = newer(*best, *current) ? UpdateResult::Newer : UpdateResult::UpToDate;
  return result;
}

std::optional<std::string> build_commit(std::string_view version) {
  const std::size_t open = version.rfind('('), close = version.rfind(')');
  if (open == std::string_view::npos || close == std::string_view::npos || close < open + 8 || close - open - 1 > 40)
    return std::nullopt;
  const std::string_view id = version.substr(open + 1, close - open - 1);
  for (const char c : id)
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return std::nullopt;
  return std::string(id);
}

std::string compare_api(std::string_view commit, std::string_view tag) {
  return "https://api.github.com/repos/Herzi99/Silver-Dawn/compare/" + std::string(commit) + "..." + std::string(tag);
}

UpdateResult::Standing read_standing(std::string_view json) {
  // The first "status" of the answer is the compare's own (the commits'
  // files come after it, each with a status of its own).
  const std::size_t key = json.find("\"status\"");
  if (key == std::string_view::npos) return UpdateResult::Standing::Unknown;
  const std::size_t colon = json.find(':', key);
  const std::size_t open = colon == std::string_view::npos ? colon : json.find('"', colon);
  const std::size_t close = open == std::string_view::npos ? open : json.find('"', open + 1);
  if (close == std::string_view::npos) return UpdateResult::Standing::Unknown;
  const std::string_view status = json.substr(open + 1, close - open - 1);
  if (status == "ahead") return UpdateResult::Standing::ReleaseNewer;
  if (status == "behind") return UpdateResult::Standing::BuildNewer;
  if (status == "identical") return UpdateResult::Standing::Same;
  return UpdateResult::Standing::Unknown;
}

bool may_install(std::string_view current_version, const Release& release, std::string_view package_name,
                 UpdateResult::Standing standing) {
  if (package_name.empty() || package_name.starts_with("bright-dawn")) return false;
  const std::optional<ReleaseVersion> version = parse_release_version(release.tag);
  if (!version) return false;
  if (const std::optional<ReleaseVersion> current = parse_release_version(current_version))
    return newer(*version, *current);
  return standing == UpdateResult::Standing::ReleaseNewer;
}

namespace {

// `line` without the Markdown around its words: heading marks, list marks
// as "- ", emphasis and code marks, and links as their text.
std::string plain_line(std::string_view line) {
  while (!line.empty() && (line.front() == ' ' || line.front() == '\t')) line.remove_prefix(1);
  while (!line.empty() && (line.back() == ' ' || line.back() == '\t')) line.remove_suffix(1);
  std::string out;
  if (!line.empty() && line.front() == '#') {
    while (!line.empty() && line.front() == '#') line.remove_prefix(1);
    while (!line.empty() && line.front() == ' ') line.remove_prefix(1);
  } else if (line.size() >= 2 && (line[0] == '*' || line[0] == '-' || line[0] == '+') && line[1] == ' ') {
    out = "- ";
    line.remove_prefix(2);
  }
  for (std::size_t i = 0; i < line.size(); ++i) {
    const char c = line[i];
    if (c == '*' || c == '_' || c == '`') continue;
    if (c == '[') {
      // [text](link): the text.
      const std::size_t close = line.find("](", i);
      const std::size_t end = close == std::string_view::npos ? close : line.find(')', close);
      if (end != std::string_view::npos) {
        out.append(line.substr(i + 1, close - i - 1));
        i = end;
        continue;
      }
    }
    out += c;
  }
  return out;
}

// The first `count` characters of `text` (UTF-8), or all of it.
std::size_t utf8_prefix(std::string_view text, std::size_t count) {
  std::size_t at = 0;
  for (std::size_t n = 0; at < text.size() && n < count; ++n) {
    ++at;
    while (at < text.size() && (static_cast<unsigned char>(text[at]) & 0xC0) == 0x80) ++at;
  }
  return at;
}

}  // namespace

std::string notes_start(std::string_view notes, std::size_t lines, std::size_t line_length) {
  std::vector<std::string> kept;
  bool more = false;
  std::size_t from = 0;
  while (from < notes.size()) {
    std::size_t end = notes.find('\n', from);
    if (end == std::string_view::npos) end = notes.size();
    std::string_view raw = notes.substr(from, end - from);
    from = end + 1;
    if (!raw.empty() && raw.back() == '\r') raw.remove_suffix(1);
    std::string line = plain_line(raw);
    if (line.empty()) continue;
    if (kept.size() == lines) {
      more = true;
      break;
    }
    const std::size_t cut = utf8_prefix(line, line_length);
    if (cut < line.size()) {
      // At a space if there is one in the line's second half.
      std::size_t at = line.rfind(' ', cut);
      line = line.substr(0, at != std::string::npos && at > cut / 2 ? at : cut);
      while (!line.empty() && line.back() == ' ') line.pop_back();
      line += "...";
    }
    kept.push_back(std::move(line));
  }
  std::string out;
  for (std::size_t i = 0; i < kept.size(); ++i) {
    if (i > 0) out += '\n';
    out += kept[i];
  }
  if (more && !kept.empty() && !out.ends_with("...")) out += "...";
  return out;
}

const ReleaseAsset* asset_named(const Release& release, std::string_view name) {
  for (const ReleaseAsset& asset : release.assets)
    if (asset.name == name) return &asset;
  return nullptr;
}

const ReleaseAsset* package_for(const Release& release, std::string_view system) {
  const std::string ending = std::string("-") + std::string(system) + "-x86_64" + (system == "windows" ? ".zip" : ".tar.gz");
  for (const char* name : {"silver-dawn", "bright-dawn"})
    if (const ReleaseAsset* asset = asset_named(release, name + ending)) return asset;
  return nullptr;
}

const ReleaseAsset* appimage_for(const Release& release) { return asset_named(release, kAppImageName); }

std::optional<std::string> sha256_listed(std::string_view sums, std::string_view name) {
  std::size_t from = 0;
  while (from < sums.size()) {
    std::size_t end = sums.find('\n', from);
    if (end == std::string_view::npos) end = sums.size();
    std::string_view line = sums.substr(from, end - from);
    from = end + 1;
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    if (line.size() < 66 || line[64] != ' ') continue;
    std::string_view listed = line.substr(65);
    if (!listed.empty() && (listed.front() == '*' || listed.front() == ' ')) listed.remove_prefix(1);
    if (listed != name) continue;
    std::string hex(line.substr(0, 64));
    bool ok = true;
    for (char& c : hex) {
      c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
      ok = ok && std::isxdigit(static_cast<unsigned char>(c)) != 0;
    }
    if (ok) return hex;
  }
  return std::nullopt;
}

bool skipped(const Release& latest, std::string_view skipped) {
  const std::optional<ReleaseVersion> skip = parse_release_version(skipped);
  const std::optional<ReleaseVersion> version = parse_release_version(latest.tag);
  return skip && version && !newer(*version, *skip);
}

bool UpdateOffer::due(const UpdateResult* found, std::string_view skipped_tag, bool on_first_page) {
  if (offered_ || found == nullptr || !on_first_page) return false;
  if (found->kind != UpdateResult::Newer || skipped(found->latest, skipped_tag)) return false;
  offered_ = true;
  return true;
}

}  // namespace bd::ui
