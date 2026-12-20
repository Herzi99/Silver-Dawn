#include "nds/figure_pack.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <optional>
#include <sstream>
#include <system_error>

namespace bd::nds {

namespace {

using Vec = std::array<double, 3>;

std::vector<std::uint8_t> read_file(const std::filesystem::path& file) {
  std::ifstream in(file, std::ios::binary);
  if (!in) return {};
  return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(in), {});
}

// Reads little-endian values from a file's bytes, in order.
struct Reader {
  const std::vector<std::uint8_t>& bytes;
  std::size_t at = 0;
  bool ok = true;
  template <class T>
  T get() {
    T value{};
    if (at + sizeof(T) > bytes.size()) {
      ok = false;
      return value;
    }
    std::memcpy(&value, bytes.data() + at, sizeof(T));
    at += sizeof(T);
    return value;
  }
};

// The value of "name" in a JSON object, and the numbers of "joints": as the
// tool that makes a pack writes them (no other JSON is read here).
std::string json_string(const std::string& text, const std::string& name) {
  const std::size_t at = text.find("\"" + name + "\"");
  if (at == std::string::npos) return {};
  const std::size_t open = text.find('"', text.find(':', at) + 1);
  if (open == std::string::npos) return {};
  std::string value;
  for (std::size_t i = open + 1; i < text.size() && text[i] != '"'; ++i) {
    if (text[i] == '\\' && i + 1 < text.size()) ++i;
    value += text[i];
  }
  return value;
}

std::vector<int> json_numbers(const std::string& text, const std::string& name) {
  std::vector<int> numbers;
  const std::size_t at = text.find("\"" + name + "\"");
  if (at == std::string::npos) return numbers;
  const std::size_t open = text.find('[', at), close = text.find(']', at);
  if (open == std::string::npos || close == std::string::npos || close < open) return numbers;
  std::string inside = text.substr(open + 1, close - open - 1);
  std::replace(inside.begin(), inside.end(), ',', ' ');
  std::istringstream words(inside);
  int n = 0;
  while (words >> n) numbers.push_back(n);
  return numbers;
}

Vec sub(const Vec& a, const Vec& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
double dot(const Vec& a, const Vec& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
Vec cross(const Vec& a, const Vec& b) { return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; }

Vec moved(const FigurePack::Move& m, const std::array<float, 3>& p) {
  Vec out;
  for (int r = 0; r < 3; ++r)
    out[r] = m.scale * (m.rotation[r * 3] * p[0] + m.rotation[r * 3 + 1] * p[1] + m.rotation[r * 3 + 2] * p[2]) + m.shift[r];
  return out;
}

Vec turned(const FigurePack::Move& m, const std::array<float, 3>& n) {
  Vec out;
  for (int r = 0; r < 3; ++r) out[r] = m.rotation[r * 3] * n[0] + m.rotation[r * 3 + 1] * n[1] + m.rotation[r * 3 + 2] * n[2];
  return out;
}

}  // namespace

bool FigurePack::read_entry(const std::filesystem::path& folder, const ReadPicture& read_picture, Entry& entry,
                            std::string& error) {
  const std::vector<std::uint8_t> json = read_file(folder / "figure.json");
  if (json.empty()) {
    error = folder.filename().string() + ": no figure.json";
    return false;
  }
  const std::string text(json.begin(), json.end());
  entry.name = json_string(text, "name");
  entry.parents = json_numbers(text, "joints");
  if (entry.parents.empty()) entry.parents.push_back(-1);
  const std::size_t joints = entry.parents.size();
  for (int& p : entry.parents)
    if (p >= static_cast<int>(joints)) p = -1;
  entry.follows = json_numbers(text, "follows");
  entry.follows.resize(joints, -1);
  {
    std::string rest_text;
    const std::size_t at = text.find("\"rest\"");
    std::vector<double> numbers;
    if (at != std::string::npos) {
      const std::size_t open = text.find('[', at), close = text.find(']', at);
      if (open != std::string::npos && close != std::string::npos && close > open) {
        std::string inside = text.substr(open + 1, close - open - 1);
        std::replace(inside.begin(), inside.end(), ',', ' ');
        std::istringstream words(inside);
        double d = 0;
        while (words >> d) numbers.push_back(d);
      }
    }
    entry.rest.assign(joints, Vec{});
    for (std::size_t j = 0; j < joints && 3 * j + 2 < numbers.size(); ++j)
      entry.rest[j] = {numbers[3 * j], numbers[3 * j + 1], numbers[3 * j + 2]};
    const std::size_t r = text.find("\"root\"");
    int root = 0;
    if (r != std::string::npos) root = std::atoi(text.c_str() + text.find(':', r) + 1);
    entry.root = root >= 0 && static_cast<std::size_t>(root) < joints ? std::size_t(root) : 0;
  }
  // Each joint after its parent.
  std::vector<bool> done(joints, false);
  for (std::size_t round = 0; round < joints && entry.order.size() < joints; ++round)
    for (std::size_t j = 0; j < joints; ++j)
      if (!done[j] && (entry.parents[j] < 0 || done[static_cast<std::size_t>(entry.parents[j])])) {
        done[j] = true;
        entry.order.push_back(j);
      }
  for (std::size_t j = 0; j < joints; ++j)
    if (!done[j]) {
      entry.parents[j] = -1;
      entry.order.push_back(j);
    }

  const std::vector<std::uint8_t> mesh = read_file(folder / "mesh.bin");
  Reader m{mesh};
  const auto vertex_count = m.get<std::uint32_t>(), index_count = m.get<std::uint32_t>();
  if (!m.ok || vertex_count > 4'000'000 || index_count > 12'000'000 ||
      mesh.size() < 8 + std::size_t{vertex_count} * 40 + std::size_t{index_count} * 4) {
    error = folder.filename().string() + ": mesh.bin is not as expected";
    return false;
  }
  entry.vertices.resize(vertex_count);
  for (Vertex& v : entry.vertices) {
    for (float& c : v.position) c = m.get<float>();
    for (float& c : v.uv) c = m.get<float>();
    for (auto& j : v.joints) {
      j = m.get<std::uint8_t>();
      if (j >= joints) j = 0;
    }
    for (float& w : v.weights) w = m.get<float>();
  }
  entry.indices.resize(index_count - index_count % 3);
  for (std::uint32_t& i : entry.indices) {
    i = m.get<std::uint32_t>();
    if (i >= vertex_count) i = 0;
  }
  // Normals at rest, from the triangles around each vertex.
  std::vector<Vec> normals(vertex_count, Vec{});
  for (std::size_t t = 0; t + 2 < entry.indices.size(); t += 3) {
    const auto& a = entry.vertices[entry.indices[t]].position;
    const auto& b = entry.vertices[entry.indices[t + 1]].position;
    const auto& c = entry.vertices[entry.indices[t + 2]].position;
    const Vec n = cross(Vec{b[0] - a[0], b[1] - a[1], b[2] - a[2]}, Vec{c[0] - a[0], c[1] - a[1], c[2] - a[2]});
    for (int k = 0; k < 3; ++k)
      for (int r = 0; r < 3; ++r) normals[entry.indices[t + k]][r] += n[r];
  }
  for (std::size_t i = 0; i < vertex_count; ++i) {
    const double l = std::sqrt(dot(normals[i], normals[i])) + 1e-12;
    for (int r = 0; r < 3; ++r) entry.vertices[i].normal[r] = static_cast<float>(normals[i][r] / l);
  }

  const std::vector<std::uint8_t> keys = read_file(folder / "keys.bin");
  Reader k{keys};
  const auto key_count = k.get<std::uint32_t>();
  if (!k.ok || keys.size() < 4 + std::size_t{key_count} * 12) {
    error = folder.filename().string() + ": keys.bin is not as expected";
    return false;
  }
  for (std::uint32_t i = 0; i < key_count; ++i) {
    const auto key = k.get<std::uint64_t>();
    entry.keys[key] = k.get<std::uint32_t>();
  }
  const std::vector<std::uint8_t> makes = read_file(folder / "makes.bin");
  Reader mk{makes};
  const auto make_count = mk.get<std::uint32_t>();
  if (!mk.ok || make_count > 4096) {
    error = folder.filename().string() + ": makes.bin is not as expected";
    return false;
  }
  entry.makes.resize(make_count);
  for (Make& make : entry.makes) {
    const auto n = mk.get<std::uint32_t>();
    if (!mk.ok || n > 64) break;
    for (std::uint32_t i = 0; i < n; ++i) {
      const auto bone = mk.get<std::uint32_t>();
      const auto weight = mk.get<float>();
      make.bones.emplace_back(bone, weight);
    }
  }
  const std::vector<std::uint8_t> bones = read_file(folder / "bones.bin");
  Reader bn{bones};
  const auto bone_count = bn.get<std::uint32_t>();
  if (!bn.ok || !mk.ok || bone_count > 1024 || bones.size() < 4 + std::size_t{bone_count} * 49) {
    error = folder.filename().string() + ": bones.bin or makes.bin is not as expected";
    return false;
  }
  entry.known.resize(bone_count);
  entry.back.resize(bone_count);
  for (std::uint32_t i = 0; i < bone_count; ++i) {
    entry.known[i] = bn.get<std::uint8_t>() != 0;
    for (double& c : entry.back[i]) c = bn.get<float>();
  }
  for (auto& [key, make] : entry.keys)
    if (make >= make_count) make = 0;
  for (Make& make : entry.makes)
    std::erase_if(make.bones, [&](const auto& b) { return b.first >= bone_count; });
  {
    const std::size_t at = text.find("\"scale\"");
    if (at != std::string::npos) entry.scale = std::atof(text.c_str() + text.find(':', at) + 1);
    if (!(entry.scale > 0)) entry.scale = 1;
    const std::size_t c = text.find("\"corners\"");
    if (c != std::string::npos) entry.corners = static_cast<std::size_t>(std::max(0L, std::atol(text.c_str() + text.find(':', c) + 1)));
  }
  if (entry.keys.empty() || entry.makes.empty() || entry.indices.empty()) {
    error = folder.filename().string() + ": empty";
    return false;
  }

  // The picture: as it is for drawing larger than the DS's, and a quarter
  // as wide and high (or as it is, when small) for the DS's size.
  std::string picture = json_string(text, "picture");
  if (picture.empty()) picture = "picture.png";
  int w = 0, h = 0;
  std::vector<std::uint32_t> rgba;
  if (!read_picture(folder / picture, w, h, rgba) || w <= 0 || h <= 0 || rgba.size() != std::size_t(w) * h) {
    w = h = 4;
    rgba.assign(16, 0xFFC8C8C8u);
  }
  int scale = 1;
  while (scale < 4 && w / (scale * 2) >= 64 && h / (scale * 2) >= 64 && w % (scale * 2) == 0 && h % (scale * 2) == 0)
    scale *= 2;
  entry.width = w / scale;
  entry.height = h / scale;
  auto small = std::make_shared<std::vector<std::uint32_t>>(std::size_t(entry.width) * entry.height);
  for (int y = 0; y < entry.height; ++y)
    for (int x = 0; x < entry.width; ++x) {
      std::uint32_t sum[4] = {};
      for (int yy = 0; yy < scale; ++yy)
        for (int xx = 0; xx < scale; ++xx) {
          const std::uint32_t c = rgba[std::size_t(y * scale + yy) * w + std::size_t(x * scale + xx)];
          for (int part = 0; part < 4; ++part) sum[part] += (c >> (8 * part)) & 0xFF;
        }
      std::uint32_t c = 0;
      for (int part = 0; part < 4; ++part) c |= (sum[part] / std::uint32_t(scale * scale)) << (8 * part);
      (*small)[std::size_t(y) * entry.width + x] = c;
    }
  entry.pixels = std::move(small);
  if (scale >= 2) {
    entry.hd_scale = scale;
    entry.hd_pixels = std::make_shared<const std::vector<std::uint32_t>>(std::move(rgba));
  }
  return true;
}

bool FigurePack::load(const std::filesystem::path& folder, const ReadPicture& read_picture, std::string& error) {
  entries_.clear();
  by_key_.clear();
  std::error_code ec;
  if (!std::filesystem::is_directory(folder, ec)) return false;
  std::vector<std::filesystem::path> folders;
  for (const auto& e : std::filesystem::directory_iterator(folder, ec))
    if (e.is_directory(ec)) folders.push_back(e.path());
  std::sort(folders.begin(), folders.end());
  for (const auto& f : folders) {
    Entry entry;
    std::string why;
    if (read_entry(f, read_picture, entry, why)) {
      entries_.push_back(std::move(entry));
    } else if (error.empty()) {
      error = why;
    }
  }
  for (std::size_t e = 0; e < entries_.size(); ++e)
    for (const auto& [key, make] : entries_[e].keys) by_key_[key].push_back(static_cast<std::uint32_t>(e));
  return !entries_.empty();
}

namespace {

using Matrix43 = std::array<double, 12>;

// a then b, points as rows.
Matrix43 times(const Matrix43& a, const Matrix43& b) {
  Matrix43 r{};
  for (int i = 0; i < 3; ++i)
    for (int j = 0; j < 3; ++j) r[i * 3 + j] = a[i * 3] * b[j] + a[i * 3 + 1] * b[3 + j] + a[i * 3 + 2] * b[6 + j];
  for (int j = 0; j < 3; ++j) r[9 + j] = a[9] * b[j] + a[10] * b[3 + j] + a[11] * b[6 + j] + b[9 + j];
  return r;
}

// A bone's move from rest to now as a Move: its turn (the nearest rotation
// to the matrix's, rows as a column-vector rotation), its size and shift.
FigurePack::Move as_move(const Matrix43& t) {
  FigurePack::Move m;
  // Column-vector form: the 3 by 3's transpose.
  std::array<Vec, 3> c = {Vec{t[0], t[3], t[6]}, Vec{t[1], t[4], t[7]}, Vec{t[2], t[5], t[8]}};
  const double det = dot(c[0], cross(c[1], c[2]));
  m.scale = std::cbrt(std::abs(det));
  if (m.scale <= 0) m.scale = 1;
  // Orthonormal rows, by turns of Gram-Schmidt from the most reliable.
  Vec x = c[0], y = c[1];
  const double lx = std::sqrt(dot(x, x)) + 1e-30;
  for (double& v : x) v /= lx;
  const double d = dot(x, y);
  for (int i = 0; i < 3; ++i) y[i] -= d * x[i];
  const double ly = std::sqrt(dot(y, y)) + 1e-30;
  for (double& v : y) v /= ly;
  const Vec z = cross(x, y);
  m.rotation = {x[0], x[1], x[2], y[0], y[1], y[2], z[0], z[1], z[2]};
  m.shift = {t[9], t[10], t[11]};
  return m;
}

}  // namespace

std::vector<FigurePack::Placed> FigurePack::place(const GeometryEngine::Frame& frame) const {
  std::vector<Placed> placed;
  if (entries_.empty() || frame.figure_runs.empty()) return placed;
  // The vertices with a key of a pack's figure, in the order sent. A
  // figure's own come one after another, though not always in one run (a
  // model can send a polygon twice).
  struct Hit {
    std::uint32_t at;
    std::uint64_t key;
  };
  std::vector<Hit> hits;
  for (std::size_t i = 0; i < frame.figure_vertices.size(); ++i) {
    const GeometryEngine::FigureVertex& v = frame.figure_vertices[i];
    if (v.run == 0 || v.run > frame.figure_runs.size()) continue;
    if (by_key_.find(v.key) == by_key_.end()) continue;
    hits.push_back({static_cast<std::uint32_t>(i), v.key});
  }
  if (hits.empty()) return placed;
  std::unordered_set<std::uint32_t> candidates;
  for (const Hit& h : hits)
    for (std::uint32_t e : by_key_.at(h.key)) candidates.insert(e);
  // For each figure of the pack, its stretches: no longer than its
  // polygons' corners can be, each with most of its keys.
  struct Found {
    std::uint32_t entry;
    std::size_t count;
    std::uint32_t first, last;
    std::vector<const Hit*> mine;
    std::size_t from;
  };
  std::vector<Found> found;
  for (std::uint32_t e : candidates) {
    const Entry& entry = entries_[e];
    const std::size_t span = entry.corners != 0 ? entry.corners + entry.corners / 8 + 16 : entry.keys.size() * 8 + 64;
    std::vector<const Hit*> mine;
    for (const Hit& h : hits)
      if (entry.keys.count(h.key) != 0) mine.push_back(&h);
    std::size_t start = 0;
    while (start < mine.size()) {
      std::size_t best_from = start, best_count = 0;
      std::unordered_map<std::uint64_t, int> in_window;
      std::size_t from = start;
      for (std::size_t to = start; to < mine.size(); ++to) {
        ++in_window[mine[to]->key];
        while (mine[to]->at - mine[from]->at > span) {
          if (--in_window[mine[from]->key] == 0) in_window.erase(mine[from]->key);
          ++from;
        }
        if (in_window.size() > best_count) {
          best_count = in_window.size();
          best_from = from;
        }
      }
      if (best_count * 10 < entry.keys.size() * 6) break;
      Found f{e, best_count, mine[best_from]->at, mine[best_from]->at, mine, best_from};
      std::size_t end = best_from;
      while (end < mine.size() && mine[end]->at - f.first <= span) f.last = mine[end++]->at;
      found.push_back(std::move(f));
      start = end;
    }
  }
  // The best first; one that overlaps a better one is the same figure.
  std::sort(found.begin(), found.end(), [](const Found& a, const Found& b) { return a.count > b.count; });
  std::vector<std::pair<std::uint32_t, std::uint32_t>> taken;
  for (const Found& f : found) {
    bool overlaps = false;
    for (const auto& [lo, hi] : taken) overlaps = overlaps || !(f.last < lo || f.first > hi);
    if (overlaps) continue;
    taken.emplace_back(f.first, f.last);
    const std::uint32_t e = f.entry;
    const Entry& entry = entries_[e];
    const std::vector<const Hit*>& mine = f.mine;
    const std::size_t best_from = f.from;
    const std::size_t run = frame.figure_vertices[f.first].run;
    // The matrix each make went through now (points as rows; the
    // model's scale taken out: the game sends it after the bone's). The
    // model's space to the camera's, in its units of 1/4096 (as the
    // projection takes it).
    const std::uint32_t first = f.first, last = f.last;
    std::vector<std::optional<Matrix43>> made(entry.makes.size());
    for (std::size_t i = best_from; i < mine.size() && mine[i]->at <= last; ++i) {
      const GeometryEngine::FigureVertex& v = frame.figure_vertices[mine[i]->at];
      const std::uint32_t make = entry.keys.at(v.key);
      if (made[make] || v.matrix >= frame.figure_matrices.size()) continue;
      const GeometryEngine::Matrix& x = frame.figure_matrices[v.matrix];
      Matrix43 m{};
      for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c) m[r * 3 + c] = x[r * 4 + c] / entry.scale;
      for (int c = 0; c < 3; ++c) m[9 + c] = x[12 + c];
      made[make] = m;
    }
    // Each bone's move from the model's space at rest to the camera's:
    // its own make's matrix after `back`; from a mix, what is left when
    // the other bones' known moves are taken out of it.
    const std::size_t bone_count = entry.back.size();
    std::vector<std::optional<Matrix43>> bone_now(bone_count);
    for (std::size_t m = 0; m < entry.makes.size(); ++m) {
      const Make& make = entry.makes[m];
      if (!made[m] || make.bones.size() != 1) continue;
      const std::uint32_t b = make.bones[0].first;
      if (entry.known[b] && !bone_now[b]) bone_now[b] = times(entry.back[b], *made[m]);
    }
    for (bool more = true; more;) {
      more = false;
      for (std::size_t m = 0; m < entry.makes.size(); ++m) {
        const Make& make = entry.makes[m];
        if (!made[m] || make.bones.size() < 2) continue;
        int unknown = -1, unknowns = 0;
        double unknown_weight = 0;
        Matrix43 left = *made[m];
        for (const auto& [b, w] : make.bones) {
          if (bone_now[b]) {
            for (int c = 0; c < 12; ++c) left[c] -= w * (*bone_now[b])[c];
          } else {
            unknown = static_cast<int>(b);
            unknown_weight += w;
            ++unknowns;
          }
        }
        if (unknowns != 1 || unknown_weight < 0.05) continue;
        for (double& c : left) c /= unknown_weight;
        bone_now[static_cast<std::size_t>(unknown)] = left;
        more = true;
      }
    }
    Placed p;
    p.entry = e;
    p.run = static_cast<std::uint32_t>(run);
    p.first = first;
    p.last = last;
    p.projection = frame.figure_runs[run - 1].projection;
    p.viewport = frame.figure_runs[run - 1].viewport;
    std::vector<std::optional<Move>> moves(bone_count);
    std::vector<double> sizes;
    for (std::size_t b = 0; b < bone_count; ++b)
      if (bone_now[b]) {
        moves[b] = as_move(*bone_now[b]);
        sizes.push_back(moves[b]->scale);
      }
    if (sizes.empty()) continue;
    std::nth_element(sizes.begin(), sizes.begin() + static_cast<std::ptrdiff_t>(sizes.size() / 2), sizes.end());
    const double size = sizes[sizes.size() / 2];
    // The joints: each turned as its bone, at its own distance from its
    // parent; the root where its bone takes it.
    const std::size_t joints = entry.parents.size();
    const Move* any = nullptr;
    for (const auto& m : moves)
      if (m) {
        any = &*m;
        break;
      }
    p.joints.assign(joints, *any);
    std::vector<Vec> at_now(joints);
    std::vector<bool> placed_joint(joints, false);
    for (std::size_t j : entry.order) {
      const int parent = entry.parents[j];
      const Move* own = nullptr;
      if (entry.follows[j] >= 0 && static_cast<std::size_t>(entry.follows[j]) < bone_count &&
          moves[static_cast<std::size_t>(entry.follows[j])])
        own = &*moves[static_cast<std::size_t>(entry.follows[j])];
      Move m = own != nullptr ? *own : parent >= 0 ? p.joints[static_cast<std::size_t>(parent)] : *any;
      m.scale = size;
      Vec place;
      if (parent < 0 || j == entry.root) {
        const Move& by = own != nullptr ? *own : *any;
        for (int r = 0; r < 3; ++r)
          place[r] = by.scale * (by.rotation[r * 3] * entry.rest[j][0] + by.rotation[r * 3 + 1] * entry.rest[j][1] +
                                 by.rotation[r * 3 + 2] * entry.rest[j][2]) +
                     by.shift[r];
      } else {
        const std::size_t pj = static_cast<std::size_t>(parent);
        const Move& pm = p.joints[pj];
        const Vec d = sub(entry.rest[j], entry.rest[pj]);
        for (int r = 0; r < 3; ++r)
          place[r] = at_now[pj][r] + pm.scale * (pm.rotation[r * 3] * d[0] + pm.rotation[r * 3 + 1] * d[1] +
                                                 pm.rotation[r * 3 + 2] * d[2]);
      }
      at_now[j] = place;
      // Skinning by it: v -> place + size * rotation * (v - rest).
      for (int r = 0; r < 3; ++r)
        m.shift[r] = place[r] - m.scale * (m.rotation[r * 3] * entry.rest[j][0] + m.rotation[r * 3 + 1] * entry.rest[j][1] +
                                           m.rotation[r * 3 + 2] * entry.rest[j][2]);
      p.joints[j] = m;
    }
    placed.push_back(std::move(p));
  }
  return placed;
}

bool FigurePack::leaves_out(const std::vector<Placed>& placed, const GeometryEngine::Polygon& polygon) const {
  if (polygon.key == 0) return false;
  for (const Placed& p : placed)
    if (polygon.figure_at >= p.first && polygon.figure_at <= p.last &&
        entries_[p.entry].keys.count(polygon.key) != 0)
      return true;
  return false;
}

void FigurePack::draw(const std::vector<Placed>& placed, HardwareScene& scene, std::uint8_t number, bool fog) const {
  if (placed.empty()) return;
  constexpr std::uint64_t kTextureKey = 0x5D0F16000000000ull;
  std::vector<HardwareScene::Vertex> added;
  for (const Placed& p : placed) {
    const Entry& entry = entries_[p.entry];
    const auto& P = p.projection;
    const double vx = p.viewport[0], vy = p.viewport[1], vw = p.viewport[2], vh = p.viewport[3];
    // The light, in the camera's space: from above, a little from the front.
    const Vec light = [] {
      Vec l{-0.3, 0.85, 0.45};
      const double m = std::sqrt(dot(l, l));
      return Vec{l[0] / m, l[1] / m, l[2] / m};
    }();
    std::vector<std::array<float, 4>> clip(entry.vertices.size());
    std::vector<std::uint8_t> shade(entry.vertices.size());
    for (std::size_t i = 0; i < entry.vertices.size(); ++i) {
      const Vertex& v = entry.vertices[i];
      Vec q{}, n{};
      for (int k = 0; k < 4; ++k) {
        const float w = v.weights[k];
        if (w <= 0) continue;
        const Move& m = p.joints[v.joints[k]];
        const Vec a = moved(m, v.position), b = turned(m, v.normal);
        for (int r = 0; r < 3; ++r) {
          q[r] += w * a[r];
          n[r] += w * b[r];
        }
      }
      // Through the projection (the engine's: 12 bits of fraction; the
      // place is in 1/4096 units, as the geometry engine's).
      std::array<double, 4> c{};
      for (int col = 0; col < 4; ++col)
        c[col] = (q[0] * P[col] + q[1] * P[4 + col] + q[2] * P[8 + col] + 4096.0 * P[12 + col]) / 4096.0 / 4096.0;
      const double w = c[3];
      if (w > 1e-6) {
        // Where the DS puts it on the screen, then as the scene has it.
        const double sx = (c[0] / w + 1) * vw / 2 + vx;
        const double sy = 192 - ((c[1] / w + 1) * vh / 2 + vy);
        c[0] = (sx / 128.0 - 1) * w;
        c[1] = (1 - sy / 96.0) * w;
      }
      clip[i] = {static_cast<float>(c[0]), static_cast<float>(c[1]), static_cast<float>(c[2]), static_cast<float>(w)};
      const double l = std::sqrt(dot(n, n)) + 1e-9;
      const double lit = 0.72 + 0.38 * std::max(0.0, dot(n, light) / l);
      shade[i] = static_cast<std::uint8_t>(std::clamp(lit * 255.0, 0.0, 255.0));
    }
    const auto texture_index = static_cast<std::uint32_t>(scene.textures.size());
    HardwareScene::Texture texture;
    texture.key = kTextureKey + p.entry;
    texture.width = entry.width;
    texture.height = entry.height;
    texture.pixels = entry.pixels;
    texture.hd_scale = entry.hd_scale;
    texture.hd_pixels = entry.hd_pixels;
    scene.textures.push_back(std::move(texture));
    const std::uint32_t flags = HardwareScene::kTextured | HardwareScene::kSmooth | HardwareScene::kRepeatS |
                                HardwareScene::kRepeatT | (fog ? HardwareScene::kFog : 0u);
    const std::uint32_t size = static_cast<std::uint32_t>(entry.width) | static_cast<std::uint32_t>(entry.height) << 16;
    for (std::size_t t = 0; t + 2 < entry.indices.size(); t += 3) {
      bool behind = false;
      for (int k = 0; k < 3; ++k) behind = behind || clip[entry.indices[t + k]][3] <= 0.01f;
      if (behind) continue;
      for (int k = 0; k < 3; ++k) {
        const std::uint32_t i = entry.indices[t + k];
        HardwareScene::Vertex& out = added.emplace_back();
        const float w = clip[i][3];
        out.position[0] = clip[i][0];
        out.position[1] = clip[i][1];
        double depth;
        if (scene.depth_is_w) {
          depth = std::clamp(static_cast<double>(w) * 4096.0, 0.0, 16777215.0) / 16777216.0;
        } else {
          depth = std::clamp(((clip[i][2] / w) * 16384.0 + 0x3FFF) * 512.0 / 16777216.0, 0.0, 1.0);
        }
        out.position[2] = static_cast<float>(depth * w);
        out.position[3] = w;
        out.texel[0] = entry.vertices[i].uv[0] * static_cast<float>(entry.width);
        out.texel[1] = entry.vertices[i].uv[1] * static_cast<float>(entry.height);
        out.colour[0] = out.colour[1] = out.colour[2] = shade[i];
        out.colour[3] = 255;
        out.info[0] = texture_index;
        out.info[1] = size;
        out.info[2] = flags;
        // No side is a polygon's edge: the game's outline, a DS pixel wide,
        // would cover a figure this fine.
        out.info[3] = number | static_cast<std::uint32_t>(k) << HardwareScene::kCornerShift;
      }
    }
  }
  if (added.empty()) return;
  HardwareScene::Run run;
  run.first = static_cast<std::uint32_t>(scene.vertices.size());
  run.count = static_cast<std::uint32_t>(added.size());
  run.kind = HardwareScene::Kind::Opaque;
  run.number = number;
  scene.vertices.insert(scene.vertices.end(), added.begin(), added.end());
  scene.runs.push_back(run);
}

}  // namespace bd::nds
