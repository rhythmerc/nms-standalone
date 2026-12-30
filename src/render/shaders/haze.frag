#version 450
layout(location = 0) in vec2 v_uv;
layout(location = 1) flat in vec4 v_color;
layout(location = 2) in vec2 v_how;
layout(set = 2, binding = 0) uniform sampler2DArray spot;
layout(location = 0) out vec4 o_color;
void main() {
    const float a = texture(spot, vec3(v_uv, 0.0)).r * v_how.x - v_how.y;
    if (a <= 0.0) discard;
    o_color = vec4(v_color.rgb * (min(a, 1.0) * v_color.a), 0.0);
}
