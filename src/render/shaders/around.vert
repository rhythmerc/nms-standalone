#version 450
#extension GL_GOOGLE_include_directive : require
#include "noise.glsl"
// The ground on all sides, in one picture: the way up in its middle, the horizon a circle, and a little of what is below it. Each corner has the plain color of its tiles.
layout(location = 0) in vec4 a_place;
layout(location = 1) in vec4 a_tile;
layout(location = 2) in vec4 a_normal; // (as in ground.vert)
layout(set = 1, binding = 0) uniform Frame { vec4 side, ahead, up, eye; vec4 palette[23]; }; // side.w: how much farther than the horizon it goes
layout(set = 1, binding = 1) uniform Object { mat4 world; vec4 middle; vec4 scales; };
layout(location = 0) out vec3 v_world;
layout(location = 1) out vec3 v_normal;
layout(location = 2) out vec3 v_color;
vec3 plain(uint k, float second, float level) {
    const uvec4 p = k >= 20u ? uvec4(k) : k >= 16u ? uvec4(k, k, k + 1u, k + 1u) : k + uvec4(0u, 2u, 1u, 3u);
    return mix(mix(palette[p.x].rgb, palette[p.y].rgb, second), mix(palette[p.z].rgb, palette[p.w].rgb, second), level);
}
void main() {
    const vec2 e = a_normal.zw;
    vec3 n = vec3(e, 1.0 - abs(e.x) - abs(e.y));
    if (n.z < 0.0) n.xy = (1.0 - abs(e.yx)) * vec2(e.x < 0.0 ? -1.0 : 1.0, e.y < 0.0 ? -1.0 : 1.0);
    v_world = a_place.xyz + world[3].xyz, v_normal = normalize(n);
    const vec3 from_middle = a_place.xyz + (world[3].xyz - middle.xyz);
    const float level = smoothstep(0.3, 0.7, asin(clamp(dot(normalize(from_middle), v_normal), 0.0, 1.0)) * 0.63661977), second = smoothstep(0.3, 0.7, second_kind(from_middle, scales));
    v_color = mix(plain(uint(round(max(a_tile.x, 0.0))) % 23u, second, level), plain(uint(round(max(a_tile.y, 0.0))) % 23u, second, level), clamp(a_tile.z, 0.0, 1.0));
    const vec3 d = v_world - eye.xyz;
    const float far = max(length(d), 1e-3);
    gl_Position = vec4(vec2(dot(d, side.xyz), dot(d, ahead.xyz)) / max(far + dot(d, up.xyz), 1e-3 * far) / side.w, 16.0 / (16.0 + far), 1.0);
}
