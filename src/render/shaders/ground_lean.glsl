// The ground from one or two of a tile's pictures instead of up to sixteen's. Of the choices there are (which size, tile, slope or flat) the one that is mixed most is
// really mixed, by the share each has: its color. For the others one is taken by its share, by a noise that changes with each frame, and the upscaler makes the mix of it, or the eye.
// With noise alone dots are seen, and larger ones where a color is for several pixels.
// The higher picture shows where two meet, as over() has it, but by how high each is on the whole.
// Of its two kinds, which cover much of the ground, it is how high each is right there, where that can decide.
#include "dither.glsl"
uint kind_of(uint tile, bool near, bool flat_, float second, out uint other, out float lead) { // of its two: by how high they are on the whole
    const vec4 h = heights[tile + (near ? 23u : 0u)];
    const vec2 kinds = flat_ ? h.zw : h.xy;
    const uvec4 four = pictures(tile, near);
    const uvec2 of_ = flat_ ? four.zw : four.xy;
    lead = kinds.y * second - kinds.x * (1.0 - second);
    other = lead > 0.0 ? of_.x : of_.y;
    return lead > 0.0 ? of_.y : of_.x;
}
Place place_of(int side, float size, vec3 lx, vec3 ly) {
    const vec3 at = fract(v_local.xyz * size) + fract(v_origin * size);
    lx *= size, ly *= size;
    return side == 0 ? Place(at.yz, lx.yz, ly.yz) : side == 1 ? Place(at.zx, lx.zx, ly.zx) : Place(at.xy, lx.xy, ly.xy);
}
void main() {
    const vec3 n = normalize(v_normal);
    const float far = distance(v_world, eye.xyz);
    const vec4 y = dots();
    float size, next, t;
    if (far < 64.0) size = 1.0 / 4.0, next = 1.0 / 24.0, t = far / 32.0 - 0.5;
    else if (far < 224.0) size = 1.0 / 24.0, next = 1.0 / 32.0, t = (far - 64.0) / 160.0;
    else if (far < 324.0) size = 1.0 / 32.0, next = 1.0 / 64.0, t = (far - 224.0) / 100.0;
    else if (far < 576.0) size = 1.0 / 64.0, next = 1.0 / 128.0, t = (far - 324.0) / 252.0;
    else if (far < 900.0) size = 1.0 / 128.0, next = 1.0 / 256.0, t = (far - 576.0) / 324.0;
    else if (far < 4000.0) size = 1.0 / 256.0, next = 1.0 / 2048.0, t = (far - 900.0) / 3100.0;
    else size = 1.0 / 2048.0, next = 1.0 / 8192.0, t = (far - 4000.0) / 4000.0;
    if (far > 576.0) t = 1.0 / (1.0 + exp(30.0 - 40.0 * t));
    const float flatness = flat_of(dot(normalize(v_local.xyz + v_origin), n)), second = v_local.w * whole.x;
    const vec3 w = abs(n);
    const int side = w.x > w.y && w.x > w.z ? 0 : w.y > w.z ? 1 : 2;
    const vec3 lx = dFdx(v_world), ly = dFdy(v_world);
    uvec2 two = uvec2(round(max(v_tile.xy, 0.0))) % 23u;
    const uint one = lower_tile();
    const bool twice = two.x != two.y && far < kTwice; // (ground.frag, both())
    if (two.x != two.y && !twice) two = uvec2(one);

    // Each choice: the share of the second, and what this pixel takes.
    const float share_size = clamp(t * 2.5 - 0.75, 0.0, 1.0);
    const bool farther = share_size > y.x, near = far < 64.0 && !farther;
    const uint finer = near ? 23u : 0u;
    const float share_tile = v_tile.z >= 0.95 || two.x == two.y ? 1.0 : v_tile.z > 0.05 ? over(dot(heights[two.x + finer], vec4(0.25)), dot(heights[two.y + finer], vec4(0.25)), v_tile.z) : 0.0;
    const bool other = share_tile > y.y;
    const uint tile = other ? two.y : two.x;
    const vec4 h = heights[tile + finer];
    const float share_flat = over(mix(h.x, h.y, second), mix(h.z, h.w, second), leveled(tile, flatness, far));
    const bool flat_ = share_flat > y.z;
    const vec3 mixed = min(vec3(share_size, share_tile, share_flat), 1.0 - vec3(share_size, share_tile, share_flat));
    const float most = max(mixed.x, max(mixed.y, mixed.z));
    // What there is most of gives the surface. The other one of what is mixed most adds its color: one more picture, and only where the two meet.
    const bool by_flat = most == mixed.z, by_tile = !by_flat && most == mixed.y, by_size = !by_flat && !by_tile, mixes = most > 0.06;
    const bool flat_a = mixes && by_flat ? share_flat > 0.5 : flat_, far_a = mixes && by_size ? share_size > 0.5 : farther;
    const uint tile_a = mixes && by_tile ? (share_tile > 0.5 ? two.y : two.x) : tile;
    const bool near_a = far < 64.0 && !far_a;
    uint o;
    float lead;
    uint k = kind_of(tile_a, near_a, flat_a, second, o, lead);
    const Place p = place_of(side, far_a ? next : size, lx, ly);
    vec4 s = shape_of(k, p);
    if (k != o && second > 0.05 && second < 0.95 && abs(lead) < 0.35) { // (how high each is right there draws the line between them)
        const vec4 t_ = shape_of(o, p);
        const float to = lead > 0.0 ? t_.z * (1.0 - second) - s.z * second : t_.z * second - s.z * (1.0 - second);
        if (to > 0.0) k = o, s = t_;
    }
    bool lower = false;
    if (twice) {
        uint o_;
        float lead_;
        lower = shape_of(kind_of(share_tile > 0.5 ? two.y : two.x, true, share_flat > 0.5, second, o_, lead_), place_of(side, kBumps, lx, ly)).z < 0.5;
    }
    if (lower) {
        const vec4 g = heights[one + (near_a ? 23u : 0u)];
        k = kind_of(one, near_a, over(mix(g.x, g.y, second), mix(g.z, g.w, second), leveled(one, flatness, far)) > y.z, second, o, lead), s = shape_of(k, p);
    }
    vec3 color = color_of(k, p);
    float metal = k >= kOre ? 1.0 : 0.0;
    if (mixes && !lower) {
        const bool far_b = by_size != far_a, near_b = far < 64.0 && !far_b;
        const uint b = kind_of(by_tile ? (tile_a == two.x ? two.y : two.x) : tile_a, near_b, by_flat != flat_a, second, o, lead);
        color = mix(color, color_of(b, place_of(side, far_b ? next : size, lx, ly)), most), metal = mix(metal, b >= kOre ? 1.0 : 0.0, most);
    }

    const vec3 tn = side == 0 ? n.yzx : side == 1 ? n.zxy : n;
    const vec3 base = vec3(tn.xy, abs(tn.z) + 1.0), bent = vec3(-s.xy, sqrt(max(1.0 - dot(s.xy, s.xy), 0.0)));
    vec3 r = base * dot(base, bent) / base.z - bent;
    r.z *= tn.z < 0.0 ? -1.0 : 1.0;
    r = side == 0 ? r.zxy : side == 1 ? r.yzx : r;
    if (glow_how.y > 1.0 && far < 40.0) foot = free_above(v_world);
    layers = lamps_on.x, own_lamps = lamps_on.y;
    o_color = vec4(lit(linear(color), normalize(mix(n, r, 0.85)), v_world, vec4(s.w, metal, 0.365, 0.0)), sqrt(gl_FragCoord.z));
}
