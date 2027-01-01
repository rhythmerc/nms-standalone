#version 450
#extension GL_GOOGLE_include_directive : require
#include "eyes.glsl"
// What is round a planet: a flat ring, of 96 pieces.
layout(set = 1, binding = 0) uniform Frame { mat4 view_projs[2]; vec4 eyes[2]; };
#define view_proj view_projs[EYE]
layout(set = 1, binding = 1) uniform Place { vec4 at, up, size; }; // size: from, to
layout(location = 0) out vec3 v_from; // its planet's middle
void main() {
    const vec3 side = normalize(cross(abs(up.y) < 0.8 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0), up.xyz)), ahead = cross(up.xyz, side);
    const int k = gl_VertexIndex % 6;
    const float a = float(gl_VertexIndex / 6 + int(k == 1 || k == 4 || k == 5)) * (6.2831853 / 96.0);
    v_from = (side * cos(a) + ahead * sin(a)) * (k == 2 || k == 3 || k == 5 ? size.y * 1.0006 : size.x * 0.999);
    gl_Position = view_proj * vec4(at.xyz + v_from, 1.0);
}
