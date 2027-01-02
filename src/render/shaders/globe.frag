#version 450
#extension GL_GOOGLE_include_directive : require
#include "eyes.glsl"
#include "light.glsl"
// A planet from afar, by what an eye's look meets: its ground or sea under its clouds; or AIR, what is seen of its air beside it. Lengths are in its radii.
layout(location = 0) in vec3 v_to;
layout(set = 2, binding = 0) uniform sampler2DArray ground;       // hue, saturation, value; a gas giant's: the pattern of its bands
layout(set = 2, binding = 1) uniform sampler2DArray shape;        // normals; how the bands flow
layout(set = 2, binding = 9) uniform sampler2DArray heights;      // six sides of a cube; the bands' colors
layout(set = 2, binding = 11) uniform sampler2DArray clouds;
layout(set = 2, binding = 12) uniform sampler2DArray cloud_shape;
layout(set = 3, binding = 1) uniform Globe { // scene/sky.h
    vec4 at, to_sun;          // its middle, its radius; to_sun: to what lights it, which for a planet whose night it is here is a moon; w: how strong that is on its air
    vec4 air;                 // how far its air goes, where that is thinner by e, density, gain
    vec4 upper, upper_how, color, solar, horizon, gradient;
    vec4 average, palette, sea;
    vec4 cloud, cloud_power, cloud_color;
    vec4 space[3], sun_shine; // behind it: aside, towards the sun, away from it; the sun's, w: how narrow
    vec4 flow, sun_at, how, rim;           // how: a gas giant; how far out of its air the eye is; is it that planet; space's share in its color; sun_at.w: how far out of the air of the planet it is at the eye is; rim: the color of its air before its own edge, by the sun whatever lights the place the eye is in
};

float deep(float r, float c) { // the air from there to where it ends, by the cosine of the way up; after Schüler, "An Approximation to the Chapman Grazing-Incidence Function"
    const float x = r / air.y, k = sqrt(1.5707963 * x), one = k / ((k - 1.0) * abs(c) + 1.0) * exp((1.0 - r) / air.y);
    if (c >= 0.0) return air.y * one;
    const float low = r * sqrt(max(1.0 - c * c, 0.0));
    return air.y * (2.0 * sqrt(1.5707963 * low / air.y) * exp(min((1.0 - low) / air.y, 40.0)) - one);
}
float scattered(vec3 from, vec3 d, float way, int n, vec3 light) { // once, towards `from`
    const float part = way / float(n);
    float sum = 0.0, passed = 0.0;
    for (int i = 0; i < n; i++) {
        const vec3 p = from + d * (part * (float(i) + 0.5));
        const float r = length(p), here = exp((1.0 - r) / air.y);
        passed += here * part * 0.5;
        sum += here * exp(-air.z * 12.566371 * (deep(r, dot(p, light) / r) + passed));
    }
    return sum * part * 0.5;
}
float narrow(float c, float g) { return 1.5 * (1.0 - g * g) / (2.0 + g * g) * (1.0 + c * c) * pow(max(1.0 + g * g - 2.0 * g * c, 1e-7), -1.5); }

vec4 on_cube(vec3 n) {
    const vec3 a = abs(n);
    vec3 f; float side;
    if (a.x >= a.y && a.x >= a.z) f = vec3(n.x > 0.0 ? -n.z : n.z, -n.y, a.x), side = n.x > 0.0 ? 0.0 : 1.0;
    else if (a.y >= a.z) f = vec3(n.x, n.y > 0.0 ? n.z : -n.z, a.y), side = n.y > 0.0 ? 2.0 : 3.0;
    else f = vec3(n.z > 0.0 ? n.x : -n.x, -n.y, a.z), side = n.z > 0.0 ? 4.0 : 5.0;
    return textureLod(heights, vec3(clamp(f.xy / f.z * 0.5 + 0.5, 0.001, 0.999), side), 0.0);
}
vec3 rgb(vec3 c) { return c.z * mix(vec3(1.0), clamp(abs(fract(c.xxx + vec3(1.0, 2.0 / 3.0, 1.0 / 3.0)) * 6.0 - 3.0) - 1.0, 0.0, 1.0), c.y); }
void covered(vec2 uv, vec2 dx, vec2 dy, float share, inout vec3 c, inout vec2 bent) {
    const vec3 t = textureGrad(ground, vec3(uv, 1.0), dx, dy).xyz;
    c += share * rgb(vec3(fract(t.x - average.x + palette.x), clamp(min(palette.y, t.y), 0.0, 1.0), clamp(t.z - average.z + palette.z, 0.0, 1.0)));
    bent += share * (textureGrad(shape, vec3(uv, 1.0), dx, dy).xy * vec2(2.0, -2.0) - vec2(1.0, -1.0));
}
vec3 mixed_space(vec3 d) {
    const float c = dot(d, sun_at.xyz);
    return mix(space[0].rgb, c > 0.0 ? space[1].rgb : space[2].rgb, pow(abs(c), max(space[1].w, 1e-3)));
}

