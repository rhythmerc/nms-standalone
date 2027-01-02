#version 450
#extension GL_GOOGLE_include_directive : require
#include "eyes.glsl"
#if defined(MANY) && !defined(CAST)
#include "noise.glsl"
#endif
// A mesh of the game's: its place and texture coordinates in one buffer, its packed normal in another.
layout(location = 0) in vec4 a_place;
layout(location = 1) in vec4 a_uv;
#ifndef CAST // (only its place and its holes: shadows, and depth first)
layout(location = 2) in uint a_frame; // the normal, octahedral, ten bits each; the tangent's angle above them
layout(location = 3) in vec4 a_color;
#endif
#ifdef SKINNED
layout(location = 4) in uvec4 a_joints;
layout(location = 5) in vec4 a_weights;
#endif
#ifdef SKINNED
layout(std430, set = 0, binding = 0) readonly buffer Rows { vec4 rows[]; }; // bones', three each
#endif
#ifndef MANY // of a copy, by instance: its matrix by columns; x.w: where its own bones begin
layout(location = 6) in vec4 a_x;
layout(location = 7) in vec3 a_y;
layout(location = 8) in vec3 a_z;
layout(location = 9) in vec3 a_at;
#endif
layout(set = 1, binding = 0) uniform Frame { mat4 view_projs[2]; vec4 eyes[2]; };
#define view_proj view_projs[EYE]
#define eye eyes[EYE]
#ifdef MANY
layout(set = 1, binding = 1) uniform Object { mat4 world; vec4 moved; uvec4 first; vec4 scales; }; // (scales: of the noise, for grass: first.x: where in `seen` this draw's begin; moved.w: which share of it is left out far off, first.w: beyond how many meters that begins, bits)
// plants and rocks: one of many, which of them by the list the engine's compute job wrote
struct One { vec4 x, y, z; float bend, far, size, level; vec4 at; vec4 low, high; float levels[4]; uint more[12]; }; // x.w, y.w: how it leans on the ground's slope
layout(std430, set = 0, binding = 1) readonly buffer Which { One which[]; };
layout(std430, set = 0, binding = 2) readonly buffer Seen { uint seen[]; };
#endif
layout(location = 2) out vec4 v_uv;
#ifndef CAST
layout(location = 0) out vec3 v_world;
layout(location = 1) out vec3 v_normal;
layout(location = 4) out vec3 v_up;    // of grass, its stem's
layout(location = 3) out vec4 v_color; // for grass, a: which of the ground's two colors
#endif
invariant gl_Position; // (drawn twice at times: depth first)
void main() {
#ifndef CAST
    const vec2 e = vec2(int(a_frame & 1023u) - 512, int(a_frame >> 10 & 1023u) - 512) / 511.0;
    vec3 n = vec3(e, 1.0 - abs(e.x) - abs(e.y));
    if (n.z < 0.0) n.xy = (1.0 - abs(e.yx)) * vec2(e.x >= 0.0 ? 1.0 : -1.0, e.y >= 0.0 ? 1.0 : -1.0);
#endif
#ifdef MANY
    const uint k = seen[first.x + gl_InstanceIndex] >> 12;
    const vec3 x = which[k].x.xyz, z = which[k].z.xyz;
    const mat4 place = mat4(vec4(x, 0.0), vec4(which[k].y.xyz + x * which[k].x.w + z * which[k].y.w, 0.0), vec4(z, 0.0), vec4(which[k].at.xyz + moved.xyz, 1.0)) * world;
#else
    const mat4 place = mat4(vec4(a_x.xyz, 0.0), vec4(a_y, 0.0), vec4(a_z, 0.0), vec4(a_at, 1.0));
#endif
#ifndef CAST
    v_color = a_color, v_up = vec3(0.0, 1.0, 0.0);
#endif
#if defined(MANY) && !defined(CAST)
    v_up = normalize(which[k].y.xyz + x * which[k].x.w + z * which[k].y.w);
    if (scales.x > 0.0) v_color.a = smoothstep(0.0, 0.24, second_kind(which[k].at.xyz, scales) - 0.38);
#endif
    vec3 here = a_place.xyz;
#ifdef MANY
    if (moved.w > 0.0) { // by a number of each one's own, from how it is turned; those next to go are smaller
        const float from = uintBitsToFloat(first.w), gone = moved.w * smoothstep(from, from * 3.0, distance(which[k].at.xyz + moved.xyz, eyes[0].xyz));
        const float stays = clamp((fract(dot(normalize(x), vec3(127.1, 311.7, 74.7)) * 43.7585) - gone * 1.15) / 0.15 + 1.0, 0.0, 1.0);
        if (stays <= 0.0) { gl_Position = vec4(0.0, 0.0, -1.0, 1.0); return; }
        here *= stays;
    }
#endif
#ifdef SKINNED
    const uint bones = floatBitsToUint(a_x.w);
    mat3x4 bone = mat3x4(0.0);
    for (int i = 0; i < 4; i++) if (a_weights[i] > 0.001) { const uint r = bones + a_joints[i] * 3; bone += mat3x4(rows[r], rows[r + 1], rows[r + 2]) * a_weights[i]; }
    here = vec4(here, 1.0) * bone, n = vec4(n, 0.0) * bone;
#endif
    const vec4 at = place * vec4(here, 1.0);
#if defined(MANY) && !defined(CAST)
    if (scales.x > 0.0) v_up *= mix(0.38, 1.0, clamp(dot(at.xyz - which[k].at.xyz - moved.xyz, v_up) / 0.45, 0.0, 1.0)); // (between the blades it is darker: what LEAN has of occlusion)
#endif
    v_uv = a_uv;
#ifndef CAST
    v_world = at.xyz;
    v_normal = mat3(place) * n; // (even scales only)
#endif
    gl_Position = view_proj * at;
    if (eye.w == 0.0) gl_Position.z = clamp(gl_Position.z, 0.0, 1.0); // (shadows: what stands before the square's depth casts, too)
}
