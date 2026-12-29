// The light of a planet and what the frame's picture holds: the color as it is shown, but linear, and the depth in alpha (render/temporal.h).
// Colors are in ACEScg's primaries from wide() to shown().
layout(set = 2, binding = 2) uniform sampler2D sky_map; // scene/sky.h, SkyPicture
layout(set = 2, binding = 3) uniform sampler3D table;   // the game's color tables: the main one, and the one mixed over it
layout(set = 2, binding = 4) uniform sampler3D table_over;
layout(set = 2, binding = 5) uniform sampler2DShadow shadows; // three squares side by side, around the player, each about four times as wide as the one before
layout(set = 2, binding = 6) uniform sampler2DArray cloud_cover;
layout(set = 2, binding = 7) uniform sampler2D mirrored; // scene/sky.h, SkyPicture::mirrored
layout(set = 2, binding = 8) uniform sampler2D glow;     // of the last frame (render/glow.h)
layout(location = 0) out vec4 o_color;
layout(location = 1) out vec4 o_bright;                 // what will glow
layout(set = 3, binding = 0) uniform Light {
    vec4 sun, sun_color;      // towards it; its color, over pi
    vec4 up, eye, forward;    // forward: level, towards the sky's sun. eye.w: the time; forward.w: 1 when that sun is down
    vec4 ambient[3];          // by color: dot with (n, 1)
    vec4 fog, fog_color;      // by distance: per meter, the most; per meter towards the sky's color, the most
    vec4 low, low_color;      // near the ground: per meter, always, how high, the most; its color, per meter back to the other
    vec4 planet;              // its middle, its radius
    vec4 tables;              // how much of table_over; is there a table
    mat4 shadow[3];           // to a square's own 0..1 and its depth
    vec4 shadow_how;          // are there any; one over their size; how far the last goes, and over how much of that it fades
    vec4 cloud_x, cloud_z;    // the clouds' level directions, and where their picture begins
    vec4 cloud_how;           // from the planet's middle; how far from one its shadow goes; how dark; are there any
    mat4 last_view;           // the last frame's view and projection
    vec4 glow_how;            // is there a last frame's glow
};
vec3 linear(vec3 c) { return c * (c * (c * 0.305306011 + 0.682171111) + 0.012522878); }
vec3 wide(vec3 c) { return c * mat3(0.613097, 0.339523, 0.047379, 0.070194, 0.916354, 0.013452, 0.020616, 0.109570, 0.869815); }
vec4 sky(vec3 d) { // a: how much of what is behind the air it covers
    const float high = dot(d, up.xyz);
    const vec3 flat_ = d - up.xyz * high;
    return textureLod(sky_map, vec2(dot(flat_, forward.xyz) / max(length(flat_), 1e-4), sign(high) * sqrt(abs(high))) * 0.5 + 0.5, 0.0);
}
// The game's last pass: from light to a logarithm (ACEScct), through its tables, and back.
vec3 shown(vec3 c) {
    if (tables.y > 0.0) {
        c = max(c, 0.0);
        c = mix((log2(max(c, 1e-6)) + 9.72) / 17.52, c * 10.5402377 + 0.0729055, lessThanEqual(c, vec3(0.0078125)));
        const vec3 at = c * (32.0 / 33.0) + 0.5 / 33.0;
        c = textureLod(table, at, 0.0).rgb;
        if (tables.x > 0.0) c = mix(c, textureLod(table_over, at, 0.0).rgb, tables.x);
        c = mix(exp2(c * 17.52 - 9.72), (c - 0.0729055) / 10.5402377, lessThanEqual(c, vec3(0.1552511)));
    }
    return clamp(c * mat3(1.704858, -0.621716, -0.083299, -0.130076, 1.140735, -0.010559, -0.023964, -0.128975, 1.153014), 0.0, 1.0);
}
// The light of a surface as the picture's color; what of it glows. `shines`: 0..1, how much it is a light itself.
void glows(vec3 c, float shines) {
    c = any(isnan(c)) ? vec3(0.0) : clamp(c, 0.0, 256.0); // (one bad pixel would stay in the glow, and spread, from frame to frame)
    const float from = min(0.9, 1.0 - clamp(shines, 0.0, 1.0)), size = dot(c, c), most = max(c.r, max(c.g, c.b));
    o_bright = vec4(size <= from * from || most <= from ? vec3(0.0) : c * (1.85 * sqrt(min(most, 256.0) - from) * inversesqrt(size)), 1.0);
}
vec3 seen(vec3 c, vec3 at, float shines) {
    if (any(isnan(c))) c = vec3(0.0);
    glows(c, shines);
    if (glow_how.x > 0.0) {
        const vec4 p = last_view * vec4(at, 1.0);
        c += textureLod(glow, vec2(p.x, -p.y) / max(p.w, 1e-3) * 0.5 + 0.5, 0.0).rgb;
    }
    return shown(c);
}
vec3 hazed(vec3 c, vec3 at) {
    const vec3 to = at - eye.xyz;
    const float d = length(to);
    const vec4 a = 1.0 - exp(-d * d * vec4(fog.x * fog.x, fog.z * fog.z, low.x * low.x, low_color.w * low_color.w) - vec4(0.0, 0.0, low.yy));
    const float high = distance(at, planet.xyz) - planet.w;
    const float near_ground = clamp(clamp(1.0 - abs(high / max(low.z, 1e-3)), 0.0, 1.0) * low.w * a.z, 0.0, 1.0);
    vec3 haze = mix(fog_color.rgb, sky(to / max(d, 1e-3)).rgb, min(a.y, fog.w));
    haze = mix(haze, low_color.rgb, clamp(near_ground - a.w, 0.0, 1.0));
    return mix(c, haze, max(min(a.x, fog.y), near_ground));
}
float under_clouds(vec3 at) { // how much of the sun comes past them: where the way to it meets the middle of their layer
    if (cloud_how.w == 0.0) return 1.0;
    const vec3 p = at - planet.xyz;
    const float b = dot(p, sun.xyz), below = cloud_how.x * cloud_how.x - dot(p, p);
    if (below <= 0.0) return 1.0;
    const float far = sqrt(b * b + below) - b, level = sqrt(below);
    if (far > level * 2.0) return 1.0;
    const vec3 q = p + sun.xyz * far;
    const float free = textureLod(cloud_cover, vec3(vec2(dot(q, cloud_x.xyz), dot(q, cloud_z.xyz)) * 8e-5 + vec2(cloud_x.w, cloud_z.w), 0.0), ceil(5.0 * min(far / level, 1.0))).r * 2.0 - 1.0;
    return 1.0 - sqrt(0.3 * clamp(((1.0 - clamp(free - cloud_how.y, 0.0, 1.0)) * cloud_how.z - 0.9) * 10.0, 0.0, 1.0));
}
float sunlit(vec3 at, vec3 n) { // 0 in the shadow
    if (shadow_how.x == 0.0) return 1.0;
    for (int k = 0; k < 3; k++) {
        // (Off the surface by about a texel, by how slanted the light is on it: else it would shade itself.)
        const float texel = shadow_how.y / length(vec3(shadow[k][0][0], shadow[k][1][0], shadow[k][2][0]));
        const vec3 p = (shadow[k] * vec4(at + n * (texel * (1.0 + 1.5 * (1.0 - abs(dot(n, sun.xyz))))), 1.0)).xyz;
        const vec2 edge = min(p.xy, 1.0 - p.xy);
        if (min(edge.x, edge.y) < shadow_how.y * 2.5) continue;
        // A tent three texels wide, of four samples that are each blended from four.
        const vec2 t = p.xy / shadow_how.y + 0.5, c = floor(t), f = t - c;
        const vec2 wa = 3.0 - 2.0 * f, wb = 1.0 + 2.0 * f, a = (2.0 - f) / wa - 1.5, b = f / wb + 0.5;
        const vec4 u = vec4((c + a) * shadow_how.y, (c + b) * shadow_how.y);
        const float z = p.z - 0.0002;
        const float s = (texture(shadows, vec3((u.x + float(k)) / 3.0, u.y, z)) * wa.x * wa.y + texture(shadows, vec3((u.z + float(k)) / 3.0, u.y, z)) * wb.x * wa.y
                       + texture(shadows, vec3((u.x + float(k)) / 3.0, u.w, z)) * wa.x * wb.y + texture(shadows, vec3((u.z + float(k)) / 3.0, u.w, z)) * wb.x * wb.y) / 16.0;
        return k < 2 ? s : mix(s, 1.0, clamp((distance(at, eye.xyz) / shadow_how.z - 1.0) * shadow_how.w + 1.0, 0.0, 1.0));
    }
    return 1.0;
}
vec3 mirror(vec3 d, float rough) { // what comes from round `d`, the wider the rougher
    const float high = dot(d, up.xyz), level = clamp(rough, 0.0, 1.0) * 4.0, k = min(floor(level), 3.0);
    const vec3 flat_ = d - up.xyz * high;
    const vec2 p = vec2(dot(flat_, forward.xyz) / max(length(flat_), 1e-4), sign(high) * sqrt(abs(high))) * 0.5 + 0.5;
    const float y = clamp(p.y * 32.0, 0.5, 31.5);
    return mix(textureLod(mirrored, vec2(p.x, (y + k * 32.0) / 160.0), 0.0).rgb, textureLod(mirrored, vec2(p.x, (y + k * 32.0 + 32.0) / 160.0), 0.0).rgb, level - k);
}
#ifdef LAMPS
layout(set = 3, binding = 2) uniform Lamps { // scene/lamps.h
    vec4 lamp_tile;           // from the picture's place to a tile's: times xy, plus zw
    vec4 lamp_at[32], lamp_along[32], lamp_color[32]; // and its reach; and its cone; over pi, and how it falls off | layers << 2
    uvec4 which[144];
};
uint layers = 15u;            // of the surface
#endif
// What a surface sends to the eye of light from `from`, without its strength.
vec3 sent(vec3 n, vec3 to, vec3 from, float facing, float nv, float a2, vec3 body, vec3 first) {
    const vec3 h = normalize(to + from);
    const float nh = clamp(dot(n, h), 0.0, 1.0), e = (nh * a2 - nh) * nh + 1.0, d = a2 / (e * e); // (over pi is in the light's color)
    const float v = 0.5 / max(facing * sqrt(nv * nv * (1.0 - a2) + a2) + nv * sqrt(facing * facing * (1.0 - a2) + a2), 1e-4);
    return (body + (first + (1.0 - first) * pow(1.0 - clamp(dot(to, h), 0.0, 1.0), 5.0)) * min(d * v, 64.0)) * facing;
}
// `color`: Rec. 709's, linear. `how`: rough, metal, how much it mirrors (0.5: 4%), how much it glows
float shining(float glow_) { glow_ = clamp(glow_, 0.0, 4.0); return glow_ * mix(1.0, sqrt(glow_), clamp(glow_ - 1.0, 0.0, 1.0)); }
vec3 lit(vec3 color, vec3 n, vec3 at, vec4 how) {
    const vec4 m = vec4(n, 1.0);
    const float facing = max(dot(n, sun.xyz), 0.0), high = dot(n, up.xyz) * 0.5 + 0.5;
    const vec3 around = max(vec3(dot(ambient[0], m), dot(ambient[1], m), dot(ambient[2], m)), 0.0) * mix(1.0, pow(1.0 - high, 4.0) + high * high, 0.625); // (less from the side, as the game has it)
    const vec3 c = wide(color), body = c * (1.0 - how.y), first = mix(vec3(0.16 * how.z * how.z), c, how.y), to = normalize(eye.xyz - at);
    const float rough = clamp(how.x, 0.05, 1.0), a2 = rough * rough * rough * rough, nv = clamp(dot(n, to), 1e-3, 1.0);
    // How much of what is all round a rough surface mirrors (Karis's fit of it).
    const vec4 q = rough * vec4(-1.0, -0.0275, -0.572, 0.022) + vec4(1.0, 0.0425, 1.04, -0.04);
    const float part = min(q.x * q.x, exp2(-9.28 * nv)) * q.x + q.y;
    const vec3 gloss = mirror(reflect(-to, n), rough) * (first * (part * -1.04 + q.z) + part * 1.04 + q.w);
    vec3 light_ = body * around + gloss * mix(1.0, pow(1.0 - high, 4.0) + high * high, 0.625);
    if (facing > 0.0) {
        light_ += sun_color.rgb * sent(n, to, sun.xyz, facing, nv, a2, body, first) * (sunlit(at, n) * under_clouds(at));
    }
#ifdef LAMPS
    const uvec2 tile = min(uvec2(max(gl_FragCoord.xy * lamp_tile.xy + lamp_tile.zw, 0.0)), uvec2(31u, 17u));
    const uint t = tile.y * 32u + tile.x;
    for (uint left = which[t >> 2][t & 3u]; left != 0u; left &= left - 1u) {
        const int k = findLSB(left);
        const vec3 way = lamp_at[k].xyz - at;
        const float d2 = dot(way, way), end = d2 / (lamp_at[k].w * lamp_at[k].w);
        const uint kind = uint(lamp_color[k].w);
        if (end >= 1.0 || (kind >> 2 & 15u & layers) == 0u) continue;
        const vec3 from = way * inversesqrt(max(d2, 1e-6));
        const float shines_on = dot(n, from), along = -dot(lamp_along[k].xyz, from), narrow = lamp_along[k].w;
        float cone = narrow < -1.5 ? 1.0 : clamp((along - narrow) * 5.0, 0.0, 1.0);
        if (shines_on <= 0.0 || cone <= 0.0) continue;
        if (kind >= 64u) cone *= clamp(1.0 - 1.1 * sqrt(max(1.0 - along * along, 0.0) / (1.0 - narrow * narrow)), 0.0, 1.0);
        const float near = inversesqrt(d2 + 0.001), fades = 1.0 - pow(end, 8.0);
        const float falls = (kind & 3u) == 0u ? 1.0 : (kind & 3u) == 1u ? near : (kind & 3u) == 2u ? near * sqrt(near) : near * near;
        light_ += lamp_color[k].rgb * (falls * fades * fades * cone) * sent(n, to, from, shines_on, nv, a2, body, first);
    }
#endif
    light_ += c * shining(how.w);
    return seen(hazed(light_, at), at, sqrt(max(how.w, 0.0) * 0.25));
}
