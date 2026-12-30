// What is seen of the sky in a direction: space, the air before it, and the clouds before that. After light.glsl.
layout(set = 3, binding = 1) uniform Space { vec4 to_sun; vec4 space[2]; vec4 cloud_axis[3]; vec4 far[3]; }; // scene/sky.h, Sky::space; the clouds' frame, and in [0].w how far from straight up their map goes, 0: none; the nebulae's, [0].w 0: none
layout(set = 2, binding = 0) uniform sampler2D clouds; // clouds.frag
layout(set = 2, binding = 1) uniform sampler2D nebulae; // space.frag
vec3 heaven(vec3 d, out float through) { // through: how much of what shines behind the air is seen
    const vec4 air = sky(d);
    const float cover = clamp(air.a, 0.0, 1.0); // (little at night)
    through = 1.0 - cover;
    vec3 behind = 0.9 * mix(space[0].rgb, space[1].rgb, pow(max(dot(d, to_sun.xyz), 0.0), max(space[1].w, 1e-3)));
    if (far[0].w > 0.0) {
        vec3 l = vec3(dot(d, far[0].xyz), dot(d, far[1].xyz), dot(d, far[2].xyz));
        l /= abs(l.x) + abs(l.y) + abs(l.z);
        const vec2 at = l.z >= 0.0 ? l.xy : (1.0 - abs(l.yx)) * vec2(l.x < 0.0 ? -1.0 : 1.0, l.y < 0.0 ? -1.0 : 1.0);
        const vec4 n = textureLod(nebulae, at * 0.5 + 0.5, 0.0);
        behind = behind * n.a + n.rgb;
    }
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
