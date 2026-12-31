#version 450
#extension GL_GOOGLE_include_directive : require
#include "eyes.glsl"
// What is laid over an eye (effects.frag), in tiles, of which only those are drawn that the effect and the lens show something of.
const uint kTiles = 16u; // Panels::kTiles
layout(set = 1, binding = 0) uniform Tiles { uvec4 shown[4]; }; // a bit each, row by row from the top; the left eye's, the right eye's
layout(location = 0) out vec2 v_at;
void main() {
    const uint tile = uint(gl_VertexIndex) / 6u, corner = uint(gl_VertexIndex) % 6u, bit = tile + uint(EYE) * kTiles * kTiles;
    const bool is = (shown[bit >> 7][bit >> 5 & 3u] >> (bit & 31u) & 1u) != 0u;
    const vec2 at = vec2(tile % kTiles, tile / kTiles) + vec2(corner == 1u || corner == 4u || corner == 5u, corner == 2u || corner == 3u || corner == 5u);
    v_at = at * (2.0 / float(kTiles)) - 1.0;
    gl_Position = is ? vec4(v_at.x, -v_at.y, 0.0, 1.0) : vec4(2.0, 2.0, 2.0, 1.0);
}
