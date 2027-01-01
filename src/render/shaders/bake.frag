#version 450
#extension GL_GOOGLE_include_directive : require
#include "eyes.glsl"
#include "light.glsl"
// The color tables and the film in one, for LEAN: a slice of it. From kDark to kBright of the logarithm (light.glsl).
layout(location = 0) in vec2 v_at;
layout(set = 3, binding = 1) uniform Slice { vec4 slice; }; // x: which, from 0 to 1; y: table_share()
void main() {
    const vec3 at = vec3((gl_FragCoord.xy - 0.5) / 47.0, slice.x);
    o_color = vec4(developed(at * (kBright - kDark) + kDark, slice.y), 1.0), o_bright = vec4(0.0), o_surface = 0.0;
}
