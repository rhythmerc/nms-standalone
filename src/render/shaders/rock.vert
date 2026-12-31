#version 450
#extension GL_GOOGLE_include_directive : require
#include "eyes.glsl"
// An asteroid: corners as those of a piece of a planet's ground (ground.vert), but each is turned and has a size.
layout(location = 0) in vec4 a_place;
layout(location = 2) in vec4 a_normal; // octahedral, in zw
layout(location = 3) in vec3 a_x; // its axes and where it is, by instance
layout(location = 4) in vec3 a_y;
layout(location = 5) in vec3 a_z;
layout(location = 6) in vec3 a_at;
layout(set = 1, binding = 0) uniform Frame { mat4 view_projs[2]; vec4 eyes[2]; };
layout(location = 0) out vec3 v_world;
layout(location = 1) out vec3 v_normal; // in the rock's own axes, as its picture is laid on by them
layout(location = 2) out vec3 v_local;
layout(location = 3) flat out mat3 v_turned;
void main() {
    const vec2 e = a_normal.zw;
    vec3 n = vec3(e, 1.0 - abs(e.x) - abs(e.y));
    if (n.z < 0.0) n.xy = (1.0 - abs(e.yx)) * vec2(e.x < 0.0 ? -1.0 : 1.0, e.y < 0.0 ? -1.0 : 1.0);
    const mat3 turned = mat3(a_x, a_y, a_z);
    v_world = turned * a_place.xyz + a_at, v_normal = n, v_local = a_place.xyz, v_turned = turned;
    gl_Position = view_projs[EYE] * vec4(v_world, 1.0);
}
