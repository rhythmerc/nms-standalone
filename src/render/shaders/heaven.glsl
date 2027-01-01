// What is seen of the sky in a direction: space, the air before it, and the clouds before that. After light.glsl.
struct Sun { vec4 to, shine, aside, toward, away; }; // w: how narrow; its light; space's color there, towards it and away from it
layout(set = 3, binding = 1) uniform Space { Sun suns[3]; vec4 space; vec4 cloud_axis[3]; vec4 far[3]; }; // space: a star's least brightness, how narrowly the colors change, how many suns; the clouds' frame, and in [0].w how far from straight up their map goes, 0: none; the nebulae's, [0].w 0: none
layout(set = 2, binding = 0) uniform sampler2D clouds; // clouds.frag
layout(set = 2, binding = 1) uniform sampler2D nebulae; // space.frag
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
    if (cloud_axis[0].w > 0.0) {
        const vec3 l = vec3(dot(d, cloud_axis[0].xyz), dot(d, cloud_axis[1].xyz), dot(d, cloud_axis[2].xyz));
        const float off = acos(clamp(l.y, -1.0, 1.0)) / cloud_axis[0].w;
        if (off < 1.0) {
            const vec4 cloud = textureLod(clouds, l.xz / max(length(l.xz), 1e-5) * off * 0.5 + 0.5, 0.0);
            c = c * (1.0 - cloud.a) + wide(cloud.rgb);
            through *= 1.0 - cloud.a;
        }
    }
    return c;
}
