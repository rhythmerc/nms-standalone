#version 450
#extension GL_GOOGLE_include_directive : require
#include "eyes.glsl"
// The whole picture, as far away as can be.
layout(set = 1, binding = 0) uniform Frame { mat4 view_projs[2]; vec4 eyes[2]; };
#define view_proj view_projs[EYE]
#define eye eyes[EYE]
layout(set = 1, binding = 1) uniform Corners { vec4 middle[2], right[2], top[2]; }; // directions through the picture's middle, and from there to its sides
layout(location = 0) out vec3 v_to;
void main() {
    const vec2 at = vec2(gl_VertexIndex == 1 ? 3.0 : -1.0, gl_VertexIndex == 2 ? 3.0 : -1.0);
    v_to = middle[EYE].xyz + right[EYE].xyz * at.x + top[EYE].xyz * at.y;
    gl_Position = vec4(at, 0.0, 1.0);
}
