#version 450
#extension GL_GOOGLE_include_directive : require
#include "eyes.glsl"
// The edges of what a scan found in the ground: each a band that faces the eye, with a cap at each end. Eight corners for each, from the game's own buffer.
layout(set = 1, binding = 0) uniform Frame { mat4 view_projs[2]; vec4 eyes[2]; };
#define view_proj view_projs[EYE]
#define eye eyes[EYE]
layout(set = 1, binding = 1) uniform Grid { mat4 world; vec4 wide; }; // wide.x: half a band's width, of the buffer's
layout(location = 0) in vec4 a_here;  // the end it is at
layout(location = 1) in vec4 a_other; // the other one; w: the width
layout(location = 2) in vec4 a_color; // its size less one the color; its signs which corner
layout(location = 0) out vec2 v_uv;
layout(location = 1) out vec4 v_color;
layout(location = 2) out vec3 v_world;
layout(location = 3) out float v_far; // along the view
void main() {
    const int corner = (a_color.x < 0.0 ? 4 : 0) + (a_color.y < 0.0 ? 2 : 0) + (a_color.z < 0.0 ? 1 : 0);
    const bool cap = corner < 4, second = (corner & 2) != 0; // (second: at the far end, where `across` points the other way)
    const float side = ((corner & 1) == 0) != second ? 1.0 : -1.0;
    const vec3 here = (world * vec4(a_here.xyz, 1.0)).xyz, other = (world * vec4(a_other.xyz, 1.0)).xyz;
    vec3 along = here - other;
    along /= max(length(along), 1e-5);
    vec3 across = cross(along, eye.xyz - here);
    across /= max(length(across), 1e-5);
    const float half_width = wide.x * a_other.w;
    v_world = here + across * (side * half_width) + along * (cap ? half_width : 0.0);
    v_uv = vec2(!cap ? 0.5 : second ? 0.0 : 1.0, float(corner & 1));
    v_color = abs(a_color) - 1.0;
    gl_Position = view_proj * vec4(v_world, 1.0);
    v_far = gl_Position.w;
}
