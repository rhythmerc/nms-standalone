#version 450
// A mesh of the game's: its place and texture coordinates in one buffer, its packed normal in another.
layout(location = 0) in vec4 a_place;
layout(location = 1) in vec4 a_uv;
layout(location = 2) in uint a_frame; // the normal, octahedral, ten bits each; the tangent's angle above them
layout(location = 3) in vec4 a_color;
#ifdef SKINNED
layout(location = 4) in uvec4 a_joints;
layout(location = 5) in vec4 a_weights;
layout(std430, set = 0, binding = 0) readonly buffer Bones { vec4 rows[]; };
#endif
layout(set = 1, binding = 0) uniform Frame { mat4 view_proj; vec4 eye; };
layout(set = 1, binding = 1) uniform Object { mat4 world; vec4 moved; uvec4 first; vec4 scales; }; // (the last three with MANY; scales: of the noise, for grass: first.x: where in `seen` this draw's begin)
#ifdef MANY // plants and rocks: one of many, which of them by the list the engine's compute job wrote
struct One { vec4 x, y, z; float bend, far, size, level; vec4 at; vec4 low, high; float levels[4]; uint more[12]; }; // x.w, y.w: how it leans on the ground's slope
layout(std430, set = 0, binding = 0) readonly buffer Which { One which[]; };
layout(std430, set = 0, binding = 1) readonly buffer Seen { uint seen[]; };
#endif
layout(location = 0) out vec3 v_world;
layout(location = 1) out vec3 v_normal;
layout(location = 2) out vec4 v_uv;
layout(location = 3) out vec4 v_color; // for grass, a: which of the ground's two colors
#ifdef MANY
float dice(vec3 c) { const uvec3 u = uvec3(ivec3(c)) * uvec3(1597334673u, 3812015801u, 2798796415u); return float((u.x ^ u.y ^ u.z) * 1597334673u >> 8) / 8388608.0 - 1.0; }
float noise(vec3 p) { // -1..1, smooth, about 1 wide
    const vec3 c = floor(p), t = smoothstep(0.0, 1.0, p - c);
    float s[4];
    for (int i = 0; i < 4; i++) { const vec3 o = c + vec3(0.0, i & 1, i >> 1); s[i] = mix(dice(o), dice(o + vec3(1.0, 0.0, 0.0)), t.x); }
    return mix(mix(s[0], s[1], t.y), mix(s[2], s[3], t.y), t.z);
}
#endif
void main() {
    const vec2 e = vec2(int(a_frame & 1023u) - 512, int(a_frame >> 10 & 1023u) - 512) / 511.0;
    vec3 n = vec3(e, 1.0 - abs(e.x) - abs(e.y));
    if (n.z < 0.0) n.xy = (1.0 - abs(e.yx)) * vec2(e.x >= 0.0 ? 1.0 : -1.0, e.y >= 0.0 ? 1.0 : -1.0);
#ifdef MANY
    const uint k = seen[first.x + gl_InstanceIndex] >> 12;
    const vec3 x = which[k].x.xyz, z = which[k].z.xyz;
    const mat4 place = mat4(vec4(x, 0.0), vec4(which[k].y.xyz + x * which[k].x.w + z * which[k].y.w, 0.0), vec4(z, 0.0), vec4(which[k].at.xyz + moved.xyz, 1.0)) * world;
#else
    const mat4 place = world;
#endif
    v_color = a_color;
#ifdef MANY
    if (scales.x > 0.0) v_color.a = smoothstep(0.0, 0.24, 0.62 - clamp((noise(which[k].at.xyz * scales.x * 8.0) + noise(which[k].at.xyz * scales.y * 8.0) * scales.z) * 0.5 + 0.5 + scales.w, 0.0, 1.0));
#endif
    vec3 here = a_place.xyz;
#ifdef SKINNED // first.x: where its bones begin
    mat3x4 bone = mat3x4(0.0);
    for (int i = 0; i < 4; i++) if (a_weights[i] > 0.001) { const uint r = first.x + a_joints[i] * 3; bone += mat3x4(rows[r], rows[r + 1], rows[r + 2]) * a_weights[i]; }
    here = vec4(here, 1.0) * bone, n = vec4(n, 0.0) * bone;
#endif
    const vec4 at = place * vec4(here, 1.0);
    v_world = at.xyz, v_uv = a_uv;
    v_normal = mat3(place) * n; // (even scales only)
    gl_Position = view_proj * at;
}
