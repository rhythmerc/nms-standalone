#version 450
#extension GL_GOOGLE_include_directive : require
// The clouds as seen from the eye, for every direction: a round map, straight up in its middle. A strip of it at a time, mixed over what was there.
#include "clouds.glsl"
layout(set = 2, binding = 0) uniform sampler2DArray cover_map; // how far to the next one, how much, which kind
layout(set = 2, binding = 1) uniform sampler2DArray kinds;     // by kind and height: how thick
layout(set = 2, binding = 2) uniform sampler2DArray around;    // by the angle to the sun: how much light comes on
layout(set = 2, binding = 3) uniform sampler2DArray high_map;
layout(set = 2, binding = 4) uniform sampler3D noise_map;
layout(set = 2, binding = 5) uniform sampler3D detail_map;
layout(set = 2, binding = 6) uniform sampler2D even_noise;      // render/even_noise.h
layout(location = 0) in vec2 v_at;
layout(location = 0) out vec4 o_color; // times its cover, which is in alpha
const float kCover = 8e-5, kNoise = 1.0 / 1275.0, kDetail = 1.0 / 127.5;

float height_of(vec3 p) { return length(p) - eye.w; }
float density(vec3 p, float high, vec4 cover, float level) {
    const float share = clamp((high - heights.x) / (heights.y - heights.x), 0.0, 1.0);
    const vec4 row = texelFetch(kinds, ivec3(min(int(mod(cover.z, 0.25) * 16.0), 3), min(int(share * 128.0), 127), 0), 0);
    const float much = row[min(int(cover.z * 4.0), 3)] * (cover.y + shape.x);
    if (much < 0.001) return 0.0;
    const vec3 n = vec3(p.x, high, p.z);
    const float thick = textureLod(noise_map, n * kNoise + at_noise.xyz, level).r;
    if (thick < 0.001) return 0.0;
    const float away = share * share * (1.0 - textureLod(detail_map, n * kDetail + at_detail.xyz, 0.0).g); // frayed towards the top
    return clamp((much * thick - away) / max(1.0 - away, 1e-4), 0.0, 1.0);
}
vec4 cover_at(vec3 p, float level) { return textureLod(cover_map, vec3(p.xz * kCover + at.xy, 0.0), level); }
vec2 through(vec3 from, vec3 d, float r) { // where the ray goes into a ball, and out
    const float b = dot(from, d), in_ = b * b - dot(from, from) + r * r;
    return in_ < 0.0 ? vec2(-1.0) : vec2(-b - sqrt(in_), -b + sqrt(in_));
}
float seen(float far, float r) { // thinner towards the horizon
    const float to_level = sqrt(max(eye.y * eye.y - eye.w * eye.w, 0.0)) + sqrt(r * r - eye.w * eye.w);
    return shape.w * (1.0 - clamp(far / to_level, 0.0, 1.0));
}

void main() {
    const float off = length(v_at);
    const float zenith = off * heights.w;
    if (off > 1.05) discard;
    const vec3 d = vec3(v_at / max(off, 1e-5) * sin(zenith), cos(zenith)).xzy, from = vec3(0.0, eye.y, 0.0);
    const vec3 sun = texture(around, vec3(clamp(dot(d, light.xyz) * 0.5 + 0.5, 0.0, 1.0) * 0.9998, 0.0, 0.0)).rgb * sun_color.rgb, base = base_color.rgb * 0.5;
    o_color = vec4(0.0);
    const vec2 ground = through(from, d, eye.w), low = through(from, d, eye.w + heights.x), top = through(from, d, eye.w + heights.y), high = through(from, d, eye.w + heights.z);
    // Into the layer: from below, within, or above.
    float t = eye.y < eye.w + heights.x ? low.y : eye.y < eye.w + heights.y ? 0.0 : top.x;
    float end = eye.y < eye.w + heights.x ? top.y : low.x > 0.0 ? low.x : top.y;
    if (ground.x > 0.0) end = min(end, ground.x);
    const float shows = seen(max(t, 0.0), eye.w + heights.x);
    if (t >= 0.0 && end > t && shows > 0.01) {
        const uvec2 px = uvec2(gl_FragCoord.xy);
        const float dice = fract((eye.x > 0.5 ? texelFetch(even_noise, ivec2(px & 63u), 0).x : fract(52.9829189 * fract(dot(vec2(px), vec2(0.06711056, 0.00583715))))) + step_.z) * 2.0 - 1.0;
        float left = 1.0, step_now = step_.x, some = 0.0;
        bool outside = true;
        vec3 sum = vec3(0.0);
        for (int i = 0; i < 96 && t < end && some <= 8.0; i++) {
            const vec3 p = from + d * t;
            const float h = height_of(p), share = clamp((h - heights.x) / (heights.y - heights.x), 0.0, 1.0);
            const vec4 cover = cover_at(p, 0.0);
            const float free = clamp(share * share + cover.x * 2.0 - 1.0 - shape.x * abs(shape.x), -1.0, 1.0) * 625.0;
            if (free > (outside ? 0.0 : step_.x)) { outside = true, t += step_.x * ceil(free / step_.x); continue; }
            if (outside) { outside = false, t = max(t + dice * step_.x, 0.0); continue; }
            const float thick = density(p, h, cover, 0.0);
            if (thick < 0.001) { t += step_now; continue; }
            float before = 0.0, to = step_.y * -0.5, long_ = step_.y; // what stands between here and the light
            for (int k = 0; k < 6; k++, long_ *= 1.25) {
                to += long_;
                const vec3 q = p - light.xyz * to;
                const float hq = height_of(q);
                if (hq < heights.x || hq > heights.y) break;
                before += density(q, hq, cover_at(q, float(k)), float(k)) * long_;
            }
            before *= sun_color.w;
            const float swallowed = exp(-thick * sun_color.w * step_now);
            sum += (sun * max(exp(-before), exp(before * -0.1) * step_.w) + base) * (1.0 - swallowed) / sun_color.w * left;
            left *= swallowed;
            if (left < 0.333) { left = 0.0; break; }
            step_now *= 1.25, t += step_now, some += 1.0;
        }
        const float a = clamp((1.0 - left) * shows, 0.0, 1.0);
        o_color = vec4(sum * mat3(0.613097, 0.339523, 0.047379, 0.070194, 0.916354, 0.013452, 0.020616, 0.109570, 0.869815) * a, a);
    }
    if (shape.z > 0.0 && ground.x <= 0.0 && high.y > 0.0 && eye.y < eye.w + heights.z) { // the thin ones, far above
        const vec3 c = texture(high_map, vec3((from + d * high.y).xz * kCover + at.zw, 0.0)).rgb;
        const float which = shape.y < 0.5 ? mix(c.b, c.r, shape.y * 2.0) : mix(c.r, c.g, shape.y * 2.0 - 1.0);
        const float least = mix(0.333, 0.0, clamp((shape.z - 0.333) * 1.49925, 0.0, 1.0));
        const float a = clamp((which - least) / (1.0 - least), 0.0, 1.0) * shape.z * seen(high.y, eye.w + heights.z);
        o_color += vec4(sun + base, 1.0) * a * (1.0 - o_color.a);
    }
}
