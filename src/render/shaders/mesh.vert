#version 450
#extension GL_GOOGLE_include_directive : require
#include "eyes.glsl"
#if defined(MANY) && !defined(CAST)
#include "noise.glsl"
#endif
// LIT: grass, with what light falls on it worked out here and not in each pixel (mesh.frag, MEADOW): it has far fewer corners than pixels.
#ifdef LIT
#define AT_CORNERS
#include "light.glsl"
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
#ifdef LIT
layout(set = 1, binding = 0) uniform Frame { mat4 view_projs[2]; vec4 eyes_[2]; }; // (light.glsl has them, too)
#else
layout(set = 1, binding = 0) uniform Frame { mat4 view_projs[2]; vec4 eyes[2]; };
#define eye eyes[EYE]
#endif
#define view_proj view_projs[EYE]
#ifdef MANY
layout(set = 1, binding = 1) uniform Object { mat4 world; vec4 moved; uvec4 first; vec4 scales; vec4 made_of; }; // (scales: of the noise, for grass: first.x: where in `seen` this draw's begin; moved.w: which share of it is left out far off, first.w: beyond how many meters that begins, bits)
// plants and rocks: one of many, which of them by the list the engine's compute job wrote
struct One { vec4 x, y, z; float bend, far, size, level; vec4 at; vec4 low, high; float levels[4]; uint more[12]; }; // x.w, y.w: how it leans on the ground's slope
#ifdef LIT
layout(std430, set = 0, binding = 5) readonly buffer Which { One which[]; };
layout(std430, set = 0, binding = 6) readonly buffer Seen { uint seen[]; };
#else
layout(std430, set = 0, binding = 1) readonly buffer Which { One which[]; };
layout(std430, set = 0, binding = 2) readonly buffer Seen { uint seen[]; };
#endif
#endif
layout(location = 2) out vec4 v_uv;
#ifndef CAST
layout(location = 0) out vec3 v_world;
layout(location = 1) out vec3 v_normal;
layout(location = 4) out vec3 v_up;    // of grass, its stem's
layout(location = 3) out vec4 v_color; // for grass, a: which of the ground's two colors
#endif
#ifdef LIT // (made_of: rough, how much it mirrors, how far its normals count beside its stem, is it upright)
layout(location = 5) out vec4 v_round;  // what falls on it from all round; towards the sun
layout(location = 6) out vec4 v_gloss;  // what it mirrors; how much of the sun what is close leaves
layout(location = 7) out vec4 v_sun;    // the sun's light there; how much of what is round it is free
layout(location = 8) out vec3 v_behind; // what falls on its other side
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
#ifdef LIT // (light_of() in light.glsl, without its color)
    {
        const vec3 to = normalize(eye.xyz - at.xyz);
        const float free = length(v_up), away = distance(at.xyz, eye.xyz), rough = clamp(made_of.x, 0.05, 1.0), a2 = rough * rough * rough * rough;
        vec3 m = normalize(v_normal);
        if (dot(m, to) < 0.0) m = -m;
        if (made_of.w > 0.0) m = normalize(mix(v_up, m, mix(1.0, (1.0 - clamp((away - 24.0) / 32.0, 0.0, 1.0)) * made_of.z, 0.75)));
        const float nl = dot(m, sun.xyz), facing = max(nl, 0.0), high = dot(m, up.xyz) * 0.5 + 0.5, nv = clamp(dot(m, to), 1e-3, 1.0);
        const float edge = exp2(0.2321 + rough * (-4.1838 - 1.9598 * rough + 5.4559 * nv) + nv * (-5.3273 - 8.2179 * nv));
        const float whole = 1.0021 + rough * (-0.3349 + 0.1115 * rough + nv * (0.6244 - 1.2142 * rough)) + 0.0072 * nv;
        const float mirrors = 0.16 * made_of.y * made_of.y, sent_back = mirrors * (whole - edge) + edge, sides = mix(1.0, pow(1.0 - high, 4.0) + high * high, 0.625);
        vec3 sun_there, all_there;
        under_sea(at.xyz, sun_there, all_there);
        const float cone = 1.0 - clamp((angle(clamp(nl, 0.0, 1.0)) - angle(sqrt(1.0 - clamp(free * 1.1111, 0.0, 1.0)))) * 1.10184, 0.0, 1.0);
        const vec3 beyond = normalize(to + m * 0.25);
        v_sun = vec4(sun_color.rgb * sun_there * (sunlit(at.xyz, m) * under_clouds(at.xyz)), free);
        v_round = vec4(all_round(m, 0.5) * ((1.0 - sent_back) * sides) * all_there, nl);
        v_gloss = vec4(mirror(reflect(-to, m), rough) * (sent_back * sides * mix(1.0, free, smoothstep(0.05, 0.25, rough))) * all_there, cone);
        if (facing > 0.0) v_gloss.rgb += v_sun.rgb * cone * sent(m, to, sun.xyz, facing, nv, a2, vec3(0.0), vec3(mirrors));
        v_behind = all_round(-beyond, 0.5) * sides * all_there + v_sun.rgb * clamp(-dot(beyond, sun.xyz), 0.0, 1.0);
    }
#endif
    gl_Position = view_proj * at;
#ifndef LIT
    if (eye.w == 0.0) gl_Position.z = clamp(gl_Position.z, 0.0, 1.0); // (shadows: what stands before the square's depth casts, too)
#endif
}
