#version 450
layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec4 v_color;
layout(set = 2, binding = 0) uniform sampler2DArray picture;
layout(location = 0) out vec4 o_color;
void main() { const vec4 c = texture(picture, vec3(v_uv, 0.0)) * v_color; o_color = vec4(c.rgb * clamp(c.a, 0.0, 1.0), 0.0); }
