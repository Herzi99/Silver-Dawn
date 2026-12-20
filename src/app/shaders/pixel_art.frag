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
// 2D's edges over it are.
#version 450

layout(location = 0) in vec2 v_place;
layout(location = 0) out vec4 o_edges;

layout(set = 2, binding = 0) uniform sampler2D u_screen;  // 256 by 192; alpha: the mark.
// Widescreen: for each line, kSide columns left of the screen, then kSide
// right of it (where u_info.z is 1).
layout(set = 2, binding = 1) uniform sampler2D u_sides;
const int kSide = 97;  // nds::DisplayEngine::kSideColumns
layout(set = 3, binding = 0) uniform PixelArt {
  // x: 1 where a kept capture is put in (compose.frag's u_put_info.x); y: 1
  // where there is no scene (u_put_info.z); z: 1 where u_sides holds the
  // sides (u_put_info.w).
  uvec4 u_info;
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

vec4 key_of(vec4 screen) {
  const uvec4 bytes = uvec4(screen * 255.0 + 0.5);
  float kind = 0.0;
  if ((bytes.a & 128u) != 0u && u_info.y == 0u) kind = 1.0;      // The scene.
  else if ((bytes.r & 1u) != 0u && u_info.x != 0u) kind = 2.0;   // A kept capture under it.
  else if ((bytes.a & 128u) == 0u && (bytes.a & 3u) == 1u) kind = 3.0;  // Blended with the scene below.
  if (kind == 1.0 || kind == 2.0) return vec4(0.0, 0.0, 0.0, kind);
  const uvec3 six = bytes.rgb >> 2u;
  const vec3 c = vec3(six << 2u | six >> 4u);
  return vec4(dot(c, vec3(0.299, 0.587, 0.114)), dot(c, vec3(-0.169, -0.331, 0.5)), dot(c, vec3(0.5, -0.419, -0.081)),
              kind);
}
vec4 key_at(ivec2 c) {
  c.y = clamp(c.y, 0, 191);
  if (c.x >= 0 && c.x < 256) return key_of(texelFetch(u_screen, c, 0));
  vec4 pixel;
  if (side_pixel(c, pixel)) return key_of(pixel);
  return key_of(texelFetch(u_screen, ivec2(clamp(c.x, 0, 255), c.y), 0));
}
float apart(vec4 p, vec4 q) {
  if (p.w != q.w) return 1024.0;
  if (p.w == 1.0 || p.w == 2.0) return 0.0;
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
