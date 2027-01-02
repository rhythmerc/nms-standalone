#version 450
#extension GL_GOOGLE_include_directive : require
#include "eyes.glsl"
#define LAMPS
#include "light.glsl"
// One tile or two; of each up to four pictures: the slope's and the flat ground's, each of two kinds. Where they meet the higher one shows, by the heights in the normal
// maps; and all that at two sizes, larger ones farther away, mixed over each change.
layout(location = 0) in vec3 v_world;
layout(location = 1) in vec3 v_normal;
layout(location = 2) in vec3 v_tile;
layout(location = 3) in vec4 v_local;
layout(location = 4) flat in vec3 v_origin;
layout(set = 2, binding = 0) uniform sampler2DArray tiles;         // hue, saturation, value
layout(set = 2, binding = 1) uniform sampler2DArray substances;    // and of the tiles from 16 on
layout(set = 2, binding = 11) uniform sampler2DArray tile_shapes;   // normal, height, roughness
layout(set = 2, binding = 12) uniform sampler2DArray substance_shapes;
layout(set = 3, binding = 1) uniform Tiles { vec4 average[23]; vec4 palette[23]; vec4 whole; uvec4 lamps_on; vec4 heights[46]; }; // w's: how high, how uneven; whole.x: 1 near a planet, 0 where it is one color; heights: of each tile's pictures() on the whole, far off and then near by

