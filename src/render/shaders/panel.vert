#version 450
#extension GL_GOOGLE_include_directive : require
#include "eyes.glsl"
// The game's display and menus: a picture on a mesh in the world (panels.h). SKINNED and without a picture: what stands before them, for its depth.
layout(location = 0) in vec4 a_place;
layout(location = 1) in vec4 a_uv;
#ifdef SKINNED
layout(location = 4) in uvec4 a_joints;
layout(location = 5) in vec4 a_weights;
layout(std430, set = 0, binding = 0) readonly buffer Bones { vec4 rows[]; };
#endif
layout(set = 1, binding = 0) uniform Views { mat4 view_proj[2]; };
layout(set = 1, binding = 1) uniform Object { mat4 world; uvec4 first; };
layout(location = 0) out vec2 v_uv;
void main() {
    vec4 place = vec4(a_place.xyz, 1.0);
#ifdef SKINNED
    mat3x4 bone = mat3x4(0.0);
    for (int i = 0; i < 4; i++) if (a_weights[i] > 0.001) { const uint r = first.x + a_joints[i] * 3; bone += mat3x4(rows[r], rows[r + 1], rows[r + 2]) * a_weights[i]; }
    place = vec4(place * bone, 1.0);
#endif
    v_uv = a_uv.xy;
    gl_Position = view_proj[EYE] * (world * place);
}
