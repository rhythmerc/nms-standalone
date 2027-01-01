#version 450
#extension GL_GOOGLE_include_directive : require
#include "eyes.glsl"
// The sea round the eye, out to where it bends away: rings on the planet's ball, each wider than the one within by as much, without any buffer.
layout(set = 1, binding = 0) uniform Frame { mat4 view_projs[2]; vec4 eyes[2]; };
#define view_proj view_projs[EYE]
layout(set = 1, binding = 1) uniform Sea {
    vec4 under, aside, ahead; // the place of the sea right below (or above) the eyes, and its radius; two ways along it
    vec4 rings;               // the innermost ring, how many, how far the last is, how many corners each has
};
layout(location = 0) out vec3 v_world;
invariant gl_Position;
void main() {
    const int quad = gl_VertexIndex / 6, k = gl_VertexIndex % 6, around = int(rings.w);
    const int ring = quad / around + (k == 1 || k == 2 || k == 4 ? 1 : 0), side = quad % around + (k == 2 || k == 4 || k == 5 ? 1 : 0);
    const float d = ring == 0 ? 0.0 : rings.x * pow(rings.z / rings.x, float(ring - 1) / (rings.y - 1.0)), a = float(side % around) * 6.2831853 / rings.w;
    const float turn = d / under.w, half_ = sin(turn * 0.5); // (down by 2 r sin^2: r (1 - cos) would be lost in the rounding)
    const vec3 up_ = cross(ahead.xyz, aside.xyz);
    v_world = under.xyz + (aside.xyz * cos(a) + ahead.xyz * sin(a)) * (under.w * sin(turn)) - up_ * (2.0 * under.w * half_ * half_);
    gl_Position = view_proj * vec4(v_world, 1.0);
}
