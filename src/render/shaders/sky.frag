#version 450
#extension GL_GOOGLE_include_directive : require
#include "light.glsl"
layout(location = 0) in vec3 v_to;
layout(set = 3, binding = 1) uniform Space { vec4 to_sun; vec4 space[2]; }; // scene/sky.h, Sky::space
layout(location = 0) out vec4 o_color;
void main() {
    const vec3 d = normalize(v_to);
    const vec4 air = sky(d);
    const vec3 behind = mix(space[0].rgb, space[1].rgb, pow(max(dot(d, to_sun.xyz), 0.0), max(space[1].w, 1e-3)));
    o_color = vec4(shown(air.rgb + wide(behind) * 0.9 * (1.0 - clamp(air.a, 0.0, 1.0))), 0.0);
}
