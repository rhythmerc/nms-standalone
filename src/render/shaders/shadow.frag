#version 450
// What casts a shadow: only its depth counts, and the holes in it.
layout(location = 2) in vec4 v_uv;
layout(set = 2, binding = 0) uniform sampler2DArray color_map;
void main() { if (texture(color_map, vec3(v_uv.xy, 0.0)).a < 0.35) discard; }
