#version 450
#extension GL_GOOGLE_include_directive : require
#include "eyes.glsl"
#include "light.glsl"
// What is shown but not there yet, like a ship that is about to be called: its color, brighter where it turns away, with lines down the view and waves that run up it.
layout(location = 0) in vec3 v_world;
layout(location = 1) in vec3 v_normal;
layout(location = 2) in vec4 v_uv;
layout(set = 2, binding = 0) uniform sampler2DArray color_map;
layout(set = 3, binding = 1) uniform Ghost {
    vec4 tint;    // its material's own; w: whether it has a picture
    vec4 numbers; // how bright its color is (below 0: it stands still), how close the lines are, how narrow its rim is (below 0: the middle is clearer), bits: 0 to 3 when its waves begin, 6 it has them, 7 they go by y and not by the height, 8 to 15 how much the rim glows
    vec4 color;   // and how much of it there is
    vec4 own;     // x: all of it is in its color, the rim too
    vec4 size;    // the picture's, and one over it
};
float wave(float at, float narrow) { const float s = sin(at); return s > 0.0 && cos(at) < 0.0 ? pow(s, narrow) : 0.0; } // (it ends at once where it is highest)
void main() {
    const vec3 n = normalize(gl_FrontFacing ? v_normal : -v_normal);
    const int bits = int(numbers.w);
    const float time = numbers.x < 0.0 ? 0.0 : eye.w, rim = 1.0 - clamp(dot(normalize(eye.xyz - v_world), n), 0.0, 1.0);
    const float edge = pow(max(rim, 1e-4), abs(numbers.z) * (1.0 + 0.5 * sin(time * 2.0)));
    const vec3 bright = mix(own.x != 0.0 ? color.rgb : vec3(1.0), color.rgb, smoothstep(0.25, 1.0, 1.0 - edge));
    vec3 c = mix(color.rgb * abs(numbers.x), bright, edge);
    const float line = gl_FragCoord.y * size.w * abs(numbers.y) * 1500.0, finer = fwidth(line); // (none where they are finer than what is drawn: they would only flicker)
    c = mix(c, bright, clamp(sin(line + time * 5.0) * 0.5, 0.0, 1.0) * pow(max(rim, 1e-4), 0.45) * (1.0 - smoothstep(1.0, 2.5, finer)));
    if ((bits & 64) != 0) {
        const float high = (bits & 128) != 0 ? v_world.y : distance(v_world, planet.xyz) - planet.w, from = float(bits & 15) / 15.0;
        const vec3 crest = own.x != 0.0 ? color.rgb : vec3(0.8, 0.8, 1.0);
        const float slow = high * 0.2 + time * 2.0 + from, quick = high * 0.6 + time * 8.0 + from;
        c += (bright * wave(slow, 2.0) + crest * wave(slow, 50.0)) * (0.8 * clamp(sin(time) * 0.5 + 0.5, 0.3, 1.0)) + (bright * wave(quick, 3.0) + crest * wave(quick, 20.0)) * 0.1;
    }
    float a = clamp(color.w * max(max(c.r, max(c.g, c.b)), 0.4), 0.0, 1.0);
    const vec3 under = wide(linear(tint.rgb) * (tint.w > 0.0 ? texture(color_map, vec3(v_uv.xy, 0.0)).rgb : vec3(1.0))); // (the rest counts as wide as it is)
    c = mix(under, clamp(c * (0.95 + 0.05 * sin(time * 110.0)) + edge * float(bits >> 8 & 255) / 255.0 * 7.0, 0.0, 1.0), a * 0.9);
    if (numbers.z < 0.0) a = max(min(a, numbers.y < 0.0 ? smoothstep(0.05 + 0.3 * (0.5 + 0.5 * sin(time * 3.0)), 0.7, rim) : rim), 0.05);
    o_color = vec4(seen(c, v_world, 0.0) * a, a), o_bright = vec4(0.0, 0.0, 0.0, a); // (it does not glow)
}
