#version 450
// The game's own finished picture of an eye, into one that encodes what is written to it (render.cpp): so its encoding is undone first.
layout(location = 0) in vec2 v_at;
layout(set = 2, binding = 0) uniform sampler2D from;
layout(set = 3, binding = 0) uniform Part { vec4 part; vec4 within; }; // of `from`; and the middle of its first and last pixel
layout(location = 0) out vec4 o_color;
void main() {
    const vec3 c = textureLod(from, clamp(part.xy + (v_at * 0.5 + 0.5) * part.zw, within.xy, within.zw), 0.0).rgb;
    o_color = vec4(mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), greaterThan(c, vec3(0.04045))), 1.0);
}
