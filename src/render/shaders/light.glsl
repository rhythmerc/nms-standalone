// The light of a planet and what the frame's picture holds: the color as it is shown, but linear, and the depth in alpha (render/temporal.h).
// Colors are in ACEScg's primaries from wide() to shown().
layout(set = 2, binding = 2) uniform sampler2D sky_map; // scene/sky.h, SkyPicture
layout(set = 2, binding = 3) uniform sampler3D table;   // the game's color tables: the main one, and the one mixed over it
layout(set = 2, binding = 4) uniform sampler3D table_over;
layout(set = 2, binding = 5) uniform sampler2DShadow shadows; // three squares side by side, around the player, each about four times as wide as the one before
layout(set = 2, binding = 6) uniform sampler2DArray cloud_cover;
layout(set = 3, binding = 0) uniform Light {
    vec4 sun, sun_color;      // towards it; its color, over pi
    vec4 up, eye, forward;    // forward: level, towards the sky's sun
    vec4 ambient[3];          // by color: dot with (n, 1)
    vec4 fog, fog_color;      // by distance: per meter, the most; per meter towards the sky's color, the most
    vec4 low, low_color;      // near the ground: per meter, always, how high, the most; its color, per meter back to the other
    vec4 planet;              // its middle, its radius
    vec4 tables;              // how much of table_over; is there a table
    mat4 shadow[3];           // to a square's own 0..1 and its depth
    vec4 shadow_how;          // are there any; one over their size; how far the last goes, and over how much of that it fades
    vec4 cloud_x, cloud_z;    // the clouds' level directions, and where their picture begins
    vec4 cloud_how;           // from the planet's middle; how far from one its shadow goes; how dark; are there any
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
vec3 lit(vec3 color, vec3 n, vec3 at) { // `color`: Rec. 709's, linear
    const vec4 m = vec4(n, 1.0);
    const float facing = max(dot(n, sun.xyz), 0.0), high = dot(n, up.xyz) * 0.5 + 0.5;
    const vec3 around = max(vec3(dot(ambient[0], m), dot(ambient[1], m), dot(ambient[2], m)), 0.0) * mix(1.0, pow(1.0 - high, 4.0) + high * high, 0.625); // (less from the side, as the game has it)
    return shown(hazed(wide(color) * (sun_color.rgb * (facing > 0.0 ? facing * sunlit(at, n) * under_clouds(at) : 0.0) + around), at));
}
