#version 450
#extension GL_GOOGLE_include_directive : require
#include "eyes.glsl"
// The haze blurred: sixteen looks, each between four of its points.
layout(set = 2, binding = 0) uniform sampler2DArray haze;
layout(location = 0) out vec4 o_color;
void main() {
    const vec2 one = 1.0 / vec2(textureSize(haze, 0).xy);
    vec3 sum = vec3(0.0);
    for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) sum += textureLod(haze, vec3((gl_FragCoord.xy + vec2(x, y) * 2.0 - 3.0) * one, float(EYE)), 0.0).rgb;
    o_color = vec4(sum / 16.0, 0.0);
}
