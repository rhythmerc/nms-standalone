#version 450
#extension GL_GOOGLE_include_directive : require
#include "eyes.glsl"
// How much is free above a place, from the last frame's depth: what grass and the ground under it have of occlusion (render/nook.h). One small pass.
#ifdef EYES
#define OF_EYES sampler2DArray
#define SEEN_AT(uv) vec3(uv, float(gl_ViewIndex))
#else
#define OF_EYES sampler2D
#define SEEN_AT(uv) (uv)
#endif
layout(location = 0) in vec2 v_at;
layout(set = 2, binding = 0) uniform OF_EYES depth_map; // reversed, without an end
layout(set = 2, binding = 1) uniform OF_EYES last;      // the picture before this one
struct Eye {
    vec4 view_;  // the projection's 0, 5, 8 and 9
    vec4 up;     // in the view's directions; w: the projection's 14
    mat4 back;   // from there to the picture before
};
layout(set = 3, binding = 0) uniform Block { vec4 part; vec4 how; vec4 with; Eye eyes[2]; }; // part: of the depth picture, where the view begins and its size; how: meters round, how strong, a number of the frame's, of the last picture; with: a pixel's size, the projection's 10
layout(location = 0) out vec2 o_free; // how much is free; how far off, 0: nothing is there
#define e eyes[EYE]
float far_of(vec2 uv) {
    const float d = textureLod(depth_map, SEEN_AT(part.xy + clamp(uv, 0.0, 1.0) * part.zw), 0.0).r;
    return d <= 0.0 ? 1e6 : e.up.w / (d + with.z);
}
vec3 place(vec2 uv, float far) { return vec3((vec2(uv.x, 1.0 - uv.y) * 2.0 - 1.0 + e.view_.zw) / e.view_.xy * far, -far); }
void main() {
    const vec2 uv = v_at * 0.5 + 0.5;
    const float far = far_of(uv);
    if (far > 200.0) { o_free = vec2(1.0, far < 1e5 ? far : 0.0); return; }
    const vec3 p = place(uv, far);
    const float turn = fract(52.9829189 * fract(dot(gl_FragCoord.xy + how.z * 5.588238, vec2(0.06711056, 0.00583715)))) * 6.2831853;
    const float reach = clamp(how.x * e.view_.y * 0.5 / far, 1.5 * with.y, 0.2);
    float sum = 0.0;
    for (int i = 0; i < 8; i++) {
        const float a = turn + float(i) * 2.3999632, r = sqrt((float(i) + 0.5) / 8.0) * reach;
        const vec2 q = uv + vec2(cos(a) * with.x / with.y, sin(a)) * r;
        const vec3 d = place(q, far_of(q)) - p;
        const float l = dot(d, d);
        sum += max(dot(d, e.up.xyz) / sqrt(l + 1e-4) - 0.1, 0.0) * max(1.0 - l / (how.x * how.x), 0.0);
    }
    float free = clamp(1.0 - sum * 0.5 * how.y, 0.0, 1.0);
    const vec4 was = e.back * vec4(p, 1.0);
    const vec2 there = vec2(was.x, -was.y) / max(was.w, 1e-3) * 0.5 + 0.5;
    if (how.w > 0.0 && was.w > 0.0 && there == clamp(there, 0.0, 1.0)) {
        const vec2 l = textureLod(last, SEEN_AT(there), 0.0).rg;
        if (abs(l.g - was.w) < 0.1 * was.w) free = mix(free, l.r, how.w);
    }
    o_free = vec2(free, far);
}
