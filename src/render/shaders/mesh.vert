#version 450
// A mesh of the game's: its place and texture coordinates in one buffer, its packed normal in another.
layout(location = 0) in vec4 a_place;
layout(location = 1) in vec4 a_uv;
layout(location = 2) in uint a_frame; // the normal, octahedral, ten bits each; the tangent's angle above them
layout(set = 1, binding = 0) uniform Frame { mat4 view_proj; vec4 eye; };
layout(set = 1, binding = 1) uniform Object { mat4 world; };
layout(location = 0) out vec3 v_world;
layout(location = 1) out vec3 v_normal;
layout(location = 2) out vec4 v_uv;
void main() {
    const vec2 e = vec2(int(a_frame & 1023u) - 512, int(a_frame >> 10 & 1023u) - 512) / 511.0;
    vec3 n = vec3(e, 1.0 - abs(e.x) - abs(e.y));
    if (n.z < 0.0) n.xy = (1.0 - abs(e.yx)) * vec2(e.x >= 0.0 ? 1.0 : -1.0, e.y >= 0.0 ? 1.0 : -1.0);
    const vec4 at = world * vec4(a_place.xyz, 1.0);
    v_world = at.xyz, v_uv = a_uv;
    v_normal = mat3(world) * n; // (even scales only)
    gl_Position = view_proj * at;
}
