// Smooth pixel art (Silver Dawn, Screen filtering): for each of the
// screen's pixels, and each of the sides' in widescreen, the edges across
// its four corners, as gfx::pixel_art::corners() finds them (xBR level 2,
// by Hyllian, MIT licence; third_party/xbr/NOTICE.txt): four bits a corner
// (kEdge45 1, kShallow 2, kSteep 4, kTakesSide 8), the corners bottom
// right, bottom left, top right, top left; the low byte in red, the high
// in green. Column c of the screen (-kSide to 255 + kSide) is pixel
// c + kSide here. compose.frag's smooth_2d() takes them from there, once
// for each pixel of the screen rather than for each pixel drawn.
//
// The pixels are compared by their colour, in the top six bits a part, and
// by what shows there: those that show the 3D scene (or a kept capture
// under it) are all alike, so that the scene is never smoothed, but the
// 2D's edges over it are; but a flat scene (a menu's letters and icons,
// drawn in 3D) by its colour at each pixel's middle, as the 2D.
#version 450

layout(location = 0) in vec2 v_place;
layout(location = 0) out vec4 o_edges;

layout(set = 2, binding = 0) uniform sampler2D u_screen;  // 256 by 192; alpha: the mark.
// Widescreen: for each line, kSide columns left of the screen, then kSide
// right of it (where u_info.z is 1).
layout(set = 2, binding = 1) uniform sampler2D u_sides;
const int kSide = 97;  // nds::DisplayEngine::kSideColumns
// The scene (compose.frag's u_scene): colour times alpha, and alpha.
layout(set = 2, binding = 2) uniform sampler2D u_scene;
layout(set = 3, binding = 0) uniform PixelArt {
  // x: 1 where a kept capture is put in (compose.frag's u_put_info.x); y: 1
  // where there is no scene (u_put_info.z); z: 1 where u_sides holds the
  // sides (u_put_info.w); w: 1 where the scene is flat (a menu's letters
  // and icons), compared by its colour at each pixel's middle.
  uvec4 u_info;
  // As compose.frag's u_wide: x, 1 in widescreen; y, where the screen's
  // 256 columns start in the scene, z, how much of its width they are.
  vec4 u_wide;
};

bool side_pixel(ivec2 c, out vec4 pixel) {
  if (u_info.z == 0u) return false;
  int i;
  if (c.x < 0 && c.x >= -kSide) i = c.x + kSide;
  else if (c.x >= 256 && c.x < 256 + kSide) i = kSide + c.x - 256;
  else return false;
  pixel = texelFetch(u_sides, ivec2(i, c.y), 0);
  return true;
}

// The colour of `screen`, pixel `c` of the screen.
vec4 key_of(vec4 screen, ivec2 c) {
  const uvec4 bytes = uvec4(screen * 255.0 + 0.5);
  float kind = 0.0;
  if ((bytes.a & 128u) != 0u && u_info.y == 0u) {
    // Marked for the scene: where it has no pixel at the pixel's middle,
    // the picture below shows (a menu over an empty 3D layer), compared as
    // the 2D; where it is flat, by its colour there; else the scene.
    const vec2 middle = (vec2(c) + 0.5) / vec2(256.0, 192.0);
    const vec4 scene = texture(u_scene, vec2(u_wide.x > 0.5 ? u_wide.y + middle.x * u_wide.z : middle.x, middle.y));
    if (scene.a >= 0.5 / 63.0) {
      if (u_info.w == 0u) return vec4(0.0, 0.0, 0.0, 1.0);
      const vec3 s = scene.rgb / scene.a * 255.0;
      return vec4(dot(s, vec3(0.299, 0.587, 0.114)), dot(s, vec3(-0.169, -0.331, 0.5)),
                  dot(s, vec3(0.5, -0.419, -0.081)), 0.0);
    }
  }
  else if ((bytes.r & 1u) != 0u && u_info.x != 0u) kind = 2.0;   // A kept capture under it.
  if (kind == 1.0 || kind == 2.0) return vec4(0.0, 0.0, 0.0, kind);
  const uvec3 six = bytes.rgb >> 2u;
  const vec3 rgb = vec3(six << 2u | six >> 4u);
  return vec4(dot(rgb, vec3(0.299, 0.587, 0.114)), dot(rgb, vec3(-0.169, -0.331, 0.5)),
              dot(rgb, vec3(0.5, -0.419, -0.081)), kind);
}
vec4 key_at(ivec2 c) {
  c.y = clamp(c.y, 0, 191);
  if (c.x >= 0 && c.x < 256) return key_of(texelFetch(u_screen, c, 0), c);
  vec4 pixel;
  if (side_pixel(c, pixel)) return key_of(pixel, c);
  const ivec2 edge = ivec2(clamp(c.x, 0, 255), c.y);
  return key_of(texelFetch(u_screen, edge, 0), edge);
}
// The scene's pixels (or a capture's) from the 2D's: as far apart as two
// quite different colours, not more, so that xBR's sums still weigh the
// colours around them.
float apart(vec4 p, vec4 q) {
  if (p.w != q.w) return 128.0;
  if (p.w != 0.0) return 0.0;
  return abs(p.x - q.x) + 7.0 / 48.0 * abs(p.y - q.y) + 6.0 / 48.0 * abs(p.z - q.z);
}
bool same(vec4 p, vec4 q) { return apart(p, q) < 1.0; }  // gfx::pixel_art::kSame

