#version 450
#extension GL_GOOGLE_include_directive : require
#include "eyes.glsl"
#include "light.glsl"
// A beam's light, added to what is behind it: its picture in the beam's own hue, and lightning that runs along it.
layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec2 v_along;
layout(location = 2) in vec3 v_world;
layout(set = 2, binding = 0) uniform sampler2DArray color_map;
#ifdef EYES
#define AT_PIXEL ivec3(gl_FragCoord.xy, gl_ViewIndex)
#else
#define AT_PIXEL ivec2(gl_FragCoord.xy)
#endif
layout(set = 2, binding = 1) uniform OF_EYES solid; // the depth of what is
layout(set = 2, binding = 11) uniform sampler2DArray lightning;
layout(set = 2, binding = 12) uniform sampler2DArray noise;
layout(set = 3, binding = 1) uniform Line {
    vec4 color;
    vec4 bolt;  // how bright the lightning is, how far it goes, how fast it runs, how often it repeats a meter
    vec4 shake; // how far the noise moves it, how fast that changes, how thin it is; does it fade in from what it meets
    vec4 depth; // from the picture's to a distance
};
vec3 in_hue(vec3 c, vec3 of) { // of's hue, with c's saturation and value
    const float most = max(c.r, max(c.g, c.b)), least = min(c.r, min(c.g, c.b)), high = max(of.r, max(of.g, of.b)), low_ = min(of.r, min(of.g, of.b));
    return high - low_ < 1e-5 ? c : mix(vec3(least), vec3(most), (of - low_) / (high - low_));
}
void main() {
    const float behind = depth.x / max(texelFetch(solid, AT_PIXEL, 0).r + depth.y, 1e-7) - v_along.y;
    if (behind <= 0.0) discard;
    const vec4 t = texture(color_map, vec3(v_uv, 0.0));
    vec3 c = in_hue(t.rgb, color.rgb);
    if (bolt.x > 0.0 && v_along.x > 0.0) {
        const vec2 at = vec2(v_along.x * bolt.w, v_uv.y);
        const vec2 moved = at + (textureLod(noise, vec3(at * 0.7 + vec2(0.0, eye.w * shake.y), 0.0), 0.0).xy - 0.5) * shake.x;
        const float across = (clamp((moved.y - 0.5) * shake.z + 0.5, 0.0, 1.0) - 0.5) / clamp(v_along.x * 5.0, 1e-3, 1.0), left = max(1.0 - v_along.x / bolt.y, 0.0);
        if (abs(across) <= 0.5) c += textureLod(lightning, vec3(moved.x - eye.w * bolt.z, across + 0.5, 0.0), 0.0).rgb * (bolt.x * left * left);
    }
    c *= clamp(t.a * color.a, 0.0, 1.0) * (shake.w > 0.0 ? clamp(behind * 0.5, 0.0, 1.0) : 1.0);
    glows(c, 0.0);
    o_color = vec4(laid_over(c, clamp(tables.z * (behind + v_along.y), 0.0, 1.0)), 0.0), o_bright.a = 0.0;
    o_color.a = laid_depth(o_color.rgb, texelFetch(solid, AT_PIXEL, 0).r);
}
