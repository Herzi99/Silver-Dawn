// Silver Dawn, an experiment: the game's 3D models drawn rounder.
//
// The DS draws models of few polygons, with corners where there would be
// curves. Here each triangle of a scene for the graphics hardware is cut
// into four (or sixteen with two levels), and the new points are pushed out
// onto the curved surface that the corners' normals describe (Phong
// tessellation, Boubekeur and Alexa 2008). The normals are not in the
// scene: each corner's is the mean of the triangles around its point.
// Where those disagree much (a house's corner, the edge of a wall) the point
// is sharp and moves nothing, so that only rounded shapes get rounder.
// Points are found by their place in clip space; neighbouring triangles cut
// their common side alike, so no gaps open.
//
// Left as they are: flat triangles (a HUD, a menu: one w), shadows and
// their masks, and what is drawn without perspective.
#pragma once

#include "nds/hardware_scene.h"

namespace bd::nds {

// Cuts each triangle `levels` times (0: nothing done; at most 2).
void smooth_models(HardwareScene& scene, int levels);

}  // namespace bd::nds
