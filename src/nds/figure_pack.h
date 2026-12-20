// Silver Dawn: a model pack, the player's own figures drawn in place of the
// game's, moving as the game moves its own.
//
// A pack is a folder beside the ROM, named as it with ".models" (like a
// texture pack's ".textures"), with a folder for each figure. None of it
// belongs in the repository: the figures are the player's, and what ties
// them to the game's comes from the player's ROM. A figure's folder holds:
//
//   figure.json  {"version": 3, "name": ..., "joints": [parent, ...], "follows": [bone, ...],
//                 "rest": [x, y, z, ...], "root": joint, "scale": s, "picture": "picture.png"}
//                for each joint of the new figure: its parent (-1 for none),
//                the bone of the game's figure it turns with (-1 for none)
//                and where it is at rest; the joint it stands on; and the
//                scale the game's model draws its vertices at
//   mesh.bin     u32 vertices, u32 indices; for each vertex f32 x y z, f32 u v,
//                u8 joints[4], f32 weights[4]; then the u32 indices, three a triangle
//   keys.bin     u32 n; for each vertex of the game's figure u64 key, u32 make
//   makes.bin    u32 n; for each make u32 count, then count times u32 bone, f32 weight
//   bones.bin    u32 n; for each bone of the game's figure u8 known, f32 back[12]
//   picture.png  its texture
//
// All little-endian; matrices of 4 rows of 3 (the last the shift), points
// as rows. A vertex of the game's figure (GeometryEngine::FigureVertex::key)
// goes through a matrix it was made by (its "make"): one bone's, or a mix of
// bones' by weight. `back` takes the model's space at rest to that bone's.
// The new figure's places are in the model's space at rest: it is fitted to
// the game's figure's height when the pack is made, its proportions its own.
//
// Each frame the game's figure is found among the polygons the geometry
// engine captured (GeometryEngine::set_figure_capture): the stretch of a run
// with most of its keys. From the matrices its vertices went through, each
// bone's move from rest to now follows: at once for a bone's own, by taking
// the others out of a mix for the rest. Each joint of the new figure turns as
// the bone it follows (or as its parent), keeping its own lengths from the
// root, which goes where its bone takes it. The figure is skinned by those,
// the game's figure's polygons left out of the scene and its own triangles
// drawn in their place.
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "nds/geometry_engine.h"
#include "nds/hardware_scene.h"

namespace bd::nds {

class FigurePack {
 public:
  // A picture as red, green, blue and alpha bytes (red lowest), row after
  // row; false where it cannot be read.
  using ReadPicture =
      std::function<bool(const std::filesystem::path& file, int& width, int& height, std::vector<std::uint32_t>& rgba)>;
  // Reads the figures in `folder`. False with none; `error` says why, where
  // a figure could not be read (the others are kept).
  bool load(const std::filesystem::path& folder, const ReadPicture& read_picture, std::string& error);
  std::size_t size() const { return entries_.size(); }
  bool empty() const { return entries_.empty(); }

  // A joint's move from rest: p -> scale * rotation * p + shift.
  struct Move {
    std::array<double, 9> rotation{1, 0, 0, 0, 1, 0, 0, 0, 1};  // Rows.
    double scale = 1;
    std::array<double, 3> shift{};
  };
  // A figure found in a frame.
  struct Placed {
    std::size_t entry = 0;
    std::uint32_t run = 0;
    // Where in Frame::figure_vertices its own are: another model's vertex
    // can have the same key.
    std::uint32_t first = 0, last = 0;
    std::vector<Move> joints;
    GeometryEngine::Matrix projection{};
    std::array<std::uint16_t, 4> viewport{};
  };
  std::vector<Placed> place(const GeometryEngine::Frame& frame) const;
  // Whether `polygon` is one of a placed figure's, left out of the scene.
  bool leaves_out(const std::vector<Placed>& placed, const GeometryEngine::Polygon& polygon) const;
  // The placed figures' triangles, at the end of `scene` (opaque), with the
  // polygon number and fog of the polygons they stand in for.
  void draw(const std::vector<Placed>& placed, HardwareScene& scene, std::uint8_t number, bool fog) const;


 private:
  struct Vertex {
    std::array<float, 3> position{}, normal{};
    std::array<float, 2> uv{};
    std::array<std::uint8_t, 4> joints{};
    std::array<float, 4> weights{};
  };
  struct Make {
    std::vector<std::pair<std::uint32_t, double>> bones;  // Bone, weight.
  };
  using Matrix43 = std::array<double, 12>;  // Rows: x, y, z, shift (points as rows).
  struct Entry {
    std::string name;
    std::vector<int> parents;
    std::vector<int> follows;
    std::vector<std::array<double, 3>> rest;
    std::size_t root = 0;
    std::vector<std::size_t> order;  // Joints, each after its parent.
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
    std::unordered_map<std::uint64_t, std::uint32_t> keys;  // Key -> make.
    std::vector<Make> makes;
    std::vector<bool> known;
    std::vector<Matrix43> back;
    double scale = 1;
    std::size_t corners = 0;  // Of its polygons, as sent (0: not known).
    int width = 0, height = 0;
    std::shared_ptr<const std::vector<std::uint32_t>> pixels, hd_pixels;
    int hd_scale = 0;
  };
  bool read_entry(const std::filesystem::path& folder, const ReadPicture& read_picture, Entry& entry,
                  std::string& error);
  std::vector<Entry> entries_;
  // Which entries have each key.
  std::unordered_map<std::uint64_t, std::vector<std::uint32_t>> by_key_;
};

}  // namespace bd::nds
