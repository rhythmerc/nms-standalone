#version 450
#extension GL_GOOGLE_include_directive : require
#include "eyes.glsl"
// What an eye sees of a ball: a disc of 32 corners where it ends, as far off as that is.
layout(set = 1, binding = 0) uniform Frame { mat4 view_projs[2]; vec4 eyes[2]; };
#define view_proj view_projs[EYE]
#define eye eyes[EYE]
layout(set = 1, binding = 1) uniform Ball { vec4 at; vec4 how; }; // w: its radius; how: wider by, for its air; 1: behind all else; a pixel's size
layout(location = 0) out vec3 v_to;
void main() {
    const vec3 to = at.xyz - eye.xyz;
    const float d = length(to), r = at.w * how.x, k = r * r / (d * d);
    const vec3 ahead = to / d, side = normalize(cross(abs(ahead.y) < 0.8 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0), ahead)), over = cross(ahead, side);
    const int corner = gl_VertexIndex % 3;
    const float a = (float(gl_VertexIndex / 3) + float(corner == 2)) * (6.2831853 / 32.0), wide = corner == 0 || k >= 1.0 ? 0.0 : r * sqrt(1.0 - k) * 1.0049 + d * how.z; // (outside the circle: 1 / cos(a / 2))
    v_to = to * (1.0 - min(k, 0.9999)) + (side * cos(a) + over * sin(a)) * wide;
    gl_Position = view_proj * vec4(eye.xyz + v_to, 1.0);
    if (how.y > 0.0) gl_Position.z = 0.0;
}
