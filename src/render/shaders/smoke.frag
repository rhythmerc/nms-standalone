#version 450
#extension GL_GOOGLE_include_directive : require
#include "eyes.glsl"
// What was drawn at half the size (particles.frag, HALF) laid over the scene: between its four nearest points, those of them that stand before
// something as far off as what is here. So its edges on what is solid are as fine as the scene's.
layout(set = 2, binding = 0) uniform sampler2DArray smoke;
layout(set = 2, binding = 1) uniform sampler2DArray solid; // the scene's depth: one over the distance, but for a factor and what `depth` has
layout(set = 3, binding = 1) uniform How { vec4 depth; ivec4 last; }; // (binding 0 is the scene's light) depth.x: taken off it; last: the last point there is
layout(location = 0) out vec4 o_color;
layout(location = 1) out vec4 o_bright;
void main() {
    const vec2 at = gl_FragCoord.xy * 0.5 - 0.5, part = fract(at);
    const ivec2 first = ivec2(floor(at));
    vec4 of[4];
    float any_ = 0.0;
    for (int k = 0; k < 4; k++) of[k] = texelFetch(smoke, ivec3(clamp(first + ivec2(k & 1, k >> 1), ivec2(0), last.xy), EYE), 0), any_ += of[k].a;
    if (any_ <= 0.0) discard;
    const float here = texelFetch(solid, ivec3(gl_FragCoord.xy, EYE), 0).r + depth.x;
    vec4 sum = vec4(0.0);
    float all_ = 0.0;
    for (int k = 0; k < 4; k++) {
        const ivec2 c = ivec2(k & 1, k >> 1);
        const float there = texelFetch(solid, ivec3(clamp(first + c, ivec2(0), last.xy) * 2, EYE), 0).r + depth.x;
        const vec2 near = mix(1.0 - part, part, vec2(c));
        const float w = near.x * near.y / (0.02 + abs(there - here) / max(max(there, here), 1e-7)) + 1e-5;
        sum += of[k] * w, all_ += w;
    }
    o_color = sum / all_, o_bright = vec4(0.0, 0.0, 0.0, o_color.a);
}
