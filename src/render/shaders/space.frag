#version 450
// The nebulae, for every direction: an octahedron unfolded into a square. Their light, and in alpha how much of space's own color is left behind them.
layout(set = 2, binding = 0) uniform sampler2DArray noise_map; // its red is its green, (37, 17) further: two layers of a solid noise in one look
layout(set = 3, binding = 0) uniform Nebulae { // scene/sky.h, Space
    vec4 cloud_color;           // w: where in the noise this system is
    vec4 color[4];              // [0].w: threads; [1].w, [2].w: how sharp; [3]: how little there is, how fine, how fine the dark clouds, how large it all is
    vec4 grain;                 // fine: in the thin and in the thick; ridges; bent
    vec4 how;                   // a veil round it, how bright, dark clouds in the thin and in the thick
    vec4 now;                   // the time
};
layout(location = 0) in vec2 v_at;
layout(location = 0) out vec4 o_color;

float noise(vec3 p, bool round_) {
    const vec3 cell = floor(p);
    vec3 f = p - cell;
    if (round_) f *= f * (3.0 - 2.0 * f);
    const vec2 two = textureLod(noise_map, vec3((cell.xy + vec2(37.0, 17.0) * cell.z + f.xy + 0.5) / 256.0, 0.0), 0.0).yx;
    return mix(two.x, two.y, f.z);
}
float layers(vec3 p, int n) { // 0..1, each half as strong and twice as fine as the one before
    float sum = 0.0, w = 0.5;
    for (int i = 0; i < n; i++, w *= 0.5, p *= 2.0) sum += w * noise(p, true);
    return sum * 1.03225;
}
float ridges(vec3 p) {
    float sum = 0.0, w = 0.5;
    for (int i = 0; i < 6; i++, w *= 0.5, p *= 2.0) sum += w * abs(2.0 * noise(p, false) - 1.0);
    return sum * 1.06667;
}
float near(float x, float at, float narrow) { return smoothstep(0.0, 1.0, 1.0 - clamp(abs(at - x) * narrow, 0.0, 1.0)); }

void main() {
    vec3 d = vec3(v_at, 1.0 - abs(v_at.x) - abs(v_at.y));
    if (d.z < 0.0) d.xy = (1.0 - abs(d.yx)) * vec2(d.x < 0.0 ? -1.0 : 1.0, d.y < 0.0 ? -1.0 : 1.0);
    d = normalize(d);
    // How much there is of it.
    const float spare = color[3].x;
    float bend = 0.0, w = 0.5;
    vec3 p = d * 2.0 + cloud_color.w + 100.0;
    for (int i = 0; i < 4; i++, w *= 0.5, p *= 2.0) bend += w * (2.0 * noise(p, true) - 1.0);
    bend *= 1.06667;
    const float thin = 1.0 - smoothstep(0.0, 0.4, bend + 0.2), veil_width = how.x * thin;
    const float much = layers(normalize(d * vec3(-1.0, 1.0, -1.0) + vec3(bend, -1.5 * bend - 1.0, 2.0 * bend * bend) * grain.w) * color[3].w + cloud_color.w, 6);
    const float over = max((much - spare) / max((1.0 - spare) * mix(color[2].w, color[1].w, thin), 1e-4), 0.0), there = min(over * over, 1.0);
    const float veil = smoothstep(spare * (1.0 - veil_width), spare, much) * 0.1 * veil_width;
    o_color = vec4(0.0, 0.0, 0.0, 1.0);
    if (there + veil <= 1.0 / 256.0) return;
    // Its dark clouds, ridges, grain and threads; they drift.
    const vec3 q = d * asin(sin(now.x * 0.01)) * 0.15 + 1.0;
    float dark = (4.0 * there - 1.0) / 3.0;
    const float torn = 1.5 * near(there, 0.6, 1.81818);
    if (torn > 1.0 / 256.0) dark += (layers(d * (1.0 + 0.1 * (sin(now.x * 0.02) + cos(now.x * 0.02))) * 48.125 * color[3].z, 6) * 2.0 - 1.0) * torn;
    const float thick = mix(how.w, how.z, thin);
    float sum = there;
    if (there > 1.0 / 256.0) {
        const float middle = near(there, 0.6, 2.85714);
        const float large = middle > 0.0 ? ridges(q * 35.0 * color[3].y) : 1.0, small = there < 0.6 ? ridges(q * 50.0 * color[3].y) : 0.0;
        sum += grain.z * (0.3 * middle * large + there * small * (0.5 * near(there, 0.25, 3.33333) + near(there, 0.1, 10.0)));
        sum += (layers(q * 200.0 * color[3].y, 6) * 2.0 - 1.0) * mix(grain.y, grain.x, thin) * 0.35 * (0.5 - clamp(0.5 - sum, 0.0, 1.0));
        const float threads = (1.0 - large) * (1.0 - large);
        sum = max(sum, 0.0) + pow(threads, 4.0) * color[0].w * thin * middle;
    }
    const vec3 c = how.y * mix(mix(color[0].rgb * 0.5, color[1].rgb * 0.75, clamp(sum * 0.3, 0.0, 1.0)), color[2].rgb, clamp((sum - 0.3) * 0.3, 0.0, 1.0));
    sum = max(sum / max(1.0, dark * dark * 22.0 * thick + 1.0), 0.0);
    sum -= 0.01 * near(sum, 0.2, 5.0);
    if (veil > 1.0 / 256.0) { const float left = 1.0 - clamp(sum, 0.0, 1.0); sum += (layers(q * 10.0 * color[3].y, 6) * 2.0 - 1.0) * veil * 6.0 * left * left; }
    const float a = clamp(sum * 0.85, 0.0, 1.0), solid = a * a * 0.9;
    const vec3 lit = c * max(1.0, sum * 0.85);
    o_color = vec4(lit * ((1.0 - a) * a * 0.9 * (1.0 - solid) + solid), 1.0 - solid);
    if (dark > 1.0 / 256.0) {
        const float s = 1.0 - smoothstep(0.0, 2.0, dark * thick), clear = s * s * s * s;
        o_color = vec4(mix(cloud_color.rgb, o_color.rgb, clear), o_color.a * clear);
    }
}
