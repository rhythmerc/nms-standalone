#version 450
// A piece of a planet's ground: no indices, no texture coordinates; each corner says which tiles it is of.
layout(location = 0) in vec4 a_place;
layout(location = 1) in vec4 a_tile; // two tiles, which of them is meant, and below 0 for water
layout(location = 2) in vec4 a_normal; // octahedral, in zw
layout(set = 1, binding = 0) uniform Frame { mat4 view_proj; vec4 eye; };
layout(set = 1, binding = 1) uniform Object { mat4 world; };
layout(location = 0) out vec3 v_world;
layout(location = 1) out vec3 v_normal;
layout(location = 2) flat out uint v_tile;
void main() {
    const vec2 e = a_normal.zw;
    vec3 n = vec3(e, 1.0 - abs(e.x) - abs(e.y));
    if (n.z < 0.0) n.xy = (1.0 - abs(e.yx)) * vec2(e.x < 0.0 ? -1.0 : 1.0, e.y < 0.0 ? -1.0 : 1.0);
    v_world = a_place.xyz + world[3].xyz, v_normal = n;
    v_tile = uint(a_tile.z > 0.5 ? a_tile.y : a_tile.x) % 23u;
    gl_Position = view_proj * vec4(v_world, 1.0);
}
