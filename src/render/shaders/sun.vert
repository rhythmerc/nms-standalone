#version 450
#extension GL_GOOGLE_include_directive : require
#define VERTEX
#include "galaxy.glsl"
// The galaxy's stars: a disk in a halo, with a corona that turns.
layout(location = 0) out vec2 v_uv;
layout(location = 1) flat out vec4 v_color;
layout(location = 2) flat out vec4 v_own;  // a number of its own, how fast it turns; how far it is born; the time
layout(location = 3) out float v_off;      // how much is taken off for its distance
void main() {
    const vec2 c = corner();
    const vec3 p = facing(c);
    const float away = far_off(p);
    gl_Position = view_projs[EYE] * vec4(p, 1.0);
    v_uv = c + 0.5;
    v_color = vec4(mix(a_color.rgb, vec3(0.873, 0.919, 1.0), (1.0 - smoothstep(0.88, 1.0, 1.0 - away)) * (1.0 - a_color.a)), a_color.a);
    v_own = vec4(own_number(vec2(127.1, 311.7)), 0.01 + 0.01 * own_number(vec2(269.5, 183.3)), a_how.w, drift.w);
    v_off = sin(clamp((away - 0.2) * 1.6, 0.0, 1.0) * 1.5707963);
}
