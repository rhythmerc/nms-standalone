#version 450
#extension GL_GOOGLE_include_directive : require
#include "eyes.glsl"
#include "light.glsl"
#include "heaven.glsl"
layout(location = 0) in vec2 v_from;
layout(location = 1) in vec3 v_to;
layout(location = 2) flat in vec4 v_color;
layout(location = 3) flat in vec2 v_how;
void main() {
    const float r = length(v_from), ring = max(1.0 / (r * 6.0 + 1.0) - 0.25, 0.0) * 1.4285;
    const float around = mix(smoothstep(0.05, 0.04, r), 1.0, clamp(ring * ring * 0.874, 0.0, 1.0)) * v_color.a * 0.034;
    const float most = max(1.0, max(v_color.r, max(v_color.g, v_color.b)));
    const float a = clamp(mix(around, 1.0, smoothstep(v_how.x, v_how.x - 0.01, r)) * most * space.x * v_how.y, 0.0, 1.0);
    if (a < 0.002) discard;
    float through;
    const vec3 d = normalize(v_to), before = heaven(d, through), behind = sky_through_sea(before, d), c = max(sky_through_sea(before + v_color.rgb / most * (a * through), d) - behind, 0.0);
    glows(c, 0.0);
    o_bright.a = 0.0;
    o_color = vec4(max(shown(toned(behind + c)) - shown(toned(behind)), 0.0), 0.0); // (added)
}
