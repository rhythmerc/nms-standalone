#version 450
#extension GL_GOOGLE_include_directive : require
#define VERTEX
#include "galaxy.glsl"
// The galaxy's dark clouds: squares that lie each its own way, gone where they are seen from the side.
layout(location = 0) out vec2 v_uv;
layout(location = 1) flat out vec4 v_how; // how bright, how strong, where in its picture it begins, which channel
layout(location = 2) out float v_there;
void main() {
    const vec2 c = corner();
    const vec3 across = cross(a_color.xyz, vec3(0.0, 1.0, 0.0)), up = cross(a_color.xyz, across), p = a_at.xyz + (across * c.x + up * c.y) * a_how.x, to_eye = eyes[EYE].xyz - p;
    const float away = far_off(p);
    gl_Position = view_projs[EYE] * vec4(p, 1.0);
    v_uv = c + 0.5;
    v_how = vec4(a_at.w, a_how.y, a_color.w, a_how.z < 0.33 ? 0.0 : a_how.z < 0.66 ? 1.0 : 2.0);
    v_there = min(clamp(dot(normalize(to_eye), backs[EYE].xyz), 0.0, 1.0), smoothstep(0.5, 1.0, abs(dot(a_color.xyz, backs[EYE].xyz)))) * (1.0 - smoothstep(0.1, 0.75, away)) * smoothstep(0.01, 0.05, away);
}
