#version 450
#extension GL_GOOGLE_include_directive : require
#include "eyes.glsl"
// A mesh that moved by itself, where it is and where it was in the last frame: for the shared engine's movers.frag.
layout(location = 0) in vec4 a_place;
#ifdef SKINNED
layout(location = 4) in uvec4 a_joints;
layout(location = 5) in vec4 a_weights;
layout(std430, set = 0, binding = 0) readonly buffer Bones { vec4 rows[]; };
#endif
#ifdef MANY // plants, which lean with the wind (mesh.vert): `was`: what is added to their places; beyond how many meters none is drawn
struct One { vec4 x, y, z; float bend, far, size, level; vec4 at; vec4 low, high; float levels[4]; uint more[12]; }; // x.w, y.w: how it leans; z.w, at.w: how in the last frame
layout(std430, set = 0, binding = 0) readonly buffer Which { One which[]; };
layout(std430, set = 0, binding = 1) readonly buffer Seen { uint seen[]; };
#endif
layout(set = 1, binding = 0) uniform Views { mat4 now[2], last[2]; };
layout(set = 1, binding = 1) uniform Object { mat4 world, was; uvec4 first; }; // where its bones begin, and the last frame's
layout(location = 0) out vec4 v_now;
layout(location = 1) out vec4 v_was;
layout(location = 2) flat out float v_through;
layout(location = 3) flat out int v_view;
#ifdef SKINNED
vec4 moved(uint from) {
    mat3x4 bone = mat3x4(0.0);
    for (int i = 0; i < 4; i++) if (a_weights[i] > 0.001) { const uint r = from + a_joints[i] * 3; bone += mat3x4(rows[r], rows[r + 1], rows[r + 2]) * a_weights[i]; }
    return vec4(vec4(a_place.xyz, 1.0) * bone, 1.0);
}
#else
vec4 moved(uint from) { return vec4(a_place.xyz, 1.0); }
#endif
void main() {
#ifdef MANY
    const One o = which[seen[first.x + gl_InstanceIndex] >> 12];
    const vec3 there = o.at.xyz + was[0].xyz;
    const vec4 at = now[EYE] * vec4(there, 1.0);
    v_through = 0.0, v_view = int(EYE);
    if (at.w > was[0].w || (o.x.w == o.z.w && o.y.w == o.at.w)) { v_now = v_was = gl_Position = vec4(0.0, 0.0, -1.0, 1.0); return; }
    const vec3 here = (world * vec4(a_place.xyz, 1.0)).xyz, base = there + o.x.xyz * here.x + o.y.xyz * here.y + o.z.xyz * here.z;
    v_now = now[EYE] * vec4(base + (o.x.xyz * o.x.w + o.z.xyz * o.y.w) * here.y, 1.0);
    v_was = last[EYE] * vec4(base + (o.x.xyz * o.z.w + o.z.xyz * o.at.w) * here.y, 1.0);
    gl_Position = v_now;
#else
    v_now = now[EYE] * (world * moved(first.x)), v_was = last[EYE] * (was * moved(first.y));
    v_through = 0.0, v_view = int(EYE);
    gl_Position = v_now;
#endif
}
