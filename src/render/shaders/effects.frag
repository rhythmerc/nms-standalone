#version 450
#extension GL_GOOGLE_include_directive : require
#include "eyes.glsl"
// What the game lays over a whole eye: ice, dust or the like at the edges, darker corners, fades to a color. Blended over the finished picture.
// READS: with a copy of that picture, for what blending cannot do: colors that go, the red of a hit and of low health, the line that runs down as the shield returns, camouflage.
layout(location = 0) in vec2 v_at;
layout(set = 2, binding = 0) uniform sampler2DArray effect; // color, and where it comes first
layout(set = 2, binding = 1) uniform sampler2DArray bumps;
layout(set = 2, binding = 2) uniform sampler2DArray clear;  // how much of its color is seen; how it glints
#ifdef READS
layout(set = 2, binding = 3) uniform sampler2DArray camouflage;
layout(set = 2, binding = 4) uniform sampler2DArray camouflage_bumps;
layout(set = 2, binding = 5) uniform sampler2DArray before;
#endif
layout(set = 3, binding = 0) uniform Effects {
    vec4 edges; // dark from, to; how much of the effect: up to 1 from the edges, to 2 all over
    vec4 low;   // health: red, its pulse; the line's place, its sign the direction; colors gone at the edges
    vec4 hit;   // red; colors gone; -; camouflage
    vec4 fade;  // to a color, how far
    vec4 light; // the sun's color; the time
    vec4 how;   // 1: an sRGB target; how much of `before` is the picture
};
layout(location = 0) out vec4 o_color;

const vec3 kGrey = vec3(0.299, 0.587, 0.114);
vec3 linear(vec3 c) { return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), greaterThan(c, vec3(0.04045))); }
vec3 coded(vec3 c) { return mix(c * 12.92, 1.055 * pow(max(c, 0.0), vec3(1.0 / 2.4)) - 0.055, greaterThan(c, vec3(0.0031308))); }
// The game does this to light, before its last curve; and that curve back.
vec3 developed(vec3 x) { x = max(x, 0.0); return pow(clamp(((x * (0.22 * x + 0.03) + 0.002) / (x * (0.22 * x + 0.3) + 0.06) - 1.0 / 30.0) * 2.492836, 0.0, 1.0), vec3(1.0 / 2.2)); }
vec3 light_of(vec3 shown) {
    const vec3 t = pow(clamp(shown, 0.0, 1.0), vec3(2.2)) / 2.492836 + 1.0 / 30.0, a = 0.22 * (1.0 - t), b = 0.03 - 0.3 * t;
    return max((sqrt(max(b * b - 4.0 * a * (0.002 - 0.06 * t), 0.0)) - b) / (2.0 * a), 0.0);
}

