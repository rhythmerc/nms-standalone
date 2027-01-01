#version 450
// How high each of the ground's pictures is on the whole (ground_lean.glsl): of their smallest sizes, one a pixel.
layout(set = 2, binding = 0) uniform sampler2DArray tile_shapes;
layout(set = 2, binding = 1) uniform sampler2DArray substance_shapes;
layout(location = 0) out vec4 o_height;
void main() {
    const uint k = uint(gl_FragCoord.x);
    o_height = vec4(k < 16u ? textureLod(tile_shapes, vec3(0.5, 0.5, k), 16.0).z : textureLod(substance_shapes, vec3(0.5, 0.5, k & 15u), 16.0).z);
}
