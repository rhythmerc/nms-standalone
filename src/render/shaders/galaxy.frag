#version 450
#extension GL_GOOGLE_include_directive : require
#include "eyes.glsl"
// What is behind all of the galaxy: one color, and the haze, graded as the game does. (Its own picture is what a display shows, eight bits; so is this one, with ten.)
layout(set = 2, binding = 0) uniform sampler2DArray haze;
layout(set = 3, binding = 0) uniform How { vec4 ground, grade, edge, size; }; // the color, and how much haze; bright, vivid, contrast, gray; how fast it darkens to the sides, the least; one over the picture's size
layout(location = 0) out vec4 o_color;
void main() {
    const vec2 uv = gl_FragCoord.xy * size.xy, from = (uv - 0.5) * edge.x * 3.14159265;
    vec3 c = (ground.rgb + textureLod(haze, vec3(uv, float(EYE)), 0.0).rgb * ground.a) * grade.x;
    const float range = max(c.r, max(c.g, c.b)) - min(c.r, min(c.g, c.b));
    c = mix(vec3(dot(c, vec3(0.2125, 0.7154, 0.0721))), c, 1.0 + grade.y * (1.0 - sign(grade.y) * range));
    c = mix(vec3(0.5), c, grade.z);
    c = mix(c, vec3(dot(c, vec3(0.299, 0.587, 0.114))), grade.w);
    o_color = vec4(clamp(c * clamp(cos(from.x) * cos(from.y), edge.y, 1.0), 0.0, 1.0), 1.0);
}
