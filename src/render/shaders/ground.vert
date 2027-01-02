#version 450
#extension GL_GOOGLE_include_directive : require
#include "eyes.glsl"
#ifdef RATED // says itself how many pixels have one color: where a triangle has two tiles their edge would be in steps
#extension GL_EXT_fragment_shading_rate : require
#endif
// A piece of a planet's ground: no indices, no texture coordinates; each corner says which tiles it is of.
layout(location = 0) in vec4 a_place;
layout(location = 3) in vec3 a_at; // where the piece is, by instance (not from a storage buffer: 0.6 ms more on an Adreno 740)
#ifndef CAST // (its shadow)
layout(location = 1) in vec4 a_tile; // two tiles, how much of the second, and below 0 for water
layout(location = 2) in vec4 a_normal; // octahedral, in zw
#include "noise.glsl"
#endif
layout(set = 1, binding = 0) uniform Frame { mat4 view_projs[2]; vec4 eyes[2]; };
#define view_proj view_projs[EYE]
#define eye eyes[EYE]
layout(set = 1, binding = 1) uniform Object { vec4 middle; vec4 scales; }; // the planet's middle; of the noise that mixes the tiles
#ifndef CAST
layout(location = 0) out vec3 v_world;
layout(location = 1) out vec3 v_normal;
layout(location = 2) out vec3 v_tile; // two, the same at all of a triangle's corners, and how much of the second
layout(location = 3) out vec4 v_local;       // in the piece; how much of the second kind
layout(location = 5) out float v_one; // the tile of the ground's lower layer (ground.frag)
layout(location = 4) flat out vec3 v_origin; // the piece's, from the planet's middle: apart from v_local, as the sum is too coarse for textures
#endif
invariant gl_Position; // (drawn twice at times: depth first)
void main() {
    const vec3 at = a_at, place = a_place.xyz + at;
#ifndef CAST
    const vec2 e = a_normal.zw;
    vec3 n = vec3(e, 1.0 - abs(e.x) - abs(e.y));
    if (n.z < 0.0) n.xy = (1.0 - abs(e.yx)) * vec2(e.x < 0.0 ? -1.0 : 1.0, e.y < 0.0 ? -1.0 : 1.0);
    v_world = place, v_normal = n;
    v_tile = a_tile.xyz, v_one = a_tile.z > 0.5 ? a_tile.y : a_tile.x;
    v_origin = at - middle.xyz;
#ifdef RATED // (middle.w: 1 two side by side, 2 two by two)
    gl_PrimitiveShadingRateEXT = middle.w == 0.0 || round(a_tile.x) != round(a_tile.y) ? 0 : middle.w > 1.0 ? gl_ShadingRateFlag2HorizontalPixelsEXT | gl_ShadingRateFlag2VerticalPixelsEXT : gl_ShadingRateFlag2HorizontalPixelsEXT;
#endif
    v_local = vec4(a_place.xyz, second_kind(a_place.xyz + v_origin, scales));
#endif
    gl_Position = view_proj * vec4(place, 1.0);
    if (eye.w == 0.0) gl_Position.z = clamp(gl_Position.z, 0.0, 1.0); // (shadows: what stands before the square's depth casts, too)
}