void main() {
    const vec3 d = normalize(v_to), from = (eye.xyz - at.xyz) / at.w;
    const float along = dot(from, d), toward = dot(d, sun_at.xyz), to_light = dot(d, to_sun.xyz);
    const vec3 aside = from - d * along;
    const float beside = dot(aside, aside), rayleigh = to_sun.w * air.z * 0.75 * (1.0 + to_light * to_light);
    const vec4 before = how.z > 0.5 ? vec4(0.0) : sky(d); // (the air the eye is in)
#ifdef AIR
    const float off = sqrt(beside), pixel = max(fwidth(off), 1e-6);
    const float there = clamp((air.x - off) / pixel + 0.5, 0.0, 1.0) * (1.0 - before.a) * how.y;
    if (there <= 0.0) discard;
    const float reach = sqrt(max(1.1664 - beside, 0.0)), end = sqrt(max(air.x * air.x - beside, 0.0));
    const float light_ = scattered(aside - d * reach, d, reach + end, 8, to_sun.xyz), ray = rayleigh * light_;
    const vec3 fast = gradient.xyz, blue = fast * min(color.w, 0.35);
    vec3 c = mix(upper.rgb, color.rgb, clamp(fast * (max(ray - upper_how.x, 0.0) * gradient.w), 0.0, 1.0));
    c = mix(c, solar.rgb, clamp(fast * (solar.w * narrow(toward, upper.w) * light_), 0.0, 1.0));
    c = mix(c, horizon.rgb, clamp(smoothstep(vec3(0.1), vec3(0.8), vec3(ray * air.w)) * fast, 0.0, 1.0));
    c += min(sun_shine.rgb * narrow(toward, sun_shine.w) * light_, 64.0);
    const float a = there * smoothstep(0.0, 0.18, ray);
    if (a < 0.002) discard;
    o_color = vec4(seen(wide(c), eye.xyz + d * 1e5, 0.0) * a, a), o_bright *= a;
#else
    if (beside > 1.0) discard;
    const float half_ = sqrt(1.0 - beside), way = -along - half_;
    const vec3 n = normalize(aside - d * half_), to_eye = -d;
    const float day = dot(n, to_sun.xyz);
    // (Derivatives of what goes on over the disc's edge.)
    const vec3 over = aside - d * sqrt(max(1.0 - beside, 1e-4)), dx = dFdx(over), dy = dFdy(over);
    // How it is turned: as the world. Round it, the way a map has it; its seam has no derivatives of its own.
    const float turn = atan(-n.z, n.x) * 0.15915494;
    const vec2 map = vec2(turn, asin(clamp(-n.y, -1.0, 1.0)) * 0.31830989 + 0.5);
    const float level = max(n.x * n.x + n.z * n.z, 1e-3);
    const vec2 map_dx = vec2((n.z * dx.x - n.x * dx.z) / level * 0.15915494, -dx.y / sqrt(level) * 0.31830989), map_dy = vec2((n.z * dy.x - n.x * dy.z) / level * 0.15915494, -dy.y / sqrt(level) * 0.31830989);
    vec3 c, m = n;
    if (how.x > 0.5) {
        const float stream = textureGrad(shape, vec3(map, 0.0), map_dx, map_dy).x * 2.0 - 1.0, t = fract(eye.w * flow.x);
        const float a = textureGrad(ground, vec3(map + vec2(stream * t * flow.y, 0.0), 0.0), map_dx, map_dy).x, b = textureGrad(ground, vec3(map + vec2(stream * fract(t + 0.5) * flow.y, 0.0), 0.0), map_dx, map_dy).x;
        c = textureLod(heights, vec3(mix(a, b, abs(t - 0.5) * 2.0), 0.5, 0.0), 0.0).rgb;
    } else {
        const float sea_ = on_cube(n).x < sea.w ? 1.0 : 0.0;
        c = sea.rgb;
        if (sea_ < 1.0) {
            vec3 share = pow(abs(n), vec3(64.0)), bent = vec3(0.0);
            share /= share.x + share.y + share.z;
            c = vec3(0.0);
            for (int k = 0; k < 2; k++) {
                const float size = at.w * (k == 0 ? 1.0 / 32768.0 : 1.0 / 16384.0);
                const vec3 p = n * size, px = dx * size, py = dy * size;
                if (share.x > 0.02) { vec2 b = vec2(0.0); covered(p.yz, px.yz, py.yz, share.x * 0.5, c, b); bent.yz += b; }
                if (share.y > 0.02) { vec2 b = vec2(0.0); covered(p.zx, px.zx, py.zx, share.y * 0.5, c, b); bent.zx += b; }
                if (share.z > 0.02) { vec2 b = vec2(0.0); covered(p.xy, px.xy, py.xy, share.z * 0.5, c, b); bent.xy += b; }
            }
            c = linear(c), m = normalize(n + bent);
        }
    }
    const vec3 sunlight = sun_color.rgb * cloud_color.w; // (without its strength)
    c = wide(c) * (sun_color.rgb * clamp(dot(m, to_sun.xyz), 0.0, 1.0) * smoothstep(-0.05, 0.1, day) + max(vec3(dot(ambient[0], vec4(m, 1.0)), dot(ambient[1], vec4(m, 1.0)), dot(ambient[2], vec4(m, 1.0))), 0.0));
    vec3 near_ = c;
    if (how.y > 0.0) { // from space
        const float reach = sqrt(1.1664 - beside) - half_, hidden_ = 1.0 - exp(-16.0 * reach * reach);
        const float light_ = scattered(n - d * 0.08, d, 0.08, 4, sun_at.xyz);
        // Its clouds.
        const float some = cloud.w * (0.75 + 0.3125 * cloud_power.w);
        float sum = 0.0;
        for (int k = 0; k < 3; k++) sum += sin(pow(max(textureGrad(clouds, vec3(map.x + cloud[k], map.y, 0.0), map_dx, map_dy).x, 0.0), cloud_power[k]) * 0.78539816);
        const float much = smoothstep(0.05, 0.8, clamp(sum + some, 0.0, 1.0) * (clamp(cloud.w, -0.9, 0.0) + 1.0)) * clamp((dot(to_eye, n) - 1.0) * (1.0 - some) + 1.0, 0.0, 1.0);
        if (much > 0.002) {
            const vec2 b = textureGrad(cloud_shape, vec3(map.x + cloud.z, map.y, 0.0), map_dx, map_dy).xy * 1.9921875 - 1.0;
            const vec3 east = normalize(vec3(n.z + 1e-5, 0.0, -n.x)), south = cross(n, east);
            const float lit_ = clamp(dot(normalize(n * sqrt(max(1.0 - dot(b, b), 0.01)) + east * b.x + south * b.y), to_sun.xyz), 0.0, 1.0);
            const vec3 white = (sum * (1.0 - cloud_power.w) + 0.5 - 0.44 * cloud_power.w) * sunlight * smoothstep(0.3, 0.6, dot(n, sun_at.xyz) * 0.5 + 0.5) * mix(wide(cloud_color.rgb), vec3(1.0), lit_);
            c = mix(c * (1.0 - 0.7 * smoothstep(0.0, 0.4, much)), white, much);
        }
        // And what is before them: its air, and space.
        const float bright = smoothstep(0.1, 0.8, to_sun.w * air.z * 0.75 * (1.0 + toward * toward) * light_ * air.w);
        const vec3 face = c;
        c = c * (1.0 - hidden_) + wide(rim.rgb) * bright;
        c = mix(c, wide(mixed_space(d)), how.w);
        if (how.z < 0.5 && sun_at.w < 1.0) { // from another one's ground: under as much haze as all that is far off there, its own air a small share of that
            const float own = min(1.0 - before.a, 0.2 * bright + 0.01);
            const vec3 airs = mix(before.rgb, wide(rim.rgb) * bright, own);
            c = mix(mix(face, mix(mix(fog_color.rgb, airs, fog.w), airs, own), mix(mix(fog.y, 1.0, own), hidden_, own)), c, sun_at.w);
        }
    }
    if (how.y < 1.0) c = mix(how.z > 0.5 ? hazed(near_, at.xyz + n * at.w) : near_, c, how.y);
    c = sky_through_sea(mix(c, before.rgb, before.a), d);
    o_color = vec4(seen(c, eye.xyz + d * 1e5, 0.0), sqrt(gl_FragCoord.z));
#endif
}
