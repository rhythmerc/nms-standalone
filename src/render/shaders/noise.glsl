// -1..1, smooth, about 1 wide
float dice(vec3 c) { const uvec3 u = uvec3(ivec3(c)) * uvec3(1597334673u, 3812015801u, 2798796415u); return float((u.x ^ u.y ^ u.z) * 1597334673u >> 8) / 8388608.0 - 1.0; }
float noise(vec3 p) {
    const vec3 c = floor(p), t = smoothstep(0.0, 1.0, p - c);
    float s[4];
    for (int i = 0; i < 4; i++) { const vec3 o = c + vec3(0.0, i & 1, i >> 1); s[i] = mix(dice(o), dice(o + vec3(1.0, 0.0, 0.0)), t.x); }
    return mix(mix(s[0], s[1], t.y), mix(s[2], s[3], t.y), t.z);
}
// Which of the ground's two kinds is at a place: 0 the first, 1 the second. `scales`: the planet's, for both layers, the second's share, how much of the first there is.
float second_kind(vec3 at, vec4 scales) { return 1.0 - clamp((noise(at * scales.x * 8.0) + noise(at * scales.y * 8.0) * scales.z) * 0.5 + 0.5 + scales.w, 0.0, 1.0); }
