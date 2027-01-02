#version 450
#extension GL_GOOGLE_include_directive : require
#include "eyes.glsl"
#include "light.glsl"
// The light of those edges, added to what is there, also where the ground hides them: it breathes, runs in rings, and flares up in spots that wander.
layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec4 v_color;
layout(location = 2) in vec3 v_world;
layout(location = 3) in float v_far;
layout(set = 2, binding = 0) uniform sampler2DArray color_map;
#ifdef EYES
#define AT_PIXEL ivec3(gl_FragCoord.xy, gl_ViewIndex)
#else
#define AT_PIXEL ivec2(gl_FragCoord.xy)
#endif
layout(set = 2, binding = 1) uniform OF_EYES solid;
layout(set = 3, binding = 1) uniform Grid {
    vec4 from;  // the scan: where; how fast it ends with the distance
    vec4 now;   // y: how far it is, z: how bright, w: the time
    vec4 spots; // x: how bright it is all over, y: from what noise on a spot is, z: how soon it fades behind the ground, w: how bright a spot is
    vec4 depth; // from the picture's to a distance; the game's near and far ends
};
vec3 in_hue(vec3 c, vec3 of) { // of's hue, with c's saturation and value
    const float most = max(c.r, max(c.g, c.b)), least = min(c.r, min(c.g, c.b)), high = max(of.r, max(of.g, of.b)), low_ = min(of.r, min(of.g, of.b));
    return high - low_ < 1e-5 ? c : mix(vec3(least), vec3(most), (of - low_) / (high - low_));
}
float chance(vec3 cell) { return fract(sin(dot(cell, vec3(12.9898, 78.233, 37.719))) * 43758.5453); }
float noise(vec3 at) {
    const vec3 cell = mod(floor(at), 64.0), f = fract(at), t = f * f * (3.0 - 2.0 * f);
    const vec2 o = vec2(0.0, 1.0);
    return mix(mix(mix(chance(cell), chance(cell + o.yxx), t.x), mix(chance(cell + o.xyx), chance(cell + o.yyx), t.x), t.y),
               mix(mix(chance(cell + o.xxy), chance(cell + o.yxy), t.x), mix(chance(cell + o.xyy), chance(cell + o.yyy), t.x), t.y), t.z);
}
void main() {
    const vec3 off = v_world - from.xyz;
    const float near_ = clamp((pow(max(now.y, 0.0), 3.0) - length(off) * from.w) * 10.0, 0.0, 1.0);
    if (near_ <= 0.0) discard;
    const float behind = depth.x / max(texelFetch(solid, AT_PIXEL, 0).r + depth.y, 1e-7);
    float seen = 1.0 - clamp(spots.z * ((behind - depth.z) / (depth.w - depth.z) - depth.z / v_far), 0.0, 1.0);
    seen *= seen * seen;
    const float beat = clamp(sin(now.w), 0.0, 1.0);
    const vec3 jumps = vec3(beat > 0.0, sin(now.w * 0.5 + 0.7854) > 0.0, sin(now.w * 0.25 + 0.3927) > 0.0) * 20.0;
    const float spot = step(spots.y, 0.5 * noise(off * 0.2 + jumps)), ring = pow(max(sin(now.w * 3.0 + dot(off, up.xyz) * 0.1), 0.0), 5.0);
    const vec4 t = texture(color_map, vec3(v_uv, 0.0));
    vec3 c = in_hue(t.rgb, v_color.rgb) + spot * pow(beat, 50.0) * spots.w * 0.5;
    c *= t.a * clamp(v_color.a, 0.0, 1.0) * near_ * (clamp(spot * beat + ring, 0.0, 1.0) * spots.w + spots.x) * now.z * seen;
    glows(c, 0.75), o_bright.rgb *= 0.12; // (many lie over one another, and what is added up glows, in the game: a little of each)
    o_color = vec4(laid_over(c, 0.0), 0.0), o_bright.a = 0.0;
    o_color.a = laid_depth(o_color.rgb, texelFetch(solid, AT_PIXEL, 0).r);
}
