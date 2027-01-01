// What is seen of the sky in a direction: space, the air before it, and the clouds before that. After light.glsl.
struct Sun { vec4 to, shine, aside, toward, away; }; // w: how narrow; its light; space's color there, towards it and away from it
layout(set = 3, binding = 1) uniform Space { Sun suns[3]; vec4 space; vec4 cloud_axis[3]; vec4 far[3]; vec4 cloud_now, cloud_then[2], high_light, high_sun, high_base, high_how, high_at; }; // space: a star's least brightness, how narrowly the colors change, how many suns; the clouds' frame, and in [0].w how far from straight up their map goes, 0: none; the nebulae's, [0].w 0: none
layout(set = 2, binding = 0) uniform sampler2D clouds; // clouds.frag
layout(set = 2, binding = 11) uniform sampler2D clouds_next; // and the one it turns into: cloud_axis[1].w, how far
layout(set = 2, binding = 1) uniform sampler2D nebulae; // space.frag
layout(set = 2, binding = 12) uniform sampler2DArray high_map;
layout(set = 2, binding = 13) uniform sampler2DArray around_sun; // by the angle to the sun: how much light comes on
#include "clouds_moved.glsl" // cloud_now and cloud_then, of each map
// The thin clouds, far above the others. high_light: where the light goes; high_sun, high_base: its color, and what else they have; high_how: how high, from the middle; which, how many, how much shows; high_at: where their picture begins; the planet's radius.
vec4 high_clouds(vec3 l) {
    const float b = cloud_now.x * l.y, in_ = b * b - cloud_now.x * cloud_now.x, r = high_at.z;
    if (high_how.z <= 0.0 || cloud_now.x >= high_how.x || (b < 0.0 && in_ + r * r >= 0.0)) return vec4(0.0);
    const float t = -b + sqrt(in_ + high_how.x * high_how.x);
    const vec3 c = textureLod(high_map, vec3(l.xz * t * 8e-5 + high_at.xy, 0.0), 0.0).rgb;
    const float which = high_how.y < 0.5 ? mix(c.b, c.r, high_how.y * 2.0) : mix(c.r, c.g, high_how.y * 2.0 - 1.0), least = mix(0.333, 0.0, clamp((high_how.z - 0.333) * 1.49925, 0.0, 1.0));
    const float to_level = sqrt(max(cloud_now.x * cloud_now.x - r * r, 0.0)) + sqrt(high_how.x * high_how.x - r * r);
    const float a = clamp((which - least) / (1.0 - least), 0.0, 1.0) * high_how.z * high_how.w * (1.0 - clamp(t / to_level, 0.0, 1.0));
    return vec4(textureLod(around_sun, vec3(clamp(dot(l, high_light.xyz) * 0.5 + 0.5, 0.0, 1.0) * 0.9998, 0.0, 0.0), 0.0).rgb * high_sun.rgb + high_base.rgb, 1.0) * a;
}
vec4 clouds_there(vec3 d) { // (not yet in the picture's primaries; times a)
    if (cloud_axis[0].w <= 0.0) return vec4(0.0);
    const vec3 l = vec3(dot(d, cloud_axis[0].xyz), dot(d, cloud_axis[1].xyz), dot(d, cloud_axis[2].xyz));
    if (acos(clamp(l.y, -1.0, 1.0)) >= cloud_axis[0].w) return vec4(0.0);
    const vec3 now = vec3(cloud_now.xy, cloud_axis[0].w);
    const vec4 cloud = mix(textureLod(clouds, on_clouds(l, now, cloud_then[0].xyz), 0.0), textureLod(clouds_next, on_clouds(l, now, cloud_then[1].xyz), 0.0), cloud_axis[1].w);
    return cloud + high_clouds(l) * (1.0 - cloud.a);
}
vec3 heaven(vec3 d, out float through) { // through: how much of what shines behind the air is seen
    const vec4 air = sky(d);
    const float cover = clamp(air.a, 0.0, 1.0); // (little at night)
    through = 1.0 - cover;
    vec3 behind = vec3(0.0), shine = vec3(0.0);
    for (int k = 0; k < int(space.z); k++) {
        const float c = dot(d, suns[k].to.xyz), g = suns[k].to.w;
        behind += mix(suns[k].aside.rgb, c > 0.0 ? suns[k].toward.rgb : suns[k].away.rgb, pow(abs(c), space.y));
        shine += suns[k].shine.rgb * (1.5 * (1.0 - g * g) / (2.0 + g * g) * (1.0 + c * c) * pow(max(1.0 + g * g - 2.0 * g * c, 1e-7), -1.5)); // (light scattered forward; `g` next to 1: a sun and what is round it)
    }
    if (far[0].w > 0.0) {
        vec3 l = vec3(dot(d, far[0].xyz), dot(d, far[1].xyz), dot(d, far[2].xyz));
        l /= abs(l.x) + abs(l.y) + abs(l.z);
        const vec2 at = l.z >= 0.0 ? l.xy : (1.0 - abs(l.yx)) * vec2(l.x < 0.0 ? -1.0 : 1.0, l.y < 0.0 ? -1.0 : 1.0);
        const vec4 n = textureLod(nebulae, at * 0.5 + 0.5, 0.0);
        behind = behind * n.a + n.rgb;
    }
    behind += min(shine, 64.0);
    vec3 c = mix(wide(behind), air.rgb, cover);
    const vec4 cloud = clouds_there(d);
    c = c * (1.0 - cloud.a) + wide(cloud.rgb);
    through *= 1.0 - cloud.a;
    return c;
}
