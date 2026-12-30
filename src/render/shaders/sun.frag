#version 450
layout(location = 0) in vec2 v_uv;
layout(location = 1) flat in vec4 v_color;
layout(location = 2) flat in vec4 v_own;
layout(location = 3) in float v_off;
layout(set = 2, binding = 0) uniform sampler2DArray wave;
layout(set = 2, binding = 1) uniform sampler2DArray sparkle;
layout(set = 2, binding = 2) uniform sampler2DArray flare;
layout(set = 2, binding = 3) uniform sampler2DArray birth; // 8 by 8 pictures, one after the other
layout(location = 0) out vec4 o_color;
float eased(float x) { x = clamp(x, 0.0, 1.0); return x * x * (3.0 - 2.0 * x); }
float grown(float t, float most) { t = clamp(t, 0.0, 1.0); return mix(most * t, 1.0, t); }          // from 0 past 1 and back to it
float passing(float t, float most) { t = clamp(t, 0.0, 1.0); return most * t * (1.0 - t); }          // from 0 to 0
vec3 born_at(int n) { return textureLod(birth, vec3((v_uv + vec2(n % 8, n / 8)) * 0.125, 0.0), 0.0).rgb; }
void main() {
    const float stage = v_own.z, d = distance(v_uv, vec2(0.5));
    if (stage < 0.01 || (d >= 0.5 && stage >= 0.99)) discard;
    const bool young = stage < 0.99;
    float wide = 1.0, rim = 1.0;
    vec4 more = vec4(0.0);
    if (young) {
        wide = grown(stage, 3.0), rim = grown(stage * 3.3333, 3.0);
        const float frame = min(stage * 1.25, 1.0) * 64.0;
        more = textureLod(flare, vec3(v_uv.x, (v_uv.y - 0.44) * 8.0, 0.0), 0.0) * passing(stage * 1.42857, 0.5);
        more.rgb += textureLod(sparkle, vec3((v_uv - 0.5) * mix(1.5, 0.01, clamp(passing(stage * 2.5, 2.0), 0.0, 1.0)) + 0.5, 0.0), 0.0).r * passing(stage * 2.5, 7.0);
        more.rgb += mix(born_at(int(frame)), born_at(int(frame) + 1), fract(frame)) * passing(stage * 1.25, 10.0);
    }
    const float disk = eased((0.05 * wide - d) * 100.0), whole = eased((0.06 * rim - d) * 50.0), within = eased((0.08 - d) * 25.0), halo = max(1.0 / (6.0 * d + 1.0) - 0.25, 0.0) * 1.4285;
    const vec3 color = v_color.rgb, pale = mix(vec3(1.0), color, v_color.a);
    const float turned = v_own.x - v_own.w * v_own.y, angle = atan(v_uv.y - 0.5, v_uv.x - 0.5) * 0.15915494, out_ = d * 1.5 + turned * 0.4;
    const vec3 w = within > 0.0 ? textureLod(wave, vec3(angle + v_own.y - out_, out_, 0.0), 0.0).rgb : vec3(0.0);
    const float boils = (w.x + w.y) * 0.75 * within * (young ? stage : 1.0);
    const float a = mix(mix(disk, 1.0, clamp(halo * halo, 0.0, 1.0)), w.z * 0.5 + 0.5, boils * boils);
    vec4 c = vec4(mix(mix(color, color * 0.4, textureLod(wave, vec3(angle, turned, 0.0), 0.0).z * (1.0 - within)), pale, smoothstep(0.75, 0.85, a)), a);
    c = mix(c, mix(c, vec4(pale, 1.0), whole), max(disk, v_color.a));
    c = vec4(c.rgb, clamp(c.a - v_off, 0.0, 1.0)) + more;
    if (c.a < 0.002) discard;
    o_color = vec4(clamp(c.rgb, 0.0, 1.0) * min(c.a, 1.0), 0.0);
}
