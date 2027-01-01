#version 450
#extension GL_GOOGLE_include_directive : require
#include "eyes.glsl"
// The box a decal is thrown from (decal.frag).
layout(location = 0) in vec4 a_place;
layout(set = 1, binding = 0) uniform Frame { mat4 view_projs[2]; vec4 eyes[2]; };
layout(set = 1, binding = 1) uniform Box { mat4 world; };
void main() {
    gl_Position = view_projs[EYE] * (world * vec4(a_place.xyz, 1.0));
}
