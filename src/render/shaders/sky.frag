#version 450
#extension GL_GOOGLE_include_directive : require
#include "eyes.glsl"
#include "light.glsl"
#include "heaven.glsl"
layout(location = 0) in vec3 v_to;
void main() {
    const vec3 d = normalize(v_to);
    float through;
    const vec3 c = heaven(d, through);
    o_color = vec4(seen(c, eye.xyz + d * 1e5, 0.0), 0.0);
}
