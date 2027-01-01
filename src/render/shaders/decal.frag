#version 450
#extension GL_GOOGLE_include_directive : require
#include "eyes.glsl"
#define LAMPS
#include "light.glsl"
// Lettering, scorched ground: a picture thrown along a box's z on whatever solid stands in the box, whose color it takes the place of.
layout(set = 2, binding = 0) uniform sampler2DArray color_map;
#ifdef EYES
#define AT_PIXEL ivec3(gl_FragCoord.xy, gl_ViewIndex)
#else
#define AT_PIXEL ivec2(gl_FragCoord.xy)
#endif
layout(set = 2, binding = 1) uniform OF_EYES solid; // the depth of what is
layout(set = 2, binding = 11) uniform sampler2DArray masks;
layout(set = 3, binding = 1) uniform Decal {
    vec4 middle[2], right[2], top[2]; // from the eye to what its picture shows, a meter off: in the middle, and to its edges; w: the picture's place in the whole (x, y, then one over its half sizes)
    mat4 to_box;
    vec4 facing;  // the box's z; w: 1 if its triangles are seen the other way round
    vec4 how;     // rough, metal; what alpha is multiplied with; has masks
    uvec4 kinds;  // the lamps' that light it; those that may reach it; 1: its picture's alpha counts, 2: that turned round, 4: only where there is much of it
    vec4 depth;   // the picture's is x / distance - y
};
void main() {
    if (gl_FrontFacing != (facing.w > 0.5)) discard; // (once a pixel, and also from within)
    const vec2 p = (gl_FragCoord.xy - vec2(middle[0].w, middle[1].w)) * vec2(right[0].w, right[1].w) - 1.0;
    const float d = texelFetch(solid, AT_PIXEL, 0).r;
    if (d <= 0.0) discard;
    const vec3 at = eye.xyz + (middle[EYE].xyz + right[EYE].xyz * p.x - top[EYE].xyz * p.y) * (depth.x / (d + depth.y));
    const vec3 b = (to_box * vec4(at, 1.0)).xyz + 0.5;
    const vec3 ax = dFdx(at), ay = dFdy(at);
    const vec2 uv = vec2(b.x, 1.0 - b.y), dx = dFdx(uv), dy = dFdy(uv);
    if (b != clamp(b, 0.0, 1.0)) discard;
    const vec2 most = vec2(0.02); // (over an edge in what it lies on the next pixel's place says nothing)
    const vec4 t = textureGrad(color_map, vec3(uv, 0.0), clamp(dx, -most, most), clamp(dy, -most, most));
    float a = (kinds.z & 1u) != 0u ? t.a : 1.0;
    if ((kinds.z & 2u) != 0u) a = 1.0 - a;
    if ((kinds.z & 4u) != 0u) a = smoothstep(0.35, 0.8, a);
    a = clamp(a * how.z, 0.0, 1.0);
    if (a < 0.004) discard;
    const vec3 m = how.w > 0.0 ? textureGrad(masks, vec3(uv, 0.0), clamp(dx, -most, most), clamp(dy, -most, most)).xyz : vec3(1.0);
    // Which way what is there faces is known only from how the depth changes, and over an edge not at all.
    const vec3 to = eye.xyz - at, f = facing.xyz * (dot(facing.xyz, to) < 0.0 ? -1.0 : 1.0), c = cross(ax, ay);
    const float steep = (length(ax) + length(ay)) / max(length(to) * right[1].w, 1e-6);
    const vec3 n = normalize(mix(normalize(c * sign(dot(c, to)) + f * 1e-9), f, clamp(steep * 0.06, 0.25, 1.0)));
    a *= smoothstep(0.35, 0.6, abs(dot(c, f)) / max(length(c), 1e-12)); // (not on what stands up in it, as grass: the game leaves that out)
    if (a < 0.004) discard;
    layers = kinds.x, own_lamps = kinds.y;
    // (What it lies on keeps how it mirrors, in the game; here that is not known any more, and it is left out.)
    vec3 l = all_round(n, 0.0) * 0.85;
    const float facing_sun = max(dot(n, sun.xyz), 0.0);
    if (facing_sun > 0.0) l += sun_color.rgb * (facing_sun * sunlit(at, n) * under_clouds(at));
    l += of_lamps(n, at);
    o_color = vec4(seen(hazed(wide(t.rgb) * (1.0 - 0.5 * how.y * m.y) * l, at), at, 0.0) * a, a), o_bright *= a;
}
