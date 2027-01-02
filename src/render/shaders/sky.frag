#version 450
#extension GL_GOOGLE_include_directive : require
#include "eyes.glsl"
#include "light.glsl"
#include "heaven.glsl"
// OVER: only the clouds, before a planet that is drawn there.
layout(location = 0) in vec3 v_to;
void main() {
    const vec3 d = normalize(v_to);
#ifdef OVER
    const vec4 cloud = clouds_there(d);
    const float a = clamp(cloud.a, 0.0, 1.0);
    if (a < 0.002) discard;
    o_color = vec4(seen(sky_through_sea(wide(cloud.rgb) / a, d), eye.xyz + d * 1e5, 0.0) * a, a), o_bright *= a;
#else
    float through;
    const vec3 c = sky_through_sea(heaven(d, through), d);
    o_color = vec4(seen(c, eye.xyz + d * 1e5, 0.0), 0.0);
#endif
}
