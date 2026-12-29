#version 450
#extension GL_GOOGLE_include_directive : require
#include "light.glsl"
layout(location = 0) in vec3 v_world;
layout(location = 1) in vec3 v_normal;
layout(location = 2) flat in uint v_tile;
layout(set = 2, binding = 0) uniform sampler2DArray tiles; // hue, saturation, value
layout(set = 2, binding = 1) uniform sampler2DArray substances;
layout(set = 3, binding = 1) uniform Planet { vec4 planet; vec4 average[23]; vec4 palette[23]; };
layout(location = 0) out vec4 o_color;
vec3 rgb(vec3 c) { return c.z * mix(vec3(1.0), clamp(abs(fract(c.xxx + vec3(1.0, 2.0 / 3.0, 1.0 / 3.0)) * 6.0 - 3.0) - 1.0, 0.0, 1.0), c.y); }
// A tile's color, its hue and brightness moved from the picture's own to this planet's.
vec3 tile(uint k, vec2 uv, vec2 dx, vec2 dy) {
    const vec3 t = k < 16u ? textureGrad(tiles, vec3(uv, k), dx, dy).xyz : textureGrad(substances, vec3(uv, k & 15u), dx, dy).xyz;
    return rgb(vec3(fract(t.x - average[k].x + palette[k].x), clamp(min(palette[k].y, t.y), 0.0, 1.0), clamp(t.z - average[k].z + palette[k].z, 0.0, 1.0)));
}
void main() {
    const vec3 n = normalize(v_normal), from = v_world - planet.xyz;
    const float far = distance(v_world, eye.xyz), flatness = dot(n, normalize(from));
    // The tile for slopes comes two after the one for flat ground (the game's order: flat, its other, slope, its other).
    const uint flat_tile = v_tile, steep_tile = v_tile < 16u ? (v_tile + 1u) & 15u : v_tile;
    const float steep = 1.0 - smoothstep(0.55, 0.75, flatness);
    // The side it is seen from most, and a scale by distance: larger tiles far off, two scales mixed over each change.
    const vec3 w = abs(n);
    const vec3 at = mod(from, 2048.0);
    const vec2 uv = w.x > w.y && w.x > w.z ? at.yz : w.y > w.z ? at.zx : at.xy;
    const vec2 dx = w.x > w.y && w.x > w.z ? dFdx(v_world).yz : w.y > w.z ? dFdx(v_world).zx : dFdx(v_world).xy;
    const vec2 dy = w.x > w.y && w.x > w.z ? dFdy(v_world).yz : w.y > w.z ? dFdy(v_world).zx : dFdy(v_world).xy;
    const float level = clamp(log2(max(far, 1.0) / 24.0), 0.0, 9.0), near = exp2(-floor(level)) * 0.25, mixed = smoothstep(0.6, 1.0, fract(level));
    vec3 c = tile(steep > 0.5 ? steep_tile : flat_tile, uv * near, dx * near, dy * near);
    if (mixed > 0.0) c = mix(c, tile(steep > 0.5 ? steep_tile : flat_tile, uv * near * 0.5, dx * near * 0.5, dy * near * 0.5), mixed);
    o_color = vec4(lit(linear(c), n, v_world), gl_FragCoord.z);
}
