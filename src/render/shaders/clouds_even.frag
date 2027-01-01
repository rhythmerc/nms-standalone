#version 450
// A whole map of the clouds (clouds.frag) as it is shown: without its noise, which is blue and so goes with the mean of 5 x 5 texels (1 4 6 4 1, both ways).
layout(set = 2, binding = 0) uniform sampler2D map;
layout(location = 0) out vec4 o_color;
void main() {
    const vec2 each = 1.0 / vec2(textureSize(map, 0)), at = gl_FragCoord.xy * each;
    o_color = vec4(0.0);
    for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) // (between two texels where both count)
        o_color += textureLod(map, at + vec2(x, y) * 1.2 * each, 0.0) * (x == 0 ? 0.375 : 0.3125) * (y == 0 ? 0.375 : 0.3125);
}