struct Place { vec2 uv, dx, dy; };
vec3 rgb(vec3 c) { return c.z * mix(vec3(1.0), clamp(abs(fract(c.xxx + vec3(1.0, 2.0 / 3.0, 1.0 / 3.0)) * 6.0 - 3.0) - 1.0, 0.0, 1.0), c.y); }
// A tile's color, its hue and brightness moved from the picture's own to this planet's.
vec3 color_of(uint k, Place p) {
    const vec3 t = k < 16u ? textureGrad(tiles, vec3(p.uv, k), p.dx, p.dy).xyz : textureGrad(substances, vec3(p.uv, k & 15u), p.dx, p.dy).xyz;
    return rgb(vec3(fract(t.x - average[k].x + palette[k].x), clamp(min(palette[k].y, t.y), 0.0, 1.0), clamp(t.z - average[k].z + palette[k].z, 0.0, 1.0)));
}
vec4 shape_of(uint k, Place p) { // its normal's x and y, its height, how rough it is
    const vec4 t = k < 16u ? textureGrad(tile_shapes, vec3(p.uv, k), p.dx, p.dy) : textureGrad(substance_shapes, vec3(p.uv, k & 15u), p.dx, p.dy);
    return vec4(t.x * 2.0 - 1.0, 1.0 - t.y * 2.0, clamp((t.z + palette[k].w - 0.5) * max(average[k].w + 1.0, 0.0) + 0.5, 0.0, 1.0), t.w);
}
float over(float low, float high, float share) { // how much of the second shows, where it has `share` of the ground
    return smoothstep(0.0, 1.0, (0.1 - low * (1.0 - share) + high * share) * 5.0);
}
struct Mixed { vec3 color; vec2 bent; float high, rough, top, metal; }; // top: how high the one that shows is; metal: what can be mined is (kOre)
const uint kOre = 20u; // the tiles from there on
Mixed at_size(uvec4 k, Place p, float second, float level) {
    vec4 s[4] = vec4[4](vec4(0.0, 0.0, 0.5, 1.0), vec4(0.0, 0.0, 0.5, 1.0), vec4(0.0, 0.0, 0.5, 1.0), vec4(0.0, 0.0, 0.5, 1.0));
    if (level < 0.95) {
        if (second < 0.95) s[0] = shape_of(k.x, p);
        if (second > 0.05) s[1] = k.y == k.x && second < 0.95 ? s[0] : shape_of(k.y, p);
    }
    if (level > 0.05) {
        if (second < 0.95) s[2] = shape_of(k.z, p);
        if (second > 0.05) s[3] = k.w == k.z && second < 0.95 ? s[2] : shape_of(k.w, p);
    }
    const float a = over(s[0].z, s[1].z, second), b = over(s[2].z, s[3].z, second);
    const float steep = mix(s[0].z, s[1].z, second), flat_ = mix(s[2].z, s[3].z, second), c = over(steep, flat_, level);
    const float share[4] = float[4]((1.0 - a) * (1.0 - c), a * (1.0 - c), (1.0 - b) * c, b * c);
    Mixed m = Mixed(vec3(0.0), vec2(0.0), mix(steep, flat_, level), 0.0, mix(mix(s[0].z, s[1].z, a), mix(s[2].z, s[3].z, b), c), 0.0);
    float all = 0.0;
    for (int i = 0; i < 4; i++) if (share[i] > 0.05) m.color += color_of(k[i], p) * share[i], m.bent += s[i].xy * share[i], m.rough += s[i].w * share[i], m.metal += k[i] >= kOre ? share[i] : 0.0, all += share[i];
    m.color /= all, m.bent /= all, m.rough /= all, m.metal /= all;
    return m;
}
// Slope, its second kind, flat, its second kind. Near by there are finer ones of the first sixteen.
uvec4 pictures(uint k, bool near) {
    if (k >= 16u) return k >= 20u ? uvec4(k) : uvec4(k, k, k + 1u, k + 1u);
    return min(k + uvec4(0u, 2u, 1u, 3u) + (near ? 8u : 0u), 22u);
}
float flat_of(float up) { // the arcsine by its first four terms, as the game has it: even level ground comes to 0.82, and slopes count as steeper than they are
    const float x = max(up, 0.0), y = x * x;
    return x * (1.0 + y * (0.16666667 + y * (0.075 + y * 0.04464286))) * 0.63663852;
}
float leveled(uint k, float flatness, float far) {
    const float l = mix(1.0, k >= 16u ? flatness * flatness : flatness, whole.x);
    return mix(smoothstep(0.3, 0.7, l), l, clamp((far - 64.0) / 260.0, 0.0, 1.0));
}
// The game draws the ground twice: with one tile at each place, at full sharpness; and close by, two mixed, moved out or in by how high their pictures are at
// 32 meters a tile. So the first is seen where those are low, and farther away. (Its own first one runs through the tiles whose numbers lie between the two, which the second covers.)
const float kTwice = 20.0; // meters
uint lower_tile() { return uint(round(max(v_tile.z > 0.5 ? v_tile.y : v_tile.x, 0.0))) % 23u; }
const float kBumps = 1.0 / 32.0;
Mixed both(bool near, Place p, Place bumps, float second, float flatness, float far) {
    const uint a = uint(round(max(v_tile.x, 0.0))) % 23u, b = uint(round(max(v_tile.y, 0.0))) % 23u;
    const uint one = lower_tile();
    if (a != b && far > kTwice) return at_size(pictures(one, near), p, second, leveled(one, flatness, far));
    if (a == b) return at_size(pictures(b, near), p, second, leveled(b, flatness, far));
    const Mixed low = at_size(pictures(a, true), bumps, second, leveled(a, flatness, far)), high = at_size(pictures(b, true), bumps, second, leveled(b, flatness, far));
    if (mix(low.top, high.top, over(low.high, high.high, v_tile.z)) < 0.5) return at_size(pictures(one, near), p, second, leveled(one, flatness, far));
    Mixed m = at_size(pictures(a, near), p, second, leveled(a, flatness, far));
    if (v_tile.z > 0.05) {
        const Mixed o = at_size(pictures(b, near), p, second, leveled(b, flatness, far));
        const float share = over(m.high, o.high, v_tile.z);
        m.color = mix(m.color, o.color, share), m.bent = mix(m.bent, o.bent, share), m.rough = mix(m.rough, o.rough, share), m.metal = mix(m.metal, o.metal, share);
    }
    return m;
}
#ifdef LEAN
#include "ground_lean.glsl"
#else
void main() {
    const vec3 n = normalize(v_normal);
    const float far = distance(v_world, eye.xyz);
    // The sizes near and far of here (tiles a meter), and how far it is from the one to the other.
    float size, next, t;
    if (far < 64.0) size = 1.0 / 4.0, next = 1.0 / 24.0, t = far / 32.0 - 0.5;
    else if (far < 224.0) size = 1.0 / 24.0, next = 1.0 / 32.0, t = (far - 64.0) / 160.0;
    else if (far < 324.0) size = 1.0 / 32.0, next = 1.0 / 64.0, t = (far - 224.0) / 100.0;
    else if (far < 576.0) size = 1.0 / 64.0, next = 1.0 / 128.0, t = (far - 324.0) / 252.0;
    else if (far < 900.0) size = 1.0 / 128.0, next = 1.0 / 256.0, t = (far - 576.0) / 324.0;
    else if (far < 4000.0) size = 1.0 / 256.0, next = 1.0 / 2048.0, t = (far - 900.0) / 3100.0;
    else if (far < 8000.0) size = 1.0 / 2048.0, next = 1.0 / 8192.0, t = (far - 4000.0) / 4000.0;
    else size = 1.0 / 8192.0, next = 1.0 / 16384.0, t = (far - 8000.0) / 8000.0;
    if (far > 576.0) t = 1.0 / (1.0 + exp(30.0 - 40.0 * t));

    const float second = v_local.w * whole.x, flatness = flat_of(dot(normalize(v_local.xyz + v_origin), n));

    // The side it is seen from; where two meet, the noise's edge.
    vec3 w = pow(abs(n), vec3(64.0));
    w /= w.x + w.y + w.z;
    w *= step(0.003, w);
    const float edge = min(second, 0.99);
    const int side = w.x > edge ? 0 : w.x + w.y > edge ? 1 : 2;
    const vec3 lx = dFdx(v_world), ly = dFdy(v_world);
#define TURNED(v) (side == 0 ? (v).yzx : side == 1 ? (v).zxy : (v).xyz)
    const vec3 local = TURNED(v_local.xyz), origin = TURNED(v_origin), tx = TURNED(lx), ty = TURNED(ly), tn = TURNED(n);
    Mixed m = Mixed(vec3(0.0), vec2(0.0), 0.0, 0.0, 0.0, 0.0);
    const Place bumps = Place(fract(local.xy * kBumps) + fract(origin.xy * kBumps), tx.xy * kBumps, ty.xy * kBumps);
    t = t <= 0.05 ? 0.0 : t > 0.95 ? 1.0 : t;
    if (t < 1.0) {
        const Mixed o = both(far < 64.0, Place(fract(local.xy * size) + fract(origin.xy * size), tx.xy * size, ty.xy * size), bumps, second, flatness, far);
        m.color += o.color * (1.0 - t), m.bent += o.bent * (1.0 - t), m.rough += o.rough * (1.0 - t), m.metal += o.metal * (1.0 - t);
    }
    if (t > 0.0) {
        const Mixed o = both(false, Place(fract(local.xy * next) + fract(origin.xy * next), tx.xy * next, ty.xy * next), bumps, second, flatness, far);
        m.color += o.color * t, m.bent += o.bent * t, m.rough += o.rough * t, m.metal += o.metal * t;
    }
    // The tile's normal, turned as the ground's own is from the side's.
    const vec3 base = vec3(tn.xy, abs(tn.z) + 1.0), bent = vec3(-m.bent, sqrt(max(1.0 - dot(m.bent, m.bent), 0.0)));
    vec3 r = base * dot(base, bent) / base.z - bent;
    r.z *= tn.z < 0.0 ? -1.0 : 1.0;
    r = side == 0 ? r.zxy : side == 1 ? r.yzx : r;
    layers = lamps_on.x, own_lamps = lamps_on.y;
    o_color = vec4(lit(linear(m.color), normalize(mix(n, r, 0.85)), v_world, vec4(m.rough, m.metal, 0.365, 0.0)), sqrt(gl_FragCoord.z));
}
#endif
