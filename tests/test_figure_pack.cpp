#include "nds/figure_pack.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#include "temp_dir.h"
#include "test.h"

using bd::nds::FigurePack;
using bd::nds::GeometryEngine;

namespace {

struct Bytes {
  std::vector<std::uint8_t> data;
  template <class T>
  Bytes& put(T value) {
    const auto* p = reinterpret_cast<const std::uint8_t*>(&value);
    data.insert(data.end(), p, p + sizeof(T));
    return *this;
  }
  void write(const std::filesystem::path& file) const {
    std::ofstream out(file, std::ios::binary);
    out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
  }
};

constexpr std::uint64_t kKeys[3] = {0x1111, 0x2222, 0x3333};

// A figure of one joint following bone 0 of the game's, one triangle; the
// game's figure three vertices, all through bone 0's own matrix, which at
// rest is the identity.
void write_figure(const std::filesystem::path& folder) {
  std::filesystem::create_directories(folder);
  std::ofstream(folder / "figure.json")
      << R"({"version": 3, "name": "Test", "joints": [-1], "follows": [0], "rest": [0, 0, 0], "root": 0, "scale": 1})";
  Bytes mesh;
  mesh.put<std::uint32_t>(3).put<std::uint32_t>(3);
  const float corners[3][3] = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}};
  for (const auto& c : corners) {
    mesh.put(c[0]).put(c[1]).put(c[2]).put(0.5f).put(0.5f);
    for (int k = 0; k < 4; ++k) mesh.put<std::uint8_t>(0);
    mesh.put(1.0f).put(0.0f).put(0.0f).put(0.0f);
  }
  mesh.put<std::uint32_t>(0).put<std::uint32_t>(1).put<std::uint32_t>(2);
  mesh.write(folder / "mesh.bin");
  Bytes keys;
  keys.put<std::uint32_t>(3);
  for (std::uint64_t k : kKeys) keys.put(k).put<std::uint32_t>(0);
  keys.write(folder / "keys.bin");
  Bytes makes;
  makes.put<std::uint32_t>(1).put<std::uint32_t>(1).put<std::uint32_t>(0).put(1.0f);
  makes.write(folder / "makes.bin");
  Bytes bones;
  bones.put<std::uint32_t>(1).put<std::uint8_t>(1);
  const float identity[12] = {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0};
  for (float f : identity) bones.put(f);
  bones.write(folder / "bones.bin");
}

bool no_picture(const std::filesystem::path&, int&, int&, std::vector<std::uint32_t>&) { return false; }

// A frame with the game's figure drawn through a matrix that shifts it by
// (100, 200, 300) units of 1/4096 and turns it a quarter about z, with an
// orthographic projection.
GeometryEngine::Frame frame_with_figure() {
  GeometryEngine::Frame frame;
  GeometryEngine::Matrix m{};
  // Points as rows: x -> y, y -> -x (a quarter turn), in 12-bit fixed point.
  m[1] = 4096;
  m[4] = -4096;
  m[10] = 4096;
  m[15] = 4096;
  m[12] = 100;
  m[13] = 200;
  m[14] = 300;
  frame.figure_matrices.push_back(m);
  GeometryEngine::FigureRun run;
  run.projection = {4096, 0, 0, 0, 0, 4096, 0, 0, 0, 0, 4096, 0, 0, 0, 0, 4096};
  run.viewport = {0, 0, 256, 192};
  frame.figure_runs.push_back(run);
  for (std::uint64_t k : kKeys) {
    GeometryEngine::FigureVertex v;
    v.key = k;
    v.run = 1;
    v.matrix = 0;
    frame.figure_vertices.push_back(v);
  }
  return frame;
}

}  // namespace

TEST(figure_pack_reads_a_figure_and_refuses_a_broken_one) {
  bd_test::TempDir dir;
  write_figure(dir.path() / "a");
  std::filesystem::create_directories(dir.path() / "b");
  std::ofstream(dir.path() / "b" / "figure.json") << "{}";
  FigurePack pack;
  std::string error;
  CHECK(pack.load(dir.path(), no_picture, error));
  CHECK(pack.size() == 1);
  CHECK(!error.empty());
  FigurePack none;
  std::string why;
  CHECK(!none.load(dir.path() / "missing", no_picture, why));
}

TEST(figure_pack_places_the_figure_where_its_bone_is_now) {
  bd_test::TempDir dir;
  write_figure(dir.path() / "a");
  FigurePack pack;
  std::string error;
  CHECK(pack.load(dir.path(), no_picture, error));
  const GeometryEngine::Frame frame = frame_with_figure();
  const auto placed = pack.place(frame);
  CHECK(placed.size() == 1);
  CHECK(placed[0].run == 1);
  const FigurePack::Move& m = placed[0].joints[0];
  // The joint's point (1, 0, 0) at rest goes to (100, 4296, 300).
  double out[3];
  for (int r = 0; r < 3; ++r) out[r] = m.scale * m.rotation[r * 3] + m.shift[r];
  CHECK(std::abs(out[0] - 100) < 1e-6);
  CHECK(std::abs(out[1] - 4296) < 1e-6);
  CHECK(std::abs(out[2] - 300) < 1e-6);
  CHECK(std::abs(m.scale - 4096) < 1e-6);

  // Its polygons are left out, others are not.
  GeometryEngine::Polygon mine, other;
  mine.run = 1;
  mine.key = kKeys[1];
  mine.figure_at = 1;
  other.run = 1;
  other.key = 0x9999;
  CHECK(pack.leaves_out(placed, mine));
  CHECK(!pack.leaves_out(placed, other));

  // Its triangle is drawn, with a texture of its own.
  bd::nds::HardwareScene scene;
  pack.draw(placed, scene, 5, false);
  CHECK(scene.vertices.size() == 3);
  CHECK(scene.runs.size() == 1);
  CHECK(scene.textures.size() == 1);
  CHECK((scene.vertices[0].info[3] & bd::nds::HardwareScene::kNumberMask) == 5);
}

TEST(figure_pack_finds_nothing_without_most_of_the_keys) {
  bd_test::TempDir dir;
  write_figure(dir.path() / "a");
  FigurePack pack;
  std::string error;
  CHECK(pack.load(dir.path(), no_picture, error));
  GeometryEngine::Frame frame = frame_with_figure();
  frame.figure_vertices.resize(1);
  CHECK(pack.place(frame).empty());
}
