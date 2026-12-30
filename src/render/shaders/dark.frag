#version 450
layout(location = 0) in vec2 v_uv;
layout(location = 1) flat in vec4 v_how;
layout(location = 2) in float v_there;
layout(set = 2, binding = 0) uniform sampler2DArray cloud;
layout(location = 0) out vec4 o_color;
void main() {
    const float there = v_there - 2.0 * distance(v_uv, vec2(0.5));
    if (there <= 0.0) discard;
    o_color = vec4(v_how.xxx * clamp(texture(cloud, vec3(v_uv + v_how.z, 0.0))[int(v_how.w)] * there * v_how.y, 0.0, 1.0), 0.0); // (taken off what is there)
}
