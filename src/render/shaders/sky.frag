#version 450
#extension GL_GOOGLE_include_directive : require
#include "light.glsl"
layout(location = 0) in vec3 v_to;
layout(set = 3, binding = 1) uniform Space { vec4 to_sun; vec4 space[2]; vec4 cloud_axis[3]; }; // the clouds' frame; [0].w: how far from straight up their map goes, 0: none. // scene/sky.h, Sky::space
layout(set = 2, binding = 0) uniform sampler2D clouds; // clouds.frag
layout(location = 0) out vec4 o_color;
void main() {
    const vec3 d = normalize(v_to);
    const vec4 air = sky(d);
    const vec3 behind = mix(space[0].rgb, space[1].rgb, pow(max(dot(d, to_sun.xyz), 0.0), max(space[1].w, 1e-3)));
    vec3 c = air.rgb + wide(behind) * 0.9 * (1.0 - clamp(air.a, 0.0, 1.0));
    if (cloud_axis[0].w > 0.0) {
        const vec3 l = vec3(dot(d, cloud_axis[0].xyz), dot(d, cloud_axis[1].xyz), dot(d, cloud_axis[2].xyz));
        const float off = acos(clamp(l.y, -1.0, 1.0)) / cloud_axis[0].w;
        if (off < 1.0) {
            const vec4 cloud = textureLod(clouds, l.xz / max(length(l.xz), 1e-5) * off * 0.5 + 0.5, 0.0);
            c = c * (1.0 - cloud.a) + cloud.rgb;
        }
    }
    o_color = vec4(shown(c), 0.0);
}
