#version 450
layout(location = 0) out vec2 v_at;
void main() {
    v_at = vec2(gl_VertexIndex == 1 ? 3.0 : -1.0, gl_VertexIndex == 2 ? 3.0 : -1.0) * 1.0;
    gl_Position = vec4(v_at.x, -v_at.y, 0.0, 1.0); // (so that a place in the map is v_at / 2 + 1/2)
}
