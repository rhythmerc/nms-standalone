#version 450
#extension GL_GOOGLE_include_directive : require
#include "eyes.glsl"
#include "light.glsl"
layout(location = 0) in vec3 v_from;
layout(set = 3, binding = 1) uniform Ring { vec4 at, axis, to_sun, size, how, colors[2], space; }; // scene/sky.h; at.w: the planet's radius; space: its color there, w: its share from afar
void main() {
    const float r = length(v_from), middle = 0.5 * (size.x + size.y), edge = 1.0 - abs(r - middle) / (0.5 * (size.y - size.x));
    if (edge <= 0.0) discard;
    const float x = r * 1e-6 + how.w + 100.0, finer = max(fwidth(r), 1e-3) * 1e-6;
    const float a = x * how.x, b = x * how.y + 20.0, e = x * colors[0].w;
    const float one = 0.5 + 0.5 * sin(11.0 * a + cos(13.0 * a) + sin(31.0 * a)), two = 0.5 + 0.5 * sin(17.0 * b + cos(7.0 * b) + sin(43.0 * b));
    const float grooves = 0.5 + 0.5 * sin(19.0 * e + cos(17.0 * e)) * sin(37.0 * e + sin(23.0 * e)) * (1.0 - smoothstep(0.5, 2.0, finer * colors[0].w * 40.0)); // (narrower than a pixel they are not seen)
    const vec3 to = eye.xyz - at.xyz - v_from;
    const float away = length(to), slanted = clamp(1.0 - (abs(dot(axis.xyz, to / away)) - 0.3) * 1.428571, 0.0, 1.0) * clamp(away * 2e-4 - 1.0, 0.0, 1.0);
    const float fine = mix(grooves, grooves * 0.25 + 0.25, max(slanted, clamp(away / 3e5 - 0.6667, 0.0, 1.0)));
    const float dense = (0.5 * smoothstep(0.1, 0.2, one) + 0.6 * smoothstep(0.1, 0.3, two)) * (fine + how.z);
    const float along = dot(v_from, to_sun.xyz), open_ = dot(v_from, v_from) - at.w * at.w;
    const float sunlit_ = along * along < open_ || along > 0.0 ? 1.0 : 0.05; // (the planet's shadow)
    const float part = edge * mix(0.75, dense, clamp(away * 1e-5 - 0.5, 0.0, 1.0)), air = sky(-to / away).a;
    const float o = min(part * 10.0, 0.9) * (1.0 - air);
    if (o < 0.002) discard;
    const vec3 c = mix(clamp((colors[0].rgb * one + colors[1].rgb * two) * (fine + 0.5), 0.0, 1.0) * sunlit_, space.rgb, space.w * clamp(away * 5e-6, 0.0, 1.0));
    o_color = vec4(seen(wide(c), eye.xyz - to / away * 1e5, 0.0) * o, o), o_bright *= o;
}
