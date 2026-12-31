// The ground from one tile's two pictures instead of up to sixteen's: which tile, kind, slope and size, each by its share, by a noise that
// changes with each frame. The upscaler makes the mix of it. Without that (several samples a pixel: glow_how.z < 0) each is taken where it has the larger share.
// The higher picture shows where two meet, as over() has it, but by how high each is on the whole: `y`, 0..1, is where in the change this pixel is taken to be.
bool second_shows(float low, float high, float share, float y) { return share * (low + high) > y * 0.2 - 0.1 + low; }
void main() {
    const vec3 n = normalize(v_normal);
    const float far = distance(v_world, eye.xyz);
    const float a_ = fract(52.9829189 * fract(dot(gl_FragCoord.xy + glow_how.z * 5.588238, vec2(0.06711056, 0.00583715))));
    const vec4 y = glow_how.z < 0.0 ? vec4(0.5) : fract(a_ + vec4(0.0, 0.7548777, 0.5698403, 0.3247180));
    float size, next, t;
    if (far < 64.0) size = 1.0 / 4.0, next = 1.0 / 24.0, t = far / 32.0 - 0.5;
    else if (far < 224.0) size = 1.0 / 24.0, next = 1.0 / 32.0, t = (far - 64.0) / 160.0;
    else if (far < 324.0) size = 1.0 / 32.0, next = 1.0 / 64.0, t = (far - 224.0) / 100.0;
    else if (far < 576.0) size = 1.0 / 64.0, next = 1.0 / 128.0, t = (far - 324.0) / 252.0;
    else if (far < 900.0) size = 1.0 / 128.0, next = 1.0 / 256.0, t = (far - 576.0) / 324.0;
    else if (far < 4000.0) size = 1.0 / 256.0, next = 1.0 / 2048.0, t = (far - 900.0) / 3100.0;
    else size = 1.0 / 2048.0, next = 1.0 / 8192.0, t = (far - 4000.0) / 4000.0;
    if (far > 576.0) t = 1.0 / (1.0 + exp(30.0 - 40.0 * t));
    const bool second_size = t > y.x * 0.4 + 0.3;
    if (second_size) size = next;
    const float flatness = asin(clamp(dot(normalize(v_local.xyz + v_origin), n), 0.0, 1.0)) * 0.63661977;
    const vec3 w = abs(n);
    const int side = w.x > w.y && w.x > w.z ? 0 : w.y > w.z ? 1 : 2;
    const bool near = far < 64.0 && !second_size;
    const float second = v_local.w * whole.x;
    // Which of the two tiles, by how high each is in the middle of its pictures; then which of its pictures.
    const uvec2 two = uvec2(round(max(v_tile.xy, 0.0))) % 23u;
    const uint finer = near ? 23u : 0u;
    const bool other = v_tile.z >= 0.95 || (v_tile.z > 0.05 && second_shows(dot(heights[two.x + finer], vec4(0.25)), dot(heights[two.y + finer], vec4(0.25)), v_tile.z, y.y));
    const uint tile = other ? two.y : two.x;
    const vec4 h = heights[tile + finer];
    const bool flat_ = second_shows(mix(h.x, h.y, second), mix(h.z, h.w, second), leveled(tile, flatness, far), y.z);
    const vec2 kinds = flat_ ? h.zw : h.xy;
    const uint k = pictures(tile, near)[(flat_ ? 2 : 0) + (second_shows(kinds.x, kinds.y, second, y.w) ? 1 : 0)];
    const vec3 lx = dFdx(v_world) * size, ly = dFdy(v_world) * size;
    const vec3 at = fract(v_local.xyz * size) + fract(v_origin * size);
    const Place p = side == 0 ? Place(at.yz, lx.yz, ly.yz) : side == 1 ? Place(at.zx, lx.zx, ly.zx) : Place(at.xy, lx.xy, ly.xy);
    const vec4 s = shape_of(k, p);
    const vec3 tn = side == 0 ? n.yzx : side == 1 ? n.zxy : n;
    const vec3 base = vec3(tn.xy, abs(tn.z) + 1.0), bent = vec3(-s.xy, sqrt(max(1.0 - dot(s.xy, s.xy), 0.0)));
    vec3 r = base * dot(base, bent) / base.z - bent;
    r.z *= tn.z < 0.0 ? -1.0 : 1.0;
    r = side == 0 ? r.zxy : side == 1 ? r.yzx : r;
    layers = lamps_on.x, own_lamps = lamps_on.y;
    o_color = vec4(lit(linear(color_of(k, p)), normalize(mix(n, r, 0.85)), v_world, vec4(s.w, 0.0, 0.365, 0.0)), sqrt(gl_FragCoord.z));
}
