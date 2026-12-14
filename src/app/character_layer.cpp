#include "app/character_layer.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <sstream>

namespace bd::app {

namespace {

template <typename T>
bool take(std::istream& in, T* data, std::size_t count) {
  in.read(reinterpret_cast<char*>(data), static_cast<std::streamsize>(sizeof(T) * count));
  return static_cast<bool>(in);
}

using Vec = std::array<double, 3>;
double dot(const Vec& a, const Vec& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

// Solves a 3 by 3 system m x = r (rows of m); false where it has no one answer.
bool solve3(const double m[3][3], const double r[3], double x[3]) {
  const double det = m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
                     m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
  if (std::abs(det) < 1e-12) return false;
  for (int c = 0; c < 3; ++c) {
    double t[3][3];
    std::memcpy(t, m, sizeof t);
    for (int i = 0; i < 3; ++i) t[i][c] = r[i];
    x[c] = (t[0][0] * (t[1][1] * t[2][2] - t[1][2] * t[2][1]) - t[0][1] * (t[1][0] * t[2][2] - t[1][2] * t[2][0]) +
            t[0][2] * (t[1][0] * t[2][1] - t[1][1] * t[2][0])) /
           det;
  }
  return true;
}

constexpr std::uint64_t kTextureKey = 0x5D00C0DE00000000ull;

}  // namespace

const CharacterModel::Clip* CharacterModel::clip(const std::string& name) const {
  for (const Clip& c : clips)
    if (c.name == name) return &c;
  return nullptr;
}

bool read_character(const std::filesystem::path& path, CharacterModel& model, std::string& error) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    error = "cannot open " + path.string();
    return false;
  }
  char magic[4];
  std::uint32_t head[6];
  float shape[4];
  if (!take(in, magic, 4) || std::memcmp(magic, "SDCH", 4) != 0 || !take(in, head, 6) || head[0] != 1 ||
      !take(in, shape, 4)) {
    error = path.string() + " is not a figure";
    return false;
  }
  const std::size_t vertices = head[1], indices = head[2], joints = head[3], clips = head[4], size = head[5];
  if (vertices == 0 || vertices > 1'000'000 || indices > 6'000'000 || indices % 3 != 0 || joints == 0 || joints > 256 ||
      clips > 64 || size == 0 || size > 4096) {
    error = path.string() + ": sizes out of range";
    return false;
  }
  model.joints = joints;
  model.height = shape[0];
  model.forward = {shape[1], shape[2], shape[3]};
  model.positions.resize(vertices);
  model.normals.resize(vertices);
  model.uvs.resize(vertices);
  model.joint_of.resize(vertices);
  model.weights.resize(vertices);
  model.indices.resize(indices);
  auto pixels = std::make_shared<std::vector<std::uint32_t>>(size * size);
  bool ok = take(in, model.positions.data(), vertices) && take(in, model.normals.data(), vertices) &&
            take(in, model.uvs.data(), vertices) && take(in, model.joint_of.data(), vertices) &&
            take(in, model.weights.data(), vertices) && take(in, model.indices.data(), indices) &&
            take(in, pixels->data(), pixels->size());
  for (std::size_t c = 0; ok && c < clips; ++c) {
    std::uint8_t length = 0;
    CharacterModel::Clip clip;
    std::uint32_t frames = 0;
    ok = take(in, &length, 1);
    clip.name.resize(length);
    ok = ok && take(in, clip.name.data(), length) && take(in, &frames, 1) && take(in, &clip.fps, 1) && frames > 0 &&
         frames < 100'000 && clip.fps > 0;
    if (!ok) break;
    clip.frames = frames;
    clip.matrices.resize(std::size_t{frames} * joints * 12);
    ok = take(in, clip.matrices.data(), clip.matrices.size());
    model.clips.push_back(std::move(clip));
  }
  for (std::uint32_t i : model.indices)
    if (i >= vertices) ok = false;
  for (const auto& j : model.joint_of)
    for (std::uint16_t k : j)
      if (k >= joints) ok = false;
  if (!ok) {
    error = path.string() + " is cut short or damaged";
    return false;
  }
  // The scarf, where it has one.
  char part[4];
  if (take(in, part, 4) && std::memcmp(part, "SCRF", 4) == 0) {
    model.hang.resize(vertices);
    model.group.resize(vertices);
    model.neighbour_start.resize(vertices + 1);
    std::uint32_t count = 0;
    ok = take(in, model.hang.data(), vertices) && take(in, model.group.data(), vertices) &&
         take(in, model.neighbour_start.data(), vertices + 1) && take(in, &count, 1) && count < 10'000'000;
    if (ok) {
      model.neighbours.resize(count);
      ok = take(in, model.neighbours.data(), count) && take(in, &model.spine, 1) && take(in, &model.neck, 1) &&
           take(in, model.spine_at.data(), 3) && take(in, model.neck_at.data(), 3);
    }
    for (std::uint32_t v : model.neighbours) ok = ok && v < vertices;
    for (std::uint32_t v : model.group) ok = ok && v < vertices;
    ok = ok && model.neighbour_start.back() == count && model.spine < joints && model.neck < joints;
    if (!ok) {
      error = path.string() + ": its scarf is damaged";
      return false;
    }
  }
  model.texture_size = static_cast<int>(size);
  model.texture = std::move(pixels);
  model.lowest = model.positions[0][1];
  for (const auto& p : model.positions) model.lowest = std::min(model.lowest, p[1]);
  return true;
}

