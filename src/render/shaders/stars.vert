#version 450
#extension GL_GOOGLE_include_directive : require
#include "eyes.glsl"
// A square for each star, wider the brighter it is, as far away as can be.
layout(set = 1, binding = 0) uniform Frame { mat4 view_projs[2]; vec4 eyes[2]; };
#define view_proj view_projs[EYE]
#define eye eyes[EYE]
layout(set = 1, binding = 1) uniform Turn { mat4 turned; vec4 size; }; // size: of a square one wide, by the picture's height; how much smaller across; the least part of a pixel; the time
layout(location = 0) in vec3 at;    // seen from the middle
layout(location = 1) in vec4 color; // a: from 0 to 1, its own
layout(location = 2) in vec4 how;   // x: its size
layout(location = 0) out vec2 v_from;
layout(location = 1) out vec3 v_to;
layout(location = 2) flat out vec4 v_color; // a: how much of it is around the middle
layout(location = 3) flat out vec2 v_how;   // how wide the middle is; how it twinkles
void main() {
    const float a3 = color.a * color.a * color.a, a6 = a3 * a3, a12 = a6 * a6, halo = mix(0.1, 0.5, a12 * a12 * a12 * a12);
    const float wide_ = sqrt(halo * max(color.r, max(color.g, color.b)) * 0.2) * 0.5 * size.z + 0.15;
    const vec2 corner = vec2(gl_VertexIndex == 1 || gl_VertexIndex >= 4 ? 0.5 : -0.5, gl_VertexIndex == 2 || gl_VertexIndex == 3 || gl_VertexIndex == 4 ? 0.5 : -0.5) * wide_;
    v_from = corner;
    v_to = mat3(turned) * at;
    v_color = vec4(color.rgb * max(1.0, halo * 4.0), halo);
    v_how = vec2(mix(0.02851, 0.03101, a6), sin(color.a * (size.w * 2.0 + 33.0)) * 0.25 + 0.75);
    const vec4 p = view_proj * vec4(eye.xyz + normalize(v_to), 1.0);
    gl_Position = vec4(p.xy + corner * size.x * how.x / length(at) * vec2(size.y, 1.0), 0.0, p.w);
}
