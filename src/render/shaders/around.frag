#version 450
#extension GL_GOOGLE_include_directive : require
#include "eyes.glsl"
#include "light.glsl"
layout(location = 0) in vec3 v_world;
layout(location = 1) in vec3 v_normal;
layout(location = 2) in vec3 v_color;
void main() {
    // (The picture bends what is straight: a large triangle, or one that goes round below, lies over what it is not before. It counts only about where its places are.)
    const vec3 d = normalize(v_world - eye.xyz);
    const vec2 at = vec2(dot(d, cross(up.xyz, forward.xyz)), -dot(d, forward.xyz)) / max(1.0 + dot(d, up.xyz), 1e-3) / 1.2;
    if (distance(at * 32.0 + 32.0, gl_FragCoord.xy) > 3.0) discard;
    o_color = vec4(light_of(v_color, normalize(v_normal), v_world, vec4(0.75, 0.0, 0.365, 0.0)), 1.0);
}
