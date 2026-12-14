// Silver Dawn: the player's own 3D figures, drawn in the field in place of
// the game's.
//
// A figure is a skinned model with its animations (a .sdchar file, made by
// tools/characters/make_character.py from the player's own model and
// animations; none of it belongs in the repository). `figures.txt` in the
// figures' folder names, for each, the textures of the game's figure it
// stands in for (their names in the asset dump), one figure a line:
//
//   matthew.sdchar ee49362988055727
//
// Each frame, the game's figure is found in the scene by its textures; where
// it stands, how tall it is and which way it faces are worked out from its
// corners and the recording's matrices (the field's camera is in its
// projection, the field itself in world space). Its triangles are left out,
// and the figure is skinned (standing, walking or running, by how fast the
// game's figure moves) and put in their place.
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "nds/geometry_engine.h"
#include "nds/hardware_scene.h"

namespace bd::app {

struct CharacterModel {
  struct Clip {
    std::string name;
    float fps = 30;
    std::size_t frames = 0;
    std::vector<float> matrices;  // frames * joints * 12 (rows of a 3 by 4 matrix).
  };
  std::size_t joints = 0;
  float height = 1;
  std::array<float, 3> forward{1, 0, 0};
  std::vector<std::array<float, 3>> positions, normals;
  std::vector<std::array<float, 2>> uvs;
  std::vector<std::array<std::uint16_t, 4>> joint_of;
  std::vector<std::array<float, 4>> weights;
  std::vector<std::uint32_t> indices;
  int texture_size = 0;
  std::shared_ptr<const std::vector<std::uint32_t>> texture;
  std::vector<Clip> clips;
  float lowest = 0;  // Its feet (y).
  // Where the scarf hangs (0 at the knot, 1 at its ends), for each vertex; empty
  // without one.
  std::vector<float> hang;
  std::vector<std::uint32_t> group;                     // Points at one place (seams).
  std::vector<std::uint32_t> neighbour_start, neighbours;  // Each point's, along the cloth.
  std::uint32_t spine = 0, neck = 0;                    // Joints the cloth stays outside of,
  std::array<float, 3> spine_at{}, neck_at{};           // where they are in its bind pose.

  const Clip* clip(const std::string& name) const;
};

bool read_character(const std::filesystem::path& path, CharacterModel& model, std::string& error);

class CharacterLayer {
 public:
  // Reads `folder`/figures.txt and the figures it names. False with none.
  bool load(const std::filesystem::path& folder, std::string& error);
  bool empty() const { return figures_.empty(); }
  std::size_t size() const { return figures_.size(); }

  // `scene` with the game's figures replaced by the player's, into `into`;
  // false (and `into` untouched) where none of them is in it. `recording`:
  // the scene's (for the camera); `seconds`: the game's time; `view`: a
  // camera turned from the game's (nds::Display::scene_from_view), if so.
  bool apply(const nds::HardwareScene& scene, const nds::GeometryEngine::Recording& recording, double seconds,
             nds::HardwareScene& into, const nds::GeometryEngine::Matrix* view = nullptr);

 private:
  struct Figure {
    CharacterModel model;
    std::vector<std::uint64_t> textures;
    // Its state from frame to frame.
    bool seen = false;
    double last_seconds = 0;
    std::array<double, 3> last_feet{};
    double speed = 0;      // Smoothed, in its heights a second.
    double phase = 0;      // Seconds into the clip.
    int clip = 0;          // 0 idle, 1 walk, 2 run.
    double blend_from_phase = 0;
    int blend_from = -1;
    double blend = 1;      // 0 to 1, from blend_from to clip.
    std::array<double, 2> facing{1, 0};
    std::vector<std::array<float, 3>> offsets, velocities;  // The scarf's.
    std::vector<std::array<float, 3>> skinned;              // Scratch.
    std::vector<std::array<float, 3>> skinned_normals;
  };
  std::vector<Figure> figures_;
};

}  // namespace bd::app
