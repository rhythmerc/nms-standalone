#version 450
#extension GL_GOOGLE_include_directive : require
#include "eyes.glsl"
// A beam: a band from one end to the other that faces the eye, with a cap at each end.
layout(set = 1, binding = 0) uniform Frame { mat4 view_projs[2]; vec4 eyes[2]; };
#define view_proj view_projs[EYE]
#define eye eyes[EYE]
layout(set = 1, binding = 1) uniform Line { vec4 from, to; }; // w: half its width; its length
layout(location = 0) out vec2 v_uv;
layout(location = 1) out vec2 v_along; // from its beginning, meters; its distance along the view
layout(location = 2) out vec3 v_world;
void main() {
    const int corners[6] = int[](0, 1, 2, 2, 1, 3);
    const int c = corners[gl_VertexIndex % 6], ring = gl_VertexIndex / 6 + (c >> 1); // rings: the first cap's end, both ends, the last cap's end
    const float side = (c & 1) == 0 ? 1.0 : -1.0;
    const bool last = ring >= 2;
    const vec3 along = normalize(to.xyz - from.xyz + vec3(1e-6, 0.0, 0.0)), end = last ? to.xyz : from.xyz;
    vec3 across = cross(along, eye.xyz - end);
    across /= max(length(across), 1e-5);
    v_world = end + across * (side * from.w) + along * (ring == 0 ? -from.w : ring == 3 ? from.w : 0.0);
    v_uv = vec2(ring == 0 ? 1.0 : ring == 3 ? 0.0 : 0.5, side * 0.5 + 0.5);
    gl_Position = view_proj * vec4(v_world, 1.0);
    v_along = vec2(last ? to.w : 0.0, gl_Position.w);
}
