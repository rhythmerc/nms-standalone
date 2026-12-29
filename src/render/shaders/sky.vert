#version 450
// The whole picture, as far away as can be.
layout(set = 1, binding = 0) uniform Frame { mat4 view_proj; vec4 eye; };
layout(set = 1, binding = 1) uniform Corners { vec4 middle, right, top; }; // directions through the picture's middle, and from there to its sides
layout(location = 0) out vec3 v_to;
void main() {
    const vec2 at = vec2(gl_VertexIndex == 1 ? 3.0 : -1.0, gl_VertexIndex == 2 ? 3.0 : -1.0);
    v_to = middle.xyz + right.xyz * at.x + top.xyz * at.y;
    gl_Position = vec4(at, 0.0, 1.0);
}