void main() {
    const vec2 uv = v_at * 0.5 + 0.5;
    const bool right = EYE == 1;
    // From the middle of what both eyes see: at the nose's side nothing is dark.
    const vec2 from = vec2(right ? clamp(uv.x + 0.1, 0.5, 1.0) : clamp(uv.x - 0.1, 0.0, 0.5), 1.1 - uv.y);
    const float away = distance(from, vec2(0.5));
    const float over = clamp(edges.z - 1.0, 0.0, 1.0), least = mix(clamp(1.0 - edges.z, 0.0, 1.0), 0.0, over);
    float much = 0.0, solid = 0.0, dim = 1.0;
    vec3 color = vec3(0.0);
    vec2 bend = vec2(0.0);
    if (least < 1.0) {
        bend = textureLod(bumps, vec3(uv, 0.0), 0.0).xy * 1.99218 - 1.0;
        const vec4 c = textureLod(effect, vec3(uv + bend * 0.0125, 0.0), 0.0);
        const float edge = smoothstep(0.3, 1.0, away * 2.0);
        much = c.a >= least ? clamp((c.a - least) * mix(edge, 1.0, over), 0.0, 1.0) : 0.0;
        much = mix(much, 1.0, over) * clamp((away - 0.25) * 11.0, 0.0, 1.0);
        solid = textureLod(clear, vec3(uv, 0.0), 0.0).x;
        color = c.rgb * (sqrt(max(light.rgb, 0.0)) * 0.5 + 0.5); // (a root of light)
        dim = 1.0 - edge * over;
    }
    const float dark = smoothstep(edges.x, edges.y, 1.0 - uv.y >= 0.4 ? away : abs(from.x - 0.5));
#ifdef READS
    const vec3 there = textureLod(before, vec3(uv * how.yz, EYE), 0.0).rgb;
    vec3 c = light_of(how.x > 0.5 ? coded(there) : there);
    if (much > 0.003) {
        const vec3 bent = textureLod(before, vec3(clamp(uv + bend * (right ? 0.1 : -0.1), 0.0, 1.0) * how.yz, EYE), 0.0).rgb;
        const vec3 root = mix(sqrt(c), mix(sqrt(light_of(how.x > 0.5 ? coded(bent) : bent)) * dim, color, solid), much);
        c = root * root;
    }
    c = mix(c, vec3(dot(c, kGrey)), low.w * smoothstep(0.3, 1.0, away));
    const float line = 1.0 - 2.0 * abs(abs(low.z) - 0.5);
    if (line > 0.0) {
        const float below = (uv.y - (0.5 + 0.5 * cos(abs(low.z) * 3.14159265))) * sign(low.z), sides = 0.2 * clamp(pow(uv.x, 3.0) + pow(1.0 - uv.x, 3.0), 0.0, 1.0);
        const float d = abs(below) < 1e-5 ? 1e-5 : below;
        c += line * (vec3(0.0, 0.8, 1.0) * clamp(1.0 / (25.0 * d) - sides, 0.0, 0.2) + 3.0 * clamp(1.0 / (250.0 * d) - sides, 0.0, 0.2));
    }
    c = mix(c, vec3(dot(c, kGrey) * 0.8), hit.y);
    if (hit.w > 0.0) {
        vec4 over_it = textureLod(camouflage, vec3(uv, 0.0), 0.0);
        const float comes = hit.w < 1.0 ? clamp((hit.w * 1.07 + over_it.a - 1.0) * 14.28571, 0.0, 1.0) : 0.0;
        if (hit.w < 1.0) over_it = vec4(0.2, 0.25, 1.0, over_it.r * comes);
        const vec3 moved = textureLod(before, vec3(clamp(uv + (textureLod(camouflage_bumps, vec3(uv, 0.0), 0.0).xy * 1.99218 - 1.0) * 0.0125 * comes, 0.0, 1.0) * how.yz, EYE), 0.0).rgb;
        c = mix(mix(c, light_of(how.x > 0.5 ? coded(moved) : moved), hit.w), over_it.rgb, over_it.a);
    }
    c.r = mix(c.r, 0.8, hit.x * 0.4);
    c.r += low.x * (0.7 + 0.3 * max(0.0, sin(light.w * low.y))) * smoothstep(0.05, 1.0, away);
    c = developed(mix(c, fade.rgb, fade.w) * (1.0 - dark));
    o_color = vec4(how.x > 0.5 ? linear(c) : c, 1.0);
#else
    // Of the picture as shown, which is near enough a root of light: what of it stays, and what is added.
    float stays = 1.0 - much * (1.0 - dim * (1.0 - solid));
    vec3 added = developed(color * color) * solid * much;
    const float unfaded = pow(1.0 - clamp(fade.w, 0.0, 1.0), 1.0 / 2.2), bright = pow(1.0 - dark, 1.0 / 2.2);
    added = (added * unfaded + developed(fade.rgb) * (1.0 - unfaded)) * bright;
    stays *= unfaded * bright;
    if (how.x > 0.5) { // (such a target adds up light)
        const float hidden = 1.0 - stays;
        stays = pow(stays, 2.2);
        added = hidden > 0.0 ? linear(clamp(added / hidden, 0.0, 1.0)) * (1.0 - stays) : vec3(0.0);
    }
    if (stays > 0.998) discard;
    o_color = vec4(added, 1.0 - stays);
#endif
}
