// The lamps (scene/lamps.h), and what falls on a surface from them. Before it: `eye`.
layout(set = 3, binding = 2) uniform Lamps { // scene/lamps.h
    vec4 lamp_tile;           // from the picture's place to a tile's: times xy, plus zw
    vec4 lamp_at[32], lamp_along[32], lamp_color[32]; // and its reach; and its cone; over pi, and how it falls off | layers << 2
    uvec4 which[144];         // the lamps in each tile, bits
    uvec4 deep[14];           // and by how far from the eye: 14 / 3 steps for each doubling from 1 m on
};
uint own_lamps = ~0u;         // those that may reach what is drawn, bits
uint lamps_at(vec3 at) { // those that may reach a place
    const uvec2 tile = min(uvec2(max(gl_FragCoord.xy * lamp_tile.xy + lamp_tile.zw, 0.0)), uvec2(31u, 17u));
    const uint t = tile.y * 32u + tile.x;
    const uint d = min(uint(log2(max(distance(at, eye.xyz), 1.0)) * (14.0 / 3.0)), 55u);
    return which[t >> 2][t & 3u] & deep[d >> 2][d & 3u] & own_lamps;
}
mediump vec3 of_lamps(H3 n, vec3 at) { // what falls on a surface from them
    mediump vec3 sum = vec3(0.0);
    for (uint left = lamps_at(at); left != 0u; left &= left - 1u) {
        const int k = findLSB(left);
        const vec4 place = lamp_at[k];
        const H4 aimed = lamp_along[k];
        const H4 color = lamp_color[k];
        const vec3 way = place.xyz - at;
        const float d2 = dot(way, way), end = d2 / (place.w * place.w);
        const uint kind = uint(color.w);
        if (end >= 1.0) continue; // (own_lamps has none of other layers)
        const H3 from = way * inversesqrt(max(d2, 1e-6));
        const mediump float shines_on = dot(n, from), along = -dot(aimed.xyz, from), narrow = aimed.w;
        mediump float cone = narrow < -1.5 ? 1.0 : clamp((along - narrow) * 5.0, 0.0, 1.0);
        if (shines_on <= 0.0 || cone <= 0.0) continue;
        if (kind >= 64u) cone *= clamp(1.0 - 1.1 * sqrt(max(1.0 - along * along, 0.0) / (1.0 - narrow * narrow)), 0.0, 1.0);
        const float near = inversesqrt(d2 + 0.001), falls = (kind & 3u) == 0u ? 1.0 : (kind & 3u) == 1u ? near : (kind & 3u) == 2u ? near * sqrt(near) : near * near;
        const mediump float fades = 1.0 - pow(end, 8.0);
        sum += color.rgb * (falls * fades * fades * cone * shines_on);
    }
    return sum;
}
