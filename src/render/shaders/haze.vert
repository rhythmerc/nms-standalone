#version 450
#extension GL_GOOGLE_include_directive : require
#define VERTEX
#include "galaxy.glsl"
// The galaxy's haze: soft spots, more of them seen where a noise is high.
layout(location = 0) out vec2 v_uv;
layout(location = 1) flat out vec4 v_color;
layout(location = 2) out vec2 v_how; // how much of the spot there is; how much is taken off for its distance
float one(float n) { return fract(sin(n) * 43758.5453); }
float noise(vec3 p) {
    const vec3 i = floor(p), f = fract(p), s = f * f * (3.0 - 2.0 * f);
    const float n = i.x + 57.0 * i.y + 113.0 * i.z;
    const vec4 near = vec4(one(n), one(n + 1.0), one(n + 57.0), one(n + 58.0)), far = vec4(one(n + 113.0), one(n + 114.0), one(n + 170.0), one(n + 171.0)), all = mix(near, far, s.z);
    return mix(mix(all.x, all.y, s.x), mix(all.z, all.w, s.x), s.y);
}
void main() {
    const vec2 c = corner();
    const vec3 p = facing(c);
    const float away = far_off(p);
    gl_Position = view_projs[EYE] * vec4(p, 1.0);
    v_uv = c + 0.5;
    v_color = vec4(a_color.rgb, a_how.y);
    v_how = vec2(noise(drift.xyz + a_at.xyz * 0.1) * 0.5 + 0.5, 0.4 * away * away * away);
}