// One corner's edges (gfx::pixel_art::kEdge45 1, kShallow 2, kSteep 4,
// kTakesSide 8) of pixel `e`, towards `d` (1 or -1 each way).
uint corner_edges(ivec2 e, ivec2 d) {
  const vec4 E = key_at(e), F = key_at(e + ivec2(d.x, 0)), H = key_at(e + ivec2(0, d.y));
  if (same(E, F) || same(E, H)) return 0u;
  const vec4 B = key_at(e + ivec2(0, -d.y)), C = key_at(e + ivec2(d.x, -d.y)), D = key_at(e + ivec2(-d.x, 0));
  const vec4 G = key_at(e + ivec2(-d.x, d.y)), I = key_at(e + d), F4 = key_at(e + ivec2(2 * d.x, 0));
  const vec4 I4 = key_at(e + ivec2(2 * d.x, d.y)), H5 = key_at(e + ivec2(0, 2 * d.y)), I5 = key_at(e + ivec2(d.x, 2 * d.y));
  const float across = apart(E, C) + apart(E, G) + apart(I, F4) + apart(I, H5) + 4.0 * apart(H, F);
  const float through = apart(H, D) + apart(H, I5) + apart(F, I4) + apart(F, B) + 4.0 * apart(E, I);
  if (!(across < through)) return 0u;
  const bool takes = (!same(F, B) && !same(H, D)) || (same(E, I) && !same(F, I4) && !same(H, I5)) ||
                     same(E, G) || same(E, C);
  if (!takes) return 0u;
  // Nor the corner of a block two pixels or more each way whose two sides
  // go on straight past it (a box's, a window's): it stays square.
  if (same(E, B) && same(E, D) && same(E, key_at(e - d)) && same(F, C) && same(H, G)) return 0u;
  uint edges = 1u;
  const float fg = apart(F, G), hc = apart(H, C);
  if (2.0 * fg <= hc && !same(E, G) && !same(D, G)) edges |= 2u;
  if (fg >= 2.0 * hc && !same(E, C) && !same(B, C)) edges |= 4u;
  if (apart(E, F) <= apart(E, H)) edges |= 8u;
  return edges;
}


void main() {
  const ivec2 e = ivec2(floor(gl_FragCoord.xy)) - ivec2(kSide, 0);
  const vec4 E = key_at(e);
  uint all = 0u;
  if (!(same(E, key_at(e + ivec2(1, 0))) && same(E, key_at(e + ivec2(-1, 0))) && same(E, key_at(e + ivec2(0, 1))) &&
        same(E, key_at(e + ivec2(0, -1)))))
    for (int c = 0; c < 4; ++c) all |= corner_edges(e, ivec2((c & 1) == 0 ? 1 : -1, c < 2 ? 1 : -1)) << (4 * c);
  o_edges = vec4(float(all & 255u), float(all >> 8), 0.0, 255.0) / 255.0;
}
