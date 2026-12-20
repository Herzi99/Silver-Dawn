#include "nds/smooth_models.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace bd::nds {

namespace {

using Vertex = HardwareScene::Vertex;
using Kind = HardwareScene::Kind;

// A point in a space where clip space's lengths are about as the scene's:
// x and y as they are, w for the depth.
struct P3 {
  float x = 0, y = 0, z = 0;
};
P3 operator-(P3 a, P3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
P3 operator+(P3 a, P3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
P3 operator*(P3 a, float k) { return {a.x * k, a.y * k, a.z * k}; }
float dot(P3 a, P3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
P3 cross(P3 a, P3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
float length(P3 a) { return std::sqrt(dot(a, a)); }
P3 point_of(const Vertex& v) { return {v.position[0], v.position[1], v.position[3]}; }

// A point's key: its place, to a 64th of a unit of clip space.
std::uint64_t key_of(const Vertex& v) {
  const auto q = [](float f) { return static_cast<std::uint64_t>(static_cast<std::int64_t>(std::lround(f * 64.0f)) & 0x1FFFFF); };
  return q(v.position[0]) | q(v.position[1]) << 21 | q(v.position[3]) << 42;
}

bool smoothable(Kind kind) {
  return kind == Kind::Opaque || kind == Kind::Translucent || kind == Kind::Overlay || kind == Kind::Solid;
}

struct Normal {
  P3 sum;            // Of the faces' normals, by their area.
  P3 first;          // The first face's (unit) normal, to tell a sharp point.
  bool has_first = false;
  bool sharp = false;
  P3 unit;           // The point's normal; zero where it is sharp.
};

// A vertex between the triangle's corners, at barycentric `b`; its place
// pushed out onto the corners' curved surface.
Vertex between(const Vertex (&c)[3], const float (&b)[3], const P3 (&n)[3], float z_slope, float z_offset, bool z_fit) {
  Vertex v = c[0];
  for (int i = 0; i < 4; ++i) v.position[i] = b[0] * c[0].position[i] + b[1] * c[1].position[i] + b[2] * c[2].position[i];
  for (int i = 0; i < 2; ++i) v.texel[i] = b[0] * c[0].texel[i] + b[1] * c[1].texel[i] + b[2] * c[2].texel[i];
  for (int i = 0; i < 4; ++i)
    v.colour[i] = static_cast<std::uint8_t>(
        std::clamp(std::lround(b[0] * c[0].colour[i] + b[1] * c[1].colour[i] + b[2] * c[2].colour[i]), 0L, 255L));
  // Phong tessellation: the point projected onto each corner's tangent
  // plane, those mixed by the barycentric weights, and three quarters of
  // the way from the flat point to that.
  const P3 flat = point_of(v);
  P3 curved{0, 0, 0};
  bool any = false;
  for (int k = 0; k < 3; ++k) {
    const P3 corner = point_of(c[k]);
    P3 on = flat;
    if (n[k].x != 0 || n[k].y != 0 || n[k].z != 0) {
      on = flat - n[k] * dot(flat - corner, n[k]);
      any = true;
    }
    curved = curved + on * b[k];
  }
  if (any) {
    constexpr float kShape = 0.75f;
    const P3 p = flat * (1.0f - kShape) + curved * kShape;
    v.position[0] = p.x;
    v.position[1] = p.y;
    if (p.z > 1e-6f) {
      // The depth follows w as it does across the triangle.
      if (z_fit) v.position[2] = std::clamp(z_slope * p.z + z_offset, 0.0f, p.z);
      else v.position[2] = v.position[2] / v.position[3] * p.z;
      v.position[3] = p.z;
    }
  }
  return v;
}

}  // namespace

void smooth_models(HardwareScene& scene, int levels) {
  levels = std::clamp(levels, 0, 2);
  if (levels == 0 || scene.vertices.empty()) return;
  std::vector<Vertex>& in = scene.vertices;
  // Which triangles are smoothed: those of runs of the kinds above, with
  // perspective (not one w for all three corners).
  std::vector<char> smooth(in.size() / 3, 0);
  for (const HardwareScene::Run& run : scene.runs) {
    if (!smoothable(run.kind)) continue;
    for (std::uint32_t t = run.first / 3; t < (run.first + run.count) / 3 && t < smooth.size(); ++t) {
      const Vertex* c = &in[3 * std::size_t{t}];
      if ((c[0].info[2] & HardwareScene::kFlat) != 0) continue;
      const float w0 = c[0].position[3], w1 = c[1].position[3], w2 = c[2].position[3];
      if (std::abs(w0 - w1) < 1e-4f && std::abs(w0 - w2) < 1e-4f) continue;
      smooth[t] = 1;
    }
  }
  // The normals of the points, from the faces around them.
  std::unordered_map<std::uint64_t, Normal> normals;
  normals.reserve(in.size());
  constexpr float kSharp = 0.5f;  // cos 60°: faces this far apart make a point sharp.
  for (std::size_t t = 0; t < smooth.size(); ++t) {
    if (!smooth[t]) continue;
    const Vertex* c = &in[3 * t];
    const P3 face = cross(point_of(c[1]) - point_of(c[0]), point_of(c[2]) - point_of(c[0]));
    const float len = length(face);
    if (len < 1e-9f) continue;
    const P3 unit = face * (1.0f / len);
    for (int k = 0; k < 3; ++k) {
      Normal& n = normals[key_of(c[k])];
      n.sum = n.sum + face;
      if (!n.has_first) {
        n.first = unit;
        n.has_first = true;
      } else if (dot(n.first, unit) < kSharp) {
        n.sharp = true;
      }
    }
  }
  for (auto& [key, n] : normals) {
    const float len = length(n.sum);
    n.unit = n.sharp || len < 1e-9f ? P3{} : n.sum * (1.0f / len);
  }

  // The triangles again, smoothed ones cut; the runs moved to match.
  const int cuts = 1 << levels;  // Along each side.
  std::vector<Vertex> out;
  out.reserve(in.size() * 2);
  std::vector<std::uint32_t> start(smooth.size() + 1, 0);
  for (std::size_t t = 0; t < smooth.size(); ++t) {
    start[t] = static_cast<std::uint32_t>(out.size());
    const Vertex (&c)[3] = *reinterpret_cast<const Vertex(*)[3]>(&in[3 * t]);
    if (!smooth[t]) {
      out.insert(out.end(), c, c + 3);
      continue;
    }
    P3 n[3];
    for (int k = 0; k < 3; ++k) {
      const auto it = normals.find(key_of(c[k]));
      n[k] = it == normals.end() ? P3{} : it->second.unit;
    }
    // The depth as a line of w, from the corners (perspective: z = a w + b).
    float sw = 0, sz = 0, sww = 0, swz = 0;
    for (int k = 0; k < 3; ++k) {
      const float w = c[k].position[3], z = c[k].position[2];
      sw += w;
      sz += z;
      sww += w * w;
      swz += w * z;
    }
    const float det = 3 * sww - sw * sw;
    const bool z_fit = std::abs(det) > 1e-6f;
    const float z_slope = z_fit ? (3 * swz - sw * sz) / det : 0.0f;
    const float z_offset = z_fit ? (sz - z_slope * sw) / 3 : 0.0f;
    // The sides of the polygon among the triangle's (info[3]), and the rest
    // of info[3] without the corner and the sides.
    const std::uint32_t sides = (c[0].info[3] >> HardwareScene::kSidesShift) & 7u;
    const std::uint32_t keep = c[0].info[3] & ~(3u << HardwareScene::kCornerShift) & ~(7u << HardwareScene::kSidesShift);
    // A grid of `cuts` steps along each side; each small triangle's corners
    // by their steps (i along corner 1, j along corner 2).
    const auto make = [&](int i, int j, std::uint32_t corner) {
      const float b1 = static_cast<float>(i) / cuts, b2 = static_cast<float>(j) / cuts;
      const float b[3] = {1.0f - b1 - b2, b1, b2};
      Vertex v;
      if (i == 0 && j == 0) v = c[0];
      else if (i == cuts && j == 0) v = c[1];
      else if (i == 0 && j == cuts) v = c[2];
      else v = between(c, b, n, z_slope, z_offset, z_fit);
      v.info[3] = keep | corner << HardwareScene::kCornerShift;
      return v;
    };
    // A small triangle's sides that lie on the big one's sides of the
    // polygon: side k is across from its corner k.
    const auto put = [&](const int (&ij)[3][2]) {
      std::uint32_t small_sides = 0;
      for (int k = 0; k < 3; ++k) {
        const int a = (k + 1) % 3, b = (k + 2) % 3;
        // On the big side across from corner 0 (i + j = cuts), from corner 1
        // (i = 0) or from corner 2 (j = 0).
        if ((sides & 1u) && ij[a][0] + ij[a][1] == cuts && ij[b][0] + ij[b][1] == cuts) small_sides |= 1u << k;
        if ((sides & 2u) && ij[a][0] == 0 && ij[b][0] == 0) small_sides |= 1u << k;
        if ((sides & 4u) && ij[a][1] == 0 && ij[b][1] == 0) small_sides |= 1u << k;
      }
      for (std::uint32_t k = 0; k < 3; ++k) {
        Vertex v = make(ij[k][0], ij[k][1], k);
        v.info[3] |= small_sides << HardwareScene::kSidesShift;
        out.push_back(v);
      }
    };
    for (int j = 0; j < cuts; ++j) {
      for (int i = 0; i + j < cuts; ++i) {
        put({{i, j}, {i + 1, j}, {i, j + 1}});
        if (i + j + 1 < cuts) put({{i + 1, j}, {i + 1, j + 1}, {i, j + 1}});
      }
    }
  }
  start[smooth.size()] = static_cast<std::uint32_t>(out.size());
  for (HardwareScene::Run& run : scene.runs) {
    const std::uint32_t first = run.first / 3, end = (run.first + run.count) / 3;
    if (first > smooth.size() || end > smooth.size()) continue;
    run.first = start[first];
    run.count = start[end] - start[first];
  }
  in = std::move(out);
}

}  // namespace bd::nds
