// The light of a planet and what the frame's picture holds: the color as it is shown, but linear, and the depth in alpha (render/temporal.h).
// AT_CORNERS: what a vertex shader needs of it, no picture (mesh.vert, LIT).
// IN_AIR: what is between the eye and a place comes from a small picture in space (air.comp), made once a frame. Neither each pixel's work (a third of its shader) nor its corners': those of
// the ground cost about ten times what their instructions say, as few of them are worked on at once.
// COMPUTED: for air.comp itself.
// DRY: for what is above the sea, seen from above it, or where there is none. Each of these is there for the card's registers: code that is only jumped over still costs a third of a shader's time.
// Before it: eyes.glsl. LEAN: for a headset's own GPU, with fewer lookups and terms. DARK: for what no lamp reaches.
// Colors are in ACEScg's primaries from wide() to shown().
#ifdef EYES // a picture with a layer for each eye
#define OF_EYES sampler2DArray
#define SEEN_AT(uv) vec3(uv, float(gl_ViewIndex))
#else
#define OF_EYES sampler2D
#define SEEN_AT(uv) (uv)
#endif
#ifdef COMPUTED
layout(set = 0, binding = 0) uniform sampler2D sky_map;
layout(set = 0, binding = 1) uniform sampler2D mirrored;
#elif defined(AT_CORNERS)
layout(set = 0, binding = 1) uniform sampler2DArrayShadow shadows; // (0: noise.glsl's)
layout(set = 0, binding = 2) uniform sampler2DArray cloud_cover;
layout(set = 0, binding = 3) uniform sampler2D mirrored;
layout(set = 0, binding = 4) uniform sampler2D caustics;
layout(set = 0, binding = 5) uniform sampler2DArray near_map; // render/nook.h
#else
layout(set = 2, binding = 2) uniform sampler2D sky_map; // scene/sky.h, SkyPicture
layout(set = 2, binding = 3) uniform sampler3D table;   // the game's color tables: the main one, and the one mixed over it
#ifdef IN_AIR
layout(set = 2, binding = 4) uniform sampler3D air_map; // air.comp's: three of them side by side for each eye
#else
layout(set = 2, binding = 4) uniform sampler3D table_over;
#endif
layout(set = 2, binding = 5) uniform sampler2DArrayShadow shadows; // three squares, around the player, each about four times as wide as the one before
layout(set = 2, binding = 6) uniform sampler2DArray cloud_cover;
layout(set = 2, binding = 7) uniform sampler2D mirrored; // scene/sky.h, SkyPicture::mirrored
layout(set = 2, binding = 8) uniform OF_EYES glow;       // of the last frame (render/glow.h)
#ifdef LEAN
layout(set = 2, binding = 10) uniform sampler2D caustics; // caustics.frag's: how much of the sun gets through the waves, above
#else
layout(set = 2, binding = 10) uniform sampler3D film;    // scene/film.h
#endif
layout(location = 0) out vec4 o_color;
layout(location = 1) out vec4 o_bright;                 // what will glow
#ifndef LEAN
layout(location = 2) out float o_surface;               // for the next frame's picture of what is near: the engine's render/occlusion.h
#endif
#endif
#ifdef DRY
#define SEA false
#else
#define SEA (sea_how.x > 0.0)
#endif
#if defined(FAR_OFF) && defined(EYES) // alike for both eyes, as from between them
#define eye ((eyes[0] + eyes[1]) * 0.5)
#else
#define eye eyes[EYE]
#endif
#define last_view last_views[EYE]
#ifdef COMPUTED
layout(set = 2, binding = 0) uniform Light {
#elif defined(AT_CORNERS)
layout(set = 1, binding = 3) uniform Light {
#else
layout(set = 3, binding = 0) uniform Light {
#endif
    H4 sun, sun_color;      // towards it; its color, over pi
    H4 up; vec4 eyes[2]; H4 forward; // forward: level, towards the sky's sun. eye.w: the time; forward.w: 1 when that sun is down
    H4 ambient[3], upright; // by color: dot with (n, 1); and times 1.5 (n up)^2 - 0.5
    vec4 fog; H4 fog_color;      // by distance: per meter, the most; per meter towards the sky's color, the most
    vec4 low, low_color;      // near the ground: per meter, always, how high, the most; its color, per meter back to the other
    vec4 planet;              // its middle, its radius
    vec4 tables;              // how much of table_over, at the most; is there a table; how much of that per meter away
    mat4 shadow[3];           // to a square's own 0..1 and its depth
    vec4 shadow_how;          // are there any; one over their size; how far the last goes, and over how much of that it fades
    vec4 cloud_x, cloud_z;    // the clouds' level directions, and where their picture begins
    vec4 cloud_how;           // from the planet's middle; how far from one its shadow goes; how dark; are there any
    vec4 cloud_sun;           // towards the light their shadows are from: by day not quite the sun's
    mat4 last_views[2];       // the last frame's view and projection
    mat4 carried_views[2];    // the same for what goes along with the player's ship: from where it is now
    vec4 glow_how;            // is there a last frame's glow; and its picture of what is near; a number that changes with each frame; how near that is that goes along (0: nothing does)
    vec4 sea_lost, sea_sent, sea_dims; // of the sea, per meter: what gets lost, what is sent back, how daylight fades with the depth; w: shares of the light from the ground below
    vec4 sea_how;             // is there one; how many meters the picture of its caustics is wide (0: there is none); the sun's height as seen from in it
    vec4 sea_glows;           // what it shines by itself, per meter
    vec4 sea_x, sea_z;        // two ways along it, and where its waves' picture begins
    vec4 air_at;              // where this picture begins, one over its size: pixels
    vec4 dots_now, dots_how;  // dither.glsl: what this frame adds to each of the four; blue noise; how far the slope is moved; what is added for what comes or goes
};
#if defined(AT_CORNERS) && !defined(COMPUTED)
float free_above(vec3 at) { // how much is free there, from the last frame (render/nook.h)
    if (glow_how.y == 0.0) return 1.0;
    const vec3 away = at - eye.xyz;
    const vec4 p = (dot(away, away) < glow_how.w ? carried_views[EYE] : last_view) * vec4(at, 1.0);
    const vec2 uv = vec2(p.x, -p.y) / max(p.w, 1e-3) * 0.5 + 0.5;
    if (p.w <= 0.0 || uv != clamp(uv, 0.0, 1.0)) return 1.0;
    const vec2 n = textureLod(near_map, SEEN_AT(uv), 0.0).rg;
    return mix(n.r, 1.0, clamp(4.0 - 5.0 * p.w / max(n.g, 1e-3), 0.0, 1.0)); // (not where what was seen there is farther off)
}
#endif
H3 linear(H3 c) { return c * (c * (c * 0.305306011 + 0.682171111) + 0.012522878); }
H3 wide(H3 c) { return c * mat3(0.613097, 0.339523, 0.047379, 0.070194, 0.916354, 0.013452, 0.020616, 0.109570, 0.869815); }
#if !defined(AT_CORNERS) || defined(COMPUTED)
H4 sky(vec3 d) { // a: how much of what is behind the air it covers
    const float high = dot(d, up.xyz);
    const vec3 flat_ = d - up.xyz * high;
    return textureLod(sky_map, vec2(dot(flat_, forward.xyz) / max(length(flat_), 1e-4), sign(high) * sqrt(abs(high))) * 0.5 + 0.5, 0.0);
}
#endif
// How far along `d` the sea's surface is, from above or from in it; or less than 0.
float way_to_sea(vec3 d) {
    const float h = sea_how.w, middle = dot(d, normalize(eye.xyz - planet.xyz)) * (planet.w + h), meets = middle * middle - h * (2.0 * planet.w + h);
    if (meets < 0.0 || (h >= 0.0 && middle >= 0.0)) return -1.0;
    return h >= 0.0 ? -middle - sqrt(meets) : sqrt(meets) - middle;
}
H1 table_share(vec3 at) { // how much of table_over's own share counts there: the game mixes it in with the distance, and what is seen through the sea's surface is as far as that
    float far = distance(at, eye.xyz);
    if (SEA) {
#ifdef IN_AIR
        const float high = distance(at, planet.xyz) - planet.w;
        if (high * sea_how.w < 0.0) far *= sea_how.w / (sea_how.w - high);
#else
        const float way = way_to_sea((at - eye.xyz) / max(far, 1e-3));
        if (way >= 0.0) far = min(far, way);
#endif
    }
    return clamp(tables.z * far, 0.0, 1.0);
}
// Light that comes `way` meters through the sea, the eye's side of it `deep` below the surface, looking down by `down`, where the sea's ground is `ground` below it: what is sent towards the eye on that way.
vec3 sea_color(float way, float deep, float down, float ground) {
    const vec3 l = forward.w > 0.5 ? vec3(0.5) : max(sun_color.rgb * (3.14159265 * 0.9), 0.5), k = sea_lost.rgb; // (the sun's: none of the light at night)
    const float passed = way + deep / sea_how.z, c = clamp(dot(normalize(eye.xyz - planet.xyz), sun.xyz) * down, 0.0, 1.0);
    const vec3 from_sun = l * (0.0286 * pow(1.64 - 1.6 * c, -1.5)) * (1.0 - exp(-k * passed)) / (k * passed) * way;
    const vec3 r = k + sea_dims.rgb * max(down, 0.1), all_ = l * (1.0 - exp(-r * way)) / (r * 12.5663706) * (1.0 + vec3(sea_sent.w, sea_dims.w, sea_lost.w) * exp(-2.0 * sea_dims.rgb * max(ground, 0.01)));
    return sea_sent.rgb * (from_sun + all_) + sea_glows.rgb * ((1.0 - exp(-k * way)) / k);
}
void through_sea(vec3 at, out vec3 left, out vec3 sent_) { // how much of the light from there gets to the eye, and what comes on the way
    left = vec3(1.0), sent_ = vec3(0.0);
    const float high = distance(at, planet.xyz) - planet.w, from = sea_how.w; // (meters above it)
    if (sea_how.x <= 0.0 || (high >= 0.0 && from >= 0.0)) return;
    const float d = distance(at, eye.xyz), way = d * (high < 0.0 && from < 0.0 ? 1.0 : min(high, from) / (min(high, from) - max(high, from)));
    left = exp(-sea_lost.rgb * way), sent_ = sea_color(min(way, 100.0), max(-from, 0.0), abs(high - from) / max(d, 1e-3), max(-high, 0.0));
}
#ifndef AT_CORNERS
// The game's last passes: from light to a logarithm (ACEScct), through its tables, and to what a display shows.
H3 toned(H3 c) { // before the glow is added (Hable's curve; the film has it once more)
    c = clamp(c, 0.0, 60.0); // (from 2.6 on it is 1)
    return clamp(c * (0.2126667 * c + 0.02) / (c * (0.22 * c + 0.3) + 0.06) * 2.49283, 0.0, 1.0);
}
const float kDark = 0.0729055, kBright = 0.77; // what the film has, of the logarithm
#ifndef LEAN
vec3 developed(vec3 c, float share) { // from the logarithm on
    if (tables.y > 0.0) {
        const vec3 at = c * (32.0 / 33.0) + 0.5 / 33.0;
        c = textureLod(table, at, 0.0).rgb;
        if (tables.x * share > 0.0) c = mix(c, textureLod(table_over, at, 0.0).rgb, tables.x * share);
    }
    return textureLod(film, (c - kDark) / (kBright - kDark) * (47.0 / 48.0) + 0.5 / 48.0, 0.0).rgb;
}
#endif
H3 shown(H3 c, H1 share) {
    c = max(c, 0.0);
#if !defined(LEAN) || defined(RAW)
    if (tables.w > 0.0) return c; // (NMS_RAW: the light as it is before the color tables)
#endif
    c = mix((log2(max(c, 1e-3)) + 9.72) / 17.52, c * 10.5402377 + 0.0729055, lessThanEqual(c, vec3(0.0078125)));
#ifdef LEAN // (`table` has four of them above one another, from right here to far off: bake.frag. The film bends, so that a mix of only the first and the last is another color)
    vec3 at = clamp((c - kDark) / (kBright - kDark), 0.0, 1.0) * (47.0 / 48.0) + 0.5 / 48.0;
    at.z *= 0.25;
    if (share > 0.997) return textureLod(table, vec3(at.xy, at.z + 0.75), 0.0).rgb;
    const H1 of = share * 3.0, first = min(floor(of), 2.0);
    at.z += first * 0.25;
    return mix(textureLod(table, at, 0.0).rgb, textureLod(table, vec3(at.xy, at.z + 0.25), 0.0).rgb, of - first);
#else
    return developed(c, share);
#endif
}
H3 shown(H3 c) { return shown(c, 1.0); }
// The light of a surface as the picture's color; what of it glows. `shines`: 0..1, how much it is a light itself.
void glows(H3 c, H1 shines) {
    c = any(isnan(c)) ? vec3(0.0) : clamp(c, 0.0, 256.0); // (one bad pixel would stay in the glow, and spread, from frame to frame)
    const H1 from = min(0.9, 1.0 - clamp(shines, 0.0, 1.0)), most = max(c.r, max(c.g, c.b));
    c /= max(most, 1e-3);
    o_bright = vec4(most <= from ? vec3(0.0) : c * (1.85 * sqrt(most - from) * inversesqrt(dot(c, c))), 1.0);
}
float surface_code(vec3 n, float thin) { // (as occlusion.frag reads it: a half's normal numbers, 8 x 87 x 87 of them)
    n /= abs(n.x) + abs(n.y) + abs(n.z);
    const vec2 o = n.z >= 0.0 ? n.xy : (1.0 - abs(n.yx)) * vec2(n.x >= 0.0 ? 1.0 : -1.0, n.y >= 0.0 ? 1.0 : -1.0);
    const uvec2 k = uvec2(clamp(o * 0.5 + 0.5, 0.0, 1.0) * 86.0 + 0.5);
    const uint code = (uint(clamp(thin, 0.0, 1.0) * 7.0 + 0.5) * 87u + k.y) * 87u + k.x;
    return unpackHalf2x16(code % 30720u + 1024u + (code / 30720u << 15)).x;
}
vec4 last_place(vec3 at) { const vec3 away = at - eye.xyz; return (dot(away, away) < glow_how.w ? carried_views[EYE] : last_view) * vec4(at, 1.0); } // on the last frame's picture
H3 seen(H3 c, vec3 at, H1 shines, H1 share) {
#ifndef LEAN
    o_surface = 0.0;
#endif
    if (any(isnan(c))) c = vec3(0.0);
    glows(c, shines);
    c = toned(c);
    if (glow_how.x > 0.0) {
        const vec4 p = last_place(at);
        c += textureLod(glow, SEEN_AT(vec2(p.x, -p.y) / max(p.w, 1e-3) * 0.5 + 0.5), 0.0).rgb;
    }
    return shown(c, share);
}
H3 seen(H3 c, vec3 at, H1 shines) { return seen(c, at, shines, table_share(at)); }
#endif
H3 mirror(H3 d, H1 rough) { // what comes from round `d`, the wider the rougher
    const H1 level = clamp(rough, 0.0, 1.0) * 4.0, k = min(floor(level), 3.0);
    const H3 o = vec3(dot(d, cross(up.xyz, forward.xyz)), dot(d, forward.xyz), dot(d, up.xyz));
    H2 p = o.xy / (abs(o.x) + abs(o.y) + abs(o.z));
    if (o.z < 0.0) p = (1.0 - abs(p.yx)) * vec2(p.x < 0.0 ? -1.0 : 1.0, p.y < 0.0 ? -1.0 : 1.0);
    p = clamp((p * 0.5 + 0.5) * 24.0, 0.5, 23.5);
#ifdef LEAN
    return textureLod(mirrored, vec2(p.x / 24.0, (p.y + floor(level + 0.5) * 24.0) / 120.0), 0.0).rgb;
#endif
    return mix(textureLod(mirrored, vec2(p.x / 24.0, (p.y + k * 24.0) / 120.0), 0.0).rgb, textureLod(mirrored, vec2(p.x / 24.0, (p.y + k * 24.0 + 24.0) / 120.0), 0.0).rgb, level - k);
}
// How much of the light from above gets down to `at` in the sea: the sun's along its way, and what comes from all sides.
void under_sea(vec3 at, out H3 of_sun, out H3 of_all) {
#if defined(DRY)
    of_sun = of_all = vec3(1.0);
#else
    const float deep = sea_how.x > 0.0 ? max(planet.w - distance(at, planet.xyz), 0.0) : 0.0;
    of_sun = exp(-sea_lost.rgb * (deep / max(sea_how.z, 0.1))), of_all = exp(-sea_dims.rgb * deep);
#if defined(LEAN) && !defined(COMPUTED)
    if (deep > 0.0 && sea_how.y > 0.0) { // (by where the sun's way down to it meets the surface)
        const vec3 p = at - planet.xyz + sun.xyz * (deep * 0.75 / max(sea_how.z, 0.1));
        const vec2 on = (vec2(dot(p, sea_x.xyz), dot(p, sea_z.xyz)) + vec2(sea_x.w, sea_z.w)) / sea_how.y;
        const float full = clamp(deep + 0.15, 0.0, 1.0);
        of_sun *= mix(vec3(1.0), textureLod(caustics, on, log2(max(distance(at, eye.xyz) * 0.6 / sea_how.y, 1.0))).rgb, full * full);
    }
#endif
#endif
}
// What a sea with even waves mirrors, seen from above along `d`: its light, a: its share. In sea.frag the waves that can be seen come on top of this.
vec4 sea_mirrors(vec3 d, vec3 upward) {
    const float high = dot(d, upward), nv = sqrt(high * high + 0.0365);
    const vec3 back = normalize(d + upward * (max(0.27, -high) - high));
    return vec4(mirror(back, 0.25), 0.02 + 0.98 * pow(1.0 - min(nv, 1.0), 5.0));
}
#ifndef AT_CORNERS
// The same for what is beyond all ground, the sky or where the game leaves the sea's own ground out: `d` from the eye.
vec3 sky_through_sea(vec3 c, vec3 d) {
    if (sea_how.x <= 0.0) return c;
    const float h = sea_how.w, b = dot(d, normalize(eye.xyz - planet.xyz)), way = way_to_sea(d);
    if (way < 0.0) return c;
    if (h >= 0.0) {
        const vec4 m = sea_mirrors(d, normalize(eye.xyz + d * way - planet.xyz));
        return mix(sea_color(100.0, 0.0, -b, 100.0), m.rgb, m.a);
    }
    return c * exp(-sea_lost.rgb * way) + sea_color(min(way, 100.0), -h, abs(b), 100.0); // (downwards to its other side, as good as without end)
}
#endif
#if !defined(AT_CORNERS) || defined(COMPUTED)
H4 air_before(vec3 at) { // the air between the eye and there: what it adds, and how much gets through
    const vec3 to = at - eye.xyz;
    const float d = length(to), high = distance(at, planet.xyz) - planet.w;
    const vec4 thick = d * vec4(fog.x, fog.z, low.x, low_color.w);
    const H4 a = 1.0 - exp(-thick * thick - vec4(0.0, 0.0, low.yy));
    const H1 near_ground = clamp(clamp(1.0 - abs(high / max(low.z, 1e-3)), 0.0, 1.0) * low.w * a.z, 0.0, 1.0);
    H3 haze = mix(fog_color.rgb, sky(to / max(d, 1e-3)).rgb, min(a.y, fog.w));
    haze = mix(haze, low_color.rgb, clamp(near_ground - a.w, 0.0, 1.0));
    const H1 share = max(min(a.x, fog.y), near_ground);
    return vec4(haze * share, 1.0 - share);
}
#endif
// Where in air.comp's picture a pixel and a distance are: its cells lie closer together near by. Of each eye: the air by how far off it is; and for each color what the sea adds and what it lets through, by how far
// the way goes through it.
const float kAirSlices = 32.0, kAirWide = 32.0;
float air_slice(float d) { return log2(1.0 + d) / 14.0; } // (to 16 km)
#ifdef IN_AIR
H4 of_air(float which, float d) {
    const vec2 uv = (gl_FragCoord.xy - air_at.xy) * air_at.zw;
    return textureLod(air_map, vec3((float(EYE * 3) + which + clamp(uv.x, 0.5 / kAirWide, 1.0 - 0.5 / kAirWide)) / 6.0, uv.y, air_slice(d) * (1.0 - 1.0 / kAirSlices) + 0.5 / kAirSlices), 0.0);
}
#endif
#ifndef AT_CORNERS
H3 hazed(H3 c, vec3 at) {
#ifdef IN_AIR
    const float d = distance(at, eye.xyz);
    const H4 air = of_air(0.0, d);
    c = c * air.a + air.rgb;
    if (SEA) {
        const float high = distance(at, planet.xyz) - planet.w, from = sea_how.w;
        if (high < 0.0 || from < 0.0) {
            const float way = d * (high < 0.0 && from < 0.0 ? 1.0 : min(high, from) / (min(high, from) - max(high, from)));
            c = c * of_air(2.0, way).rgb + of_air(1.0, way).rgb;
        }
    }
    return c;
#else
    const H4 air = air_before(at);
    c = c * air.a + air.rgb;
    const float high = distance(at, planet.xyz) - planet.w;
    if (SEA && (high < 0.0 || sea_how.w < 0.0)) {
        const vec3 to = at - eye.xyz;
        const float d = length(to);
        vec3 left, sent_;
        through_sea(at, left, sent_);
        c = c * left + sent_;
        if (sea_how.w >= 0.0) {
            const float way = d * sea_how.w / (sea_how.w - high);
            const vec4 m = sea_mirrors(to / max(d, 1e-3), normalize(eye.xyz + to * (way / max(d, 1e-3)) - planet.xyz));
            c = mix(c, m.rgb, m.a);
        }
    }
    return c;
#endif
}
#endif
#ifndef COMPUTED
H1 under_clouds(vec3 at) { // how much of the sun comes past them: where the way to it meets the middle of their layer
    if (cloud_how.w == 0.0) return 1.0;
    const vec3 p = at - planet.xyz;
    const float b = dot(p, cloud_sun.xyz), below = cloud_how.x * cloud_how.x - dot(p, p);
    if (below <= 0.0) return 1.0;
    const float far = sqrt(b * b + below) - b, level = sqrt(below);
    if (far > level * 2.0) return 1.0;
    const vec3 q = p + cloud_sun.xyz * far;
    const float free = textureLod(cloud_cover, vec3(vec2(dot(q, cloud_x.xyz), dot(q, cloud_z.xyz)) * 8e-5 + vec2(cloud_x.w, cloud_z.w), 0.0), ceil(5.0 * min(far / level, 1.0))).r * 2.0 - 1.0;
    return 1.0 - sqrt(0.3 * clamp(((1.0 - clamp(free - cloud_how.y, 0.0, 1.0)) * cloud_how.z - 0.9) * 10.0, 0.0, 1.0));
}
H1 sunlit(vec3 at, H3 n) { // 0 in the shadow
    if (shadow_how.x == 0.0) return 1.0;
    for (int k = 0; k < 3; k++) {
        // (Off the surface by about a texel, by how slanted the light is on it: else it would shade itself.)
        const float texel = shadow_how.y / length(vec3(shadow[k][0][0], shadow[k][1][0], shadow[k][2][0]));
        vec3 p = (shadow[k] * vec4(at + n * (texel * (1.0 + 1.5 * (1.0 - abs(dot(n, sun.xyz))))), 1.0)).xyz;
        p.z = min(p.z, 1.0); // (past the square's far side: what is in it still casts there, and where nothing is, it is light)
        const vec2 edge = min(p.xy, 1.0 - p.xy);
        if (min(edge.x, edge.y) < shadow_how.y * 2.5) continue;
#ifdef LEAN // (four samples, blended)
        const float s = textureGrad(shadows, vec4(p.xy, float(k), p.z - 0.0002), vec2(0.0), vec2(0.0));
#else
        // A tent three texels wide, of four samples that are each blended from four.
        const vec2 t = p.xy / shadow_how.y + 0.5, c = floor(t), f = t - c;
        const vec2 wa = 3.0 - 2.0 * f, wb = 1.0 + 2.0 * f, a = (2.0 - f) / wa - 1.5, b = f / wb + 0.5;
        const vec4 u = vec4((c + a) * shadow_how.y, (c + b) * shadow_how.y);
        const float z = p.z - 0.0002;
        const float s = (texture(shadows, vec4(u.xy, float(k), z)) * wa.x * wa.y + texture(shadows, vec4(u.zy, float(k), z)) * wb.x * wa.y
                       + texture(shadows, vec4(u.xw, float(k), z)) * wa.x * wb.y + texture(shadows, vec4(u.zw, float(k), z)) * wb.x * wb.y) / 16.0;
#endif
        return k < 2 ? s : mix(s, 1.0, clamp((distance(at, eye.xyz) / shadow_how.z - 1.0) * shadow_how.w + 1.0, 0.0, 1.0));
    }
    return 1.0;
}
#ifdef LAMPS
layout(set = 2, binding = 9) uniform OF_EYES near_map; // the engine's render/occlusion.h; LEAN: render/nook.h
#ifdef LEAN
float free_above(vec3 at) { // how much is free there, from the last frame (render/nook.h)
    if (glow_how.y == 0.0) return 1.0;
    const vec4 p = last_place(at);
    const vec2 uv = vec2(p.x, -p.y) / max(p.w, 1e-3) * 0.5 + 0.5;
    if (p.w <= 0.0 || uv != clamp(uv, 0.0, 1.0)) return 1.0;
    const vec2 n = textureLod(near_map, SEEN_AT(uv), 0.0).rg;
    return mix(n.r, 1.0, clamp(4.0 - 5.0 * p.w / max(n.g, 1e-3), 0.0, 1.0)); // (not where what was seen there is farther off)
}
#endif
H1 through = 0.0; // how much light the surface lets through
H1 foot = 1.0;    // LEAN: how much of what is round it is free, by render/nook.h
// How much of what is round a place is free, and how much of the sun something close keeps away: from the last frame, where it saw the same.
H2 close_by(vec3 at, inout H3 open_to) { // open_to: from the surface's direction to where what is free lies
#ifdef LEAN // (the engine's cost a Quest 3 2 ms of 29)
    return vec2(foot, 0.0);
#else
    if (glow_how.y == 0.0) return vec2(1.0, 0.0);
    const vec4 p = last_place(at);
    const vec2 uv = vec2(p.x, -p.y) / max(p.w, 1e-3) * 0.5 + 0.5;
    if (p.w <= 0.0 || uv != clamp(uv, 0.0, 1.0)) return vec2(1.0, 0.0);
    const vec2 t = uv * vec2(textureSize(near_map, 0).xy) - 0.5, f = fract(t);
    const vec4 far = textureGather(near_map, SEEN_AT(uv), 2), codes = textureGather(near_map, SEEN_AT(uv), 3);
    const vec4 w = vec4((1.0 - f.x) * f.y, f.x * f.y, f.x * (1.0 - f.y), (1.0 - f.x) * (1.0 - f.y)) * max(1.0 - abs(far / p.w - 1.0) * 25.0, 0.0) + vec4(1e-5) * step(abs(far / p.w - 1.0), vec4(0.1));
    const float all = dot(w, vec4(1.0));
    const vec2 a = w.x > w.y ? vec2(w.x, codes.x) : vec2(w.y, codes.y), b = w.z > w.w ? vec2(w.z, codes.z) : vec2(w.w, codes.w), best = a.x > b.x ? a : b;
    if (best.x > 0.0 && best.y > 0.0) {
        const uint code = packHalf2x16(vec2(best.y, 0.0)) - 1024u;
        const vec2 o = vec2(code % 87u, code / 87u % 87u) / 43.0 - 1.0;
        const float z = 1.0 - abs(o.x) - abs(o.y);
        open_to = normalize(vec3(z >= 0.0 ? o : (1.0 - abs(o.yx)) * vec2(o.x >= 0.0 ? 1.0 : -1.0, o.y >= 0.0 ? 1.0 : -1.0), z));
    }
    return all <= 0.0 ? vec2(1.0, 0.0) : vec2(dot(textureGather(near_map, SEEN_AT(uv), 0), w), dot(textureGather(near_map, SEEN_AT(uv), 1), w)) / all;
#endif
}
#include "lamps.glsl"
uint layers = 15u;            // of the surface
#endif
// What a surface sends to the eye of light from `from`, without its strength.
H3 sent(H3 n, H3 to, H3 from, H1 facing, H1 nv, H1 a2, H3 body, H3 first) {
    const H3 h = normalize(to + from);
    const H1 nh = clamp(dot(n, h), 0.0, 1.0);
#ifdef LEAN // (the same by the sine: one less the cosine squared has too few bits left where it counts)
    const H3 aside = cross(n, h);
    const H1 narrow = sqrt(a2), k = narrow / (dot(aside, aside) + nh * nh * a2), d = k * k;
#else
    const float e = (nh * a2 - nh) * nh + 1.0, d = a2 / (e * e); // (over pi is in the light's color)
#endif
    const H1 v = 0.5 / max(facing * sqrt(nv * nv * (1.0 - a2) + a2) + nv * sqrt(facing * facing * (1.0 - a2) + a2), 1e-4);
    return (body + (first + (1.0 - first) * pow(1.0 - clamp(dot(to, h), 0.0, 1.0), 5.0)) * min(d * v, 64.0)) * facing;
}
// `color`: Rec. 709's, linear. `how`: rough, metal, how much it mirrors (0.5: 4%), how much it glows
H3 all_round(H3 n, H1 soft) { // what falls on a surface from there; softer for what lets light through. (The game makes this from small, blurred copies of its picture: less changes with the direction than would; as measured.)
    const H4 m = vec4(n * (0.8 - 0.1 * soft), 1.0);
    const H1 h = dot(n, up.xyz);
    return max(vec3(dot(ambient[0], m), dot(ambient[1], m), dot(ambient[2], m)) + upright.rgb * ((1.5 * h * h - 0.5) * (0.47 - 0.24 * soft)), 0.0);
}
H1 angle(H1 c) { return sqrt(1.0 - c) * (1.57079637 - 0.156582698 * c); } // acos, about, from 0 to 1
H1 shining(H1 glow_) { glow_ = clamp(glow_, 0.0, 4.0); return glow_ * mix(1.0, sqrt(glow_), clamp(glow_ - 1.0, 0.0, 1.0)); }
#ifndef AT_CORNERS
H3 light_of(H3 color, H3 n, vec3 at, H4 how) {
#if defined(LAMPS) && defined(LEAN) && !defined(DARK)
    const H3 from_lamps = of_lamps(n, at); // (first, while little else is held)
#endif
    const H1 facing = max(dot(n, sun.xyz), 0.0), high = dot(n, up.xyz) * 0.5 + 0.5;
    const H3 c = wide(color), body = c * (1.0 - how.y), first = mix(vec3(0.16 * how.z * how.z), c, how.y), to = normalize(eye.xyz - at);
#ifdef LEAN
    const H1 rough = clamp(how.x, 0.1, 1.0), a2 = rough * rough * rough * rough, nv = clamp(dot(n, to), 1e-3, 1.0);
#else
    const float rough = clamp(how.x, 0.05, 1.0), a2 = rough * rough * rough * rough, nv = clamp(dot(n, to), 1e-3, 1.0);
#endif
    // How much of what is all round a rough surface mirrors: at its edges, and all of it if it were a mirror (fits by tools/render/fit_gloss.py).
    const H1 edge = exp2(0.2321 + rough * (-4.1838 - 1.9598 * rough + 5.4559 * nv) + nv * (-5.3273 - 8.2179 * nv));
    const H1 whole = 1.0021 + rough * (-0.3349 + 0.1115 * rough + nv * (0.6244 - 1.2142 * rough)) + 0.0072 * nv;
    const H3 sent_back = first * (whole - edge) + edge, gloss = mirror(reflect(-to, n), rough) * sent_back;
    const H1 sides = mix(1.0, pow(1.0 - high, 4.0) + high * high, 0.625); // (less from the side, as the game has it)
    const H3 kept_in = (1.0 - sent_back) * sides;
#ifdef LAMPS
    H3 open_to = n;
    const H2 close = close_by(at, open_to);
    // (Bright things light what is hidden between them, too.)
    H3 sun_there, all_there;
    under_sea(at, sun_there, all_there);
    H3 light_ = body * all_round(open_to, through) * kept_in * (close.x / (1.0 - body * (1.0 - close.x))) + gloss * (sides * mix(1.0, close.x, smoothstep(0.05, 0.25, rough)));
    const H1 wraps = through / 3.0, k_ = 1.0 / (1.0 + wraps), nl = dot(n, sun.xyz);
    const H1 free = clamp(close.x * 1.1111, 0.0, 1.0);
    const H1 cone_ = 1.0 - clamp((angle(clamp(nl, 0.0, 1.0)) - angle(sqrt(1.0 - free))) * 1.10184, 0.0, 1.0); // the sun near the edge of what is free
    H3 behind = vec3(0.0);
    if (through > 0.0) { // what goes through, by its color: a fit of the light in skin and leaves
        const H3 e = c - 0.8, s = -(1.9 - c + 3.5 * e * e) * (0.75 * (1.0 - through * through) + 0.03125);
        behind = body * (exp(s) + 3.0 * exp(s / 3.0)) * (0.25 * clamp(through * 16.0, 0.0, 1.0));
        light_ += behind * all_round(-normalize(to + n * 0.25), through) * sides;
    }
    light_ *= all_there;
    if (nl + wraps > 0.0 || through > 0.0) {
        vec3 from_ = at;
#ifndef LEAN
        if (through > 0.0) { // its shadow is taken from further in, more so against the sun
            const float noise = fract(52.9829189 * fract(dot(gl_FragCoord.xy + glow_how.z * 5.588238, vec2(0.06711056, 0.00583715))));
            from_ += normalize(sun.xyz * 0.5 - to - n * 0.25) * (through * 4.0 * noise * clamp(0.25 - dot(sun.xyz, to), 0.0, 1.0));
        }
#endif
        const H3 plain = body * clamp((nl + wraps) * k_ * k_, 0.0, 1.0), shine = facing > 0.0 ? sent(n, to, sun.xyz, facing, nv, a2, vec3(0.0), first) : vec3(0.0);
        const H1 open_ = min(sunlit(from_, n), 1.0 - close.y * (1.0 - 0.5 * through));
        light_ += sun_color.rgb * sun_there * ((plain + shine) * cone_ + behind * clamp(-dot(normalize(to + n * 0.25), sun.xyz), 0.0, 1.0)) * (open_ * under_clouds(at));
    }
#else
    H3 sun_there, all_there;
    under_sea(at, sun_there, all_there);
    H3 light_ = (body * all_round(n, 0.0) * kept_in + gloss * sides) * all_there;
    if (facing > 0.0) light_ += sun_color.rgb * sun_there * sent(n, to, sun.xyz, facing, nv, a2, body, first) * (sunlit(at, n) * under_clouds(at));
#endif
#if defined(LAMPS) && defined(LEAN) && !defined(DARK)
    light_ += from_lamps * body;
#elif defined(LAMPS) && !defined(LEAN)
    for (uint left = lamps_at(at); left != 0u; left &= left - 1u) {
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
    return hazed(light_, at);
}
H3 lit(H3 color, H3 n, vec3 at, H4 how) {
    const H3 c = seen(light_of(color, n, at, how), at, sqrt(max(how.w, 0.0) * 0.25));
#if defined(LAMPS) && !defined(LEAN)
    o_surface = surface_code(n, through);
#endif
    return c;
}
// What light adds to the picture, laid over what is not known here: taken to be a ground of middling brightness under the light there is. (Over
// black it would come out too bright, and in another hue: the game adds it before its last passes.)
vec3 laid_over(vec3 c, float share) {
    vec3 under = 0.2 * (all_round(up.xyz, 0.0) + sun_color.rgb * max(dot(sun.xyz, up.xyz), 0.0));
    const float most = max(under.r, max(under.g, under.b));
    under *= most * most / (most * most + 0.06); // (at night most of what is behind a light is darker than open ground, and with too much here a red one turns purple)
    return max(shown(toned(under + c), share) - shown(toned(under), share), 0.0);
}
// The alpha of what does so, for a pipeline that keeps the least: the square root of the depth of what is behind, below 0, by which the upscaler (shaders/temporal.frag) knows not to trust its history.
float laid_depth(vec3 c, float behind) { return max(c.r, max(c.g, c.b)) > 0.02 ? -max(sqrt(behind), 1e-4) : 6e4; }
#endif
#endif