bool CharacterLayer::load(const std::filesystem::path& folder, std::string& error) {
  figures_.clear();
  std::ifstream list(folder / "figures.txt");
  if (!list) return false;
  std::string line;
  while (std::getline(list, line)) {
    if (line.empty() || line[0] == '#') continue;
    std::istringstream words(line);
    std::string file;
    words >> file;
    Figure figure;
    std::string hex;
    while (words >> hex) figure.textures.push_back(std::stoull(hex, nullptr, 16));
    if (file.empty() || figure.textures.empty()) continue;
    if (!read_character(folder / file, figure.model, error)) continue;
    if (figure.model.clip("idle") == nullptr) {
      error = file + " has no clip named idle";
      continue;
    }
    figures_.push_back(std::move(figure));
  }
  return !figures_.empty();
}

bool CharacterLayer::apply(const nds::HardwareScene& scene, const nds::GeometryEngine::Recording& recording,
                           double seconds, nds::HardwareScene& into, const nds::GeometryEngine::Matrix* view) {
  using nds::HardwareScene;
  // The camera: the projection of the field's groups (with perspective).
  const nds::GeometryEngine::Matrix* projection = nullptr;
  for (const auto& g : recording.groups)
    if (g.projection[11] != 0 && g.key.source != 0) {
      projection = &g.projection;
      break;
    }
  if (projection == nullptr) return false;
  const nds::GeometryEngine::Matrix camera =
      view != nullptr ? nds::GeometryEngine::product(*view, *projection) : *projection;
  double p[16];
  for (int i = 0; i < 16; ++i) p[i] = camera[i] / 4096.0;
  // Row vector (x, y, z, 1) times p: the corner's clip coordinates.
  const auto clip_of = [&](const Vec& w, int c) { return w[0] * p[c] + w[1] * p[4 + c] + w[2] * p[8 + c] + p[12 + c]; };
  double rows[3][3];
  for (int k = 0; k < 3; ++k) {
    rows[0][k] = p[k * 4 + 0];
    rows[1][k] = p[k * 4 + 1];
    rows[2][k] = p[k * 4 + 3];
  }

  // Which of the scene's textures are whose.
  std::vector<int> owner(scene.textures.size(), -1);
  bool any = false;
  for (std::size_t t = 0; t < scene.textures.size(); ++t)
    for (std::size_t f = 0; f < figures_.size(); ++f)
      if (std::find(figures_[f].textures.begin(), figures_[f].textures.end(), scene.textures[t].pack_hash) !=
          figures_[f].textures.end()) {
        owner[t] = static_cast<int>(f);
        any = true;
      }
  if (!any) return false;
  const auto owner_of = [&](const HardwareScene::Vertex& v) -> int {
    if (!(v.info[2] & HardwareScene::kTextured) || v.info[0] >= owner.size()) return -1;
    return owner[v.info[0]];
  };

  // Each figure's corners, in the world.
  struct Found {
    std::vector<Vec> points;
    std::uint32_t number = 0;
    bool fog = false;
  };
  std::vector<Found> found(figures_.size());
  for (const auto& v : scene.vertices) {
    const int f = owner_of(v);
    if (f < 0 || v.position[3] <= 0) continue;
    const double r[3] = {v.position[0], v.position[1], v.position[3]};
    double w[3];
    if (!solve3(rows, r, w)) return false;
    found[f].points.push_back({w[0], w[1], w[2]});
    found[f].number = v.info[3] & HardwareScene::kNumberMask;
    found[f].fog = (v.info[2] & HardwareScene::kFog) != 0;
  }
  // Which way each faces: its body's (the matrix most of its corners were
  // sent with that stands upright), along the body's z.
  std::vector<std::array<double, 2>> facing(figures_.size(), {0, 0});
  {
    // Texture words of each figure's textures.
    std::vector<std::pair<std::uint32_t, int>> words;
    for (const auto& poly : scene.raster.polygons)
      if ((poly.flags & HardwareScene::Raster::kTextured) && poly.texture_index < owner.size() &&
          owner[poly.texture_index] >= 0)
        words.emplace_back(poly.texture & 0x3FFFFFFF, owner[poly.texture_index]);
    std::vector<std::uint32_t> most(figures_.size(), 0);
    for (const auto& g : recording.groups) {
      const std::uint32_t word = g.key.texture & 0x3FFFFFFF;
      int f = -1;
      for (const auto& [w, o] : words)
        if (w == word) f = o;
      if (f < 0) continue;
      const auto& m = g.position;
      const double up = m[5] / std::sqrt(double(m[4]) * m[4] + double(m[5]) * m[5] + double(m[6]) * m[6] + 1);
      if (up < 0.85 || g.key.vertices < most[f]) continue;
      const double zx = m[8], zz = m[10], length = std::hypot(zx, zz);
      if (length < 1) continue;
      most[f] = g.key.vertices;
      facing[f] = {zx / length, zz / length};
    }
  }

  into = scene;
  // The game's figures left out.
  for (auto& v : into.vertices)
    if (owner_of(v) >= 0) {
      v.position[0] = v.position[1] = v.position[2] = 0;
      v.position[3] = 1;
    }
  std::vector<HardwareScene::Vertex> added;
  for (std::size_t f = 0; f < figures_.size(); ++f) {
    Figure& figure = figures_[f];
    const CharacterModel& model = figure.model;
    const auto& points = found[f].points;
    if (points.size() < 6) {
      figure.seen = false;
      continue;
    }
    // Its feet (the middle of its lowest corners) and height.
    double low = 1e30, high = -1e30;
    for (const Vec& q : points) low = std::min(low, q[1]), high = std::max(high, q[1]);
    const double height = high - low;
    if (height <= 0) continue;
    Vec feet{0, low, 0};
    int lowest = 0;
    for (const Vec& q : points)
      if (q[1] < low + 0.15 * height) feet[0] += q[0], feet[2] += q[2], ++lowest;
    feet[0] /= lowest;
    feet[2] /= lowest;
    if (facing[f][0] != 0 || facing[f][1] != 0) {
      // Turns smoothly to a new way.
      const double k = figure.seen ? 0.35 : 1.0;
      figure.facing[0] += (facing[f][0] - figure.facing[0]) * k;
      figure.facing[1] += (facing[f][1] - figure.facing[1]) * k;
      const double l = std::hypot(figure.facing[0], figure.facing[1]);
      if (l > 1e-6) figure.facing[0] /= l, figure.facing[1] /= l;
    }
    // How fast it moves (its heights a second), and so which clip.
    double dt = figure.seen ? seconds - figure.last_seconds : 0;
    if (dt < 0 || dt > 0.5) dt = 0;
    if (dt > 0) {
      const double moved = std::hypot(feet[0] - figure.last_feet[0], feet[2] - figure.last_feet[2]) / height / dt;
      figure.speed += (moved - figure.speed) * std::min(1.0, dt * 8);
    } else if (!figure.seen) {
      figure.speed = 0;
    }
    figure.seen = true;
    figure.last_seconds = seconds;
    figure.last_feet = feet;
    const int wanted = figure.speed < 0.25 ? 0 : figure.speed < 2.2 ? 1 : 2;
    static const char* const kNames[3] = {"idle", "walk", "run"};
    const auto clip_for = [&](int c) {
      const CharacterModel::Clip* clip = model.clip(kNames[c]);
      return clip != nullptr ? clip : model.clip("idle");
    };
    if (wanted != figure.clip) {
      figure.blend_from = figure.clip;
      figure.blend_from_phase = figure.phase;
      figure.blend = 0;
      figure.clip = wanted;
      figure.phase = 0;
    }
    figure.phase += dt;
    figure.blend_from_phase += dt;
    figure.blend = std::min(1.0, figure.blend + dt / 0.2);

    // The skinning matrices: the clip's, blended from the one before.
    const auto frame_of = [&](const CharacterModel::Clip* clip, double t) {
      const double at = std::fmod(std::max(t, 0.0) * clip->fps, static_cast<double>(clip->frames));
      return clip->matrices.data() + static_cast<std::size_t>(at) % clip->frames * model.joints * 12;
    };
    std::vector<float> matrices(frame_of(clip_for(figure.clip), figure.phase),
                                frame_of(clip_for(figure.clip), figure.phase) + model.joints * 12);
    if (figure.blend < 1 && figure.blend_from >= 0) {
      const float* before = frame_of(clip_for(figure.blend_from), figure.blend_from_phase);
      const float k = static_cast<float>(figure.blend);
      for (std::size_t i = 0; i < matrices.size(); ++i) matrices[i] = before[i] + (matrices[i] - before[i]) * k;
    }
    const std::size_t count = model.positions.size();
    figure.skinned.resize(count);
    figure.skinned_normals.resize(count);
    for (std::size_t v = 0; v < count; ++v) {
      float pos[3] = {0, 0, 0}, nor[3] = {0, 0, 0};
      const auto& at = model.positions[v];
      const auto& n = model.normals[v];
      for (int k = 0; k < 4; ++k) {
        const float w = model.weights[v][k];
        if (w == 0) continue;
        const float* m = matrices.data() + std::size_t{model.joint_of[v][k]} * 12;
        for (int r = 0; r < 3; ++r) {
          pos[r] += w * (m[r * 4] * at[0] + m[r * 4 + 1] * at[1] + m[r * 4 + 2] * at[2] + m[r * 4 + 3]);
          nor[r] += w * (m[r * 4] * n[0] + m[r * 4 + 1] * n[1] + m[r * 4 + 2] * n[2]);
        }
      }
      figure.skinned[v] = {pos[0], pos[1], pos[2]};
      figure.skinned_normals[v] = {nor[0], nor[1], nor[2]};
    }
    // The scarf: each point's offset from where the body holds it, a spring
    // pulled by gravity and the wind of moving, held fast at the knot.
    if (!model.hang.empty()) {
      if (figure.offsets.size() != count) {
        figure.offsets.assign(count, {0, 0, 0});
        figure.velocities.assign(count, {0, 0, 0});
      }
      const double step = std::min(dt, 1.0 / 30);
      const int steps = step > 0 ? std::max(1, static_cast<int>(std::ceil(dt / step))) : 0;
      // Model units a second (it faces +forward in its own space).
      const double speed = figure.speed * model.height;
      for (int s = 0; s < steps; ++s) {
        const float h = static_cast<float>(dt / steps);
        const float wind[3] = {static_cast<float>(-model.forward[0] * speed * 0.8), -1.5f,
                               static_cast<float>(-model.forward[2] * speed * 0.8)};
        for (std::size_t v = 0; v < count; ++v) {
          const float hang = model.hang[v];
          if (hang == 0) continue;
          for (int c = 0; c < 3; ++c) {
            const float acc = wind[c] - 40 * figure.offsets[v][c] - 6 * figure.velocities[v][c];
            figure.velocities[v][c] += acc * h * hang;
            figure.offsets[v][c] += figure.velocities[v][c] * h;
          }
        }
      }
      // Seams move as one, and the cloth is smoothed along itself.
      std::vector<std::array<float, 4>> sums(count, {0, 0, 0, 0});
      for (std::size_t v = 0; v < count; ++v)
        if (model.hang[v] > 0 || model.neighbour_start[v + 1] > model.neighbour_start[v]) {
          auto& s = sums[model.group[v]];
          for (int c = 0; c < 3; ++c) s[c] += figure.offsets[v][c];
          s[3] += 1;
        }
      for (std::size_t v = 0; v < count; ++v) {
        const auto& s = sums[model.group[v]];
        if (s[3] > 0)
          for (int c = 0; c < 3; ++c) figure.offsets[v][c] = s[c] / s[3];
      }
      for (int pass = 0; pass < 2; ++pass) {
        std::vector<std::array<float, 3>> smooth = figure.offsets;
        for (std::size_t v = 0; v < count; ++v) {
          const std::uint32_t a = model.neighbour_start[v], b = model.neighbour_start[v + 1];
          if (a == b) continue;
          float mean[3] = {0, 0, 0};
          for (std::uint32_t i = a; i < b; ++i)
            for (int c = 0; c < 3; ++c) mean[c] += figure.offsets[model.neighbours[i]][c];
          for (int c = 0; c < 3; ++c) smooth[v][c] = 0.5f * figure.offsets[v][c] + 0.5f * mean[c] / static_cast<float>(b - a);
        }
        figure.offsets = std::move(smooth);
      }
      // Outside the body (a capsule up the spine to the neck), and never far.
      const auto joint_at = [&](std::uint32_t j, const std::array<float, 3>& bind) {
        const float* m = matrices.data() + std::size_t{j} * 12;
        return std::array<float, 3>{m[0] * bind[0] + m[1] * bind[1] + m[2] * bind[2] + m[3],
                                    m[4] * bind[0] + m[5] * bind[1] + m[6] * bind[2] + m[7],
                                    m[8] * bind[0] + m[9] * bind[1] + m[10] * bind[2] + m[11]};
      };
      const auto a = joint_at(model.spine, model.spine_at), b = joint_at(model.neck, model.neck_at);
      const float ab[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
      const float ab2 = ab[0] * ab[0] + ab[1] * ab[1] + ab[2] * ab[2] + 1e-9f;
      constexpr float kRadius = 0.085f;
      for (std::size_t v = 0; v < count; ++v) {
        const float hang = model.hang[v];
        auto& o = figure.offsets[v];
        if (hang == 0) {
          o = {0, 0, 0};
          continue;
        }
        float q[3], rel[3];
        for (int c = 0; c < 3; ++c) q[c] = figure.skinned[v][c] + o[c];
        float u = ((q[0] - a[0]) * ab[0] + (q[1] - a[1]) * ab[1] + (q[2] - a[2]) * ab[2]) / ab2;
        u = std::clamp(u, 0.0f, 1.0f);
        for (int c = 0; c < 3; ++c) rel[c] = q[c] - (a[c] + u * ab[c]);
        const float d = std::sqrt(rel[0] * rel[0] + rel[1] * rel[1] + rel[2] * rel[2]) + 1e-9f;
        if (d < kRadius)
          for (int c = 0; c < 3; ++c) o[c] += rel[c] / d * (kRadius - d);
        const float most = 0.16f * hang;
        const float l = std::sqrt(o[0] * o[0] + o[1] * o[1] + o[2] * o[2]);
        if (l > most)
          for (int c = 0; c < 3; ++c) o[c] *= most / l;
        for (int c = 0; c < 3; ++c) figure.skinned[v][c] += o[c];
      }
    }

    // Into the world: its forward the way the game's figure faces, up as up,
    // its feet on the game's figure's, as tall.
    const double scale = height / model.height;
    const Vec fm{model.forward[0], 0, model.forward[2]};
    const Vec sm{-fm[2], 0, fm[0]};  // Its side, as fw to sw: a turn about up.
    const Vec fw{figure.facing[0], 0, figure.facing[1]};
    const Vec sw{-fw[2], 0, fw[0]};
    const auto to_world = [&](const std::array<float, 3>& q, bool direction) {
      const Vec m{q[0], q[1], q[2]};
      const double a = dot(m, fm), s = dot(m, sm), y = direction ? q[1] : (q[1] - model.lowest);
      const double k = direction ? 1.0 : scale;
      Vec w{(a * fw[0] + s * sw[0]) * k, y * k, (a * fw[2] + s * sw[2]) * k};
      if (!direction)
        for (int c = 0; c < 3; ++c) w[c] += feet[c];
      return w;
    };
    // Light from above and in front of the camera, with much light all round
    // (as the game's figures are lit).
    // (The camera looks along the way clip w grows.)
    Vec light{-p[3], 0, -p[11]};
    {
      const double l = std::hypot(light[0], light[2]) + 1e-9;
      light = {light[0] / l, 1.2, light[2] / l};
      const double m = std::sqrt(dot(light, light));
      for (double& c : light) c /= m;
    }
    std::vector<std::array<float, 4>> clip(count);
    std::vector<std::array<std::uint8_t, 4>> colour(count);
    for (std::size_t v = 0; v < count; ++v) {
      const Vec w = to_world(figure.skinned[v], false);
      clip[v] = {static_cast<float>(clip_of(w, 0)), static_cast<float>(clip_of(w, 1)), static_cast<float>(clip_of(w, 2)),
                 static_cast<float>(clip_of(w, 3))};
      Vec n = to_world(figure.skinned_normals[v], true);
      const double l = std::sqrt(dot(n, n)) + 1e-9;
      const double lit = 0.72 + 0.38 * std::max(0.0, dot(n, light) / l);
      const auto c = static_cast<std::uint8_t>(std::clamp(lit * 255.0, 0.0, 255.0));
      colour[v] = {c, c, c, 255};
    }
    const std::uint32_t texture_index = static_cast<std::uint32_t>(into.textures.size());
    HardwareScene::Texture texture;
    texture.key = kTextureKey + f;
    texture.width = texture.height = model.texture_size;
    texture.pixels = model.texture;
    into.textures.push_back(std::move(texture));
    const std::uint32_t flags = HardwareScene::kTextured | HardwareScene::kSmooth | (found[f].fog ? HardwareScene::kFog : 0u);
    const std::uint32_t size = static_cast<std::uint32_t>(model.texture_size) * 0x10001u;
    const float texels = static_cast<float>(model.texture_size);
    for (std::size_t t = 0; t + 2 < model.indices.size(); t += 3) {
      bool behind = false;
      for (int k = 0; k < 3; ++k) behind = behind || clip[model.indices[t + k]][3] <= 0.01f;
      if (behind) continue;
      for (int k = 0; k < 3; ++k) {
        const std::uint32_t i = model.indices[t + k];
        HardwareScene::Vertex& out = added.emplace_back();
        const float w = clip[i][3];
        out.position[0] = clip[i][0];
        out.position[1] = clip[i][1];
        double depth;
        if (into.depth_is_w) {
          depth = std::clamp(static_cast<double>(w) * 4096.0, 0.0, 16777215.0) / 16777216.0;
        } else {
          depth = ((clip[i][2] / w) * 16384.0 + 0x3FFF) * 512.0 / 16777216.0;
          depth = std::clamp(depth, 0.0, 1.0);
        }
        out.position[2] = static_cast<float>(depth * w);
        out.position[3] = w;
        out.texel[0] = model.uvs[i][0] * texels;
        out.texel[1] = model.uvs[i][1] * texels;
        std::copy(colour[i].begin(), colour[i].end(), out.colour);
        out.info[0] = texture_index;
        out.info[1] = size;
        out.info[2] = flags;
        out.info[3] = found[f].number | static_cast<std::uint32_t>(k) << HardwareScene::kCornerShift |
                      7u << HardwareScene::kSidesShift;
      }
    }
  }
  if (added.empty()) return true;
  // Drawn with the opaque polygons, before anything blended over them.
  const auto first = static_cast<std::uint32_t>(into.vertices.size());
  into.vertices.insert(into.vertices.end(), added.begin(), added.end());
  std::size_t at = 0;
  while (at < into.runs.size() && into.runs[at].kind == HardwareScene::Kind::Opaque) ++at;
  HardwareScene::Run run;
  run.first = first;
  run.count = static_cast<std::uint32_t>(added.size());
  run.kind = HardwareScene::Kind::Opaque;
  run.number = static_cast<std::uint8_t>(added.front().info[3] & HardwareScene::kNumberMask);
  into.runs.insert(into.runs.begin() + static_cast<std::ptrdiff_t>(at), run);
  return true;
}

}  // namespace bd::app
