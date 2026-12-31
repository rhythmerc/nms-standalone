#version 450
#extension GL_GOOGLE_include_directive : require
#include "eyes.glsl"
#define LAMPS
#include "light.glsl"
// An asteroid: made as a planet's ground is, but of one tile at one size, laid on from the side it is seen from.
layout(location = 0) in vec3 v_world;
layout(location = 1) in vec3 v_normal;
layout(location = 2) in vec3 v_local;
layout(location = 3) flat in mat3 v_turned;
layout(set = 2, binding = 0) uniform sampler2DArray tiles;        // hue, saturation, value
layout(set = 2, binding = 11) uniform sampler2DArray tile_shapes; // normal, height, roughness
layout(set = 3, binding = 1) uniform Rock { vec4 average, palette; uvec4 lamps_on; };

void main() {
    const vec3 n = normalize(v_normal), w = abs(n), at = v_local / 256.0;
    const int side = w.x > w.y && w.x > w.z ? 0 : w.y > w.z ? 1 : 2;
    const vec2 uv = side == 0 ? at.yz : side == 1 ? at.zx : at.xy;
    const vec3 lx = dFdx(at), ly = dFdy(at);
    const vec2 dx = side == 0 ? lx.yz : side == 1 ? lx.zx : lx.xy, dy = side == 0 ? ly.yz : side == 1 ? ly.zx : ly.xy;
    const vec3 t = textureGrad(tiles, vec3(uv, 0.0), dx, dy).xyz;
    const vec4 s = textureGrad(tile_shapes, vec3(uv, 0.0), dx, dy);
    const float hue = fract(t.x - average.x + palette.x), full = clamp(min(palette.y, t.y), 0.0, 1.0), value = clamp(t.z - average.z + palette.z, 0.0, 1.0);
    const vec3 color = value * mix(vec3(1.0), clamp(abs(fract(vec3(hue) + vec3(1.0, 2.0 / 3.0, 1.0 / 3.0)) * 6.0 - 3.0) - 1.0, 0.0, 1.0), full);
    // The tile's normal, turned as the rock's own is from the side's.
    const vec2 lean = vec2(s.x * 2.0 - 1.0, 1.0 - s.y * 2.0);
    const vec3 tn = side == 0 ? n.yzx : side == 1 ? n.zxy : n;
    const vec3 base = vec3(tn.xy, abs(tn.z) + 1.0), bent = vec3(-lean, sqrt(max(1.0 - dot(lean, lean), 0.0)));
    vec3 r = base * dot(base, bent) / base.z - bent;
    r.z *= tn.z < 0.0 ? -1.0 : 1.0;
    r = side == 0 ? r.zxy : side == 1 ? r.yzx : r;
    layers = lamps_on.x, own_lamps = lamps_on.y;
    o_color = vec4(lit(linear(color), normalize(v_turned * r), v_world, vec4(s.w, 0.0, 0.365, 0.0)), sqrt(gl_FragCoord.z));
}
