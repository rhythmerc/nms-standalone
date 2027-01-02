// The ground from one or two of a tile's pictures instead of up to sixteen's. Of the choices there are (which size, tile, slope or flat) the one that is mixed most is
// really mixed, by the share each has. For the others one is taken by its share, by a noise that changes with each frame, and the upscaler makes the mix of it, or the eye.
// With noise alone dots are seen, and larger ones where a color is for several pixels.
// The higher picture shows where two meet, as over() has it, but by how high each is on the whole.
// Of its two kinds, which cover much of the ground, it is how high each is right there, where that can decide.
#include "dither.glsl"
vec3 color_; vec2 bent_; float rough_;
vec3 lx_, ly_;
int side_;
void of(uint tile, bool near, bool flat_, float size, float second, float share) { // adds `share` of what is there
    const vec4 h = heights[tile + (near ? 23u : 0u)];
    const vec2 kinds = flat_ ? h.zw : h.xy;
    const vec3 lx = lx_ * size, ly = ly_ * size, at = fract(v_local.xyz * size) + fract(v_origin * size);
    const Place p = side_ == 0 ? Place(at.yz, lx.yz, ly.yz) : side_ == 1 ? Place(at.zx, lx.zx, ly.zx) : Place(at.xy, lx.xy, ly.xy);
    const uvec4 four = pictures(tile, near);
    const uvec2 of_ = flat_ ? four.zw : four.xy;
    const float lead = 0.1 - kinds.x * (1.0 - second) + kinds.y * second;
    uint k = lead > 0.1 ? of_.y : of_.x;
    vec4 s = shape_of(k, p);
    if (of_.x != of_.y && second > 0.05 && second < 0.95 && abs(lead - 0.1) < 0.35) {
        const uint o = k == of_.x ? of_.y : of_.x;
        const vec4 t = shape_of(o, p);
        const float other = k == of_.x ? over(s.z, t.z, second) : 1.0 - over(t.z, s.z, second);
        if (other > 0.1 && other < 0.9) {
            color_ += color_of(k, p) * (share * (1.0 - other)) + color_of(o, p) * (share * other);
            bent_ += mix(s.xy, t.xy, other) * share, rough_ += mix(s.w, t.w, other) * share;
            return;
        }
        if (other > 0.5) k = o, s = t;
    }
    color_ += color_of(k, p) * share, bent_ += s.xy * share, rough_ += s.w * share;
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
    const float flatness = asin(clamp(dot(normalize(v_local.xyz + v_origin), n), 0.0, 1.0)) * 0.63661977, second = v_local.w * whole.x;
    const vec3 w = abs(n);
    side_ = w.x > w.y && w.x > w.z ? 0 : w.y > w.z ? 1 : 2;
    lx_ = dFdx(v_world), ly_ = dFdy(v_world);
    const uvec2 two = uvec2(round(max(v_tile.xy, 0.0))) % 23u;
    color_ = vec3(0.0), bent_ = vec2(0.0), rough_ = 0.0;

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
    const float at = farther ? next : size;
    if (most < 0.06) of(tile, near, flat_, at, second, 1.0);
    else if (most == mixed.z) of(tile, near, false, at, second, 1.0 - share_flat), of(tile, near, true, at, second, share_flat);
    else if (most == mixed.y) of(two.x, near, flat_, at, second, 1.0 - share_tile), of(two.y, near, flat_, at, second, share_tile);
    else of(tile, far < 64.0, flat_, size, second, 1.0 - share_size), of(tile, false, flat_, next, second, share_size);

    const vec3 tn = side_ == 0 ? n.yzx : side_ == 1 ? n.zxy : n;
    const vec3 base = vec3(tn.xy, abs(tn.z) + 1.0), bent = vec3(-bent_, sqrt(max(1.0 - dot(bent_, bent_), 0.0)));
    vec3 r = base * dot(base, bent) / base.z - bent;
    r.z *= tn.z < 0.0 ? -1.0 : 1.0;
    r = side_ == 0 ? r.zxy : side_ == 1 ? r.yzx : r;
    layers = lamps_on.x, own_lamps = lamps_on.y;
    o_color = vec4(lit(linear(color_), normalize(mix(n, r, 0.85)), v_world, vec4(rough_, 0.0, 0.365, 0.0)), sqrt(gl_FragCoord.z));
}
