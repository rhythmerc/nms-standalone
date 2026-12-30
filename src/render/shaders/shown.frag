#version 450
#extension GL_GOOGLE_include_directive : require
#include "eyes.glsl"
// A picture as a display shows it into an eye's, with a little noise so that eight bits show no steps.
layout(set = 2, binding = 0) uniform sampler2DArray picture;
layout(set = 3, binding = 0) uniform How { vec4 how; }; // 1: into an sRGB target
layout(location = 0) out vec4 o_color;
void main() {
    vec3 c = texelFetch(picture, ivec3(gl_FragCoord.xy, EYE), 0).rgb;
    c = max(c + (fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) - 0.5) / 255.0, 0.0);
    if (how.x > 0.5) c = mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), greaterThan(c, vec3(0.04045)));
    o_color = vec4(c, 1.0);
}
