#version 450
#extension GL_GOOGLE_include_directive : require
#include "eyes.glsl"
// A line of some pixels' width between two places.
layout(set = 1, binding = 0) uniform Frame { mat4 view_projs[2]; };
layout(set = 1, binding = 1) uniform Path { vec4 from, to, colors[2]; }; // from.w: half its width, of half the picture's height; to.w: the picture's height over its width
layout(location = 0) out vec2 v_uv;
layout(location = 1) out vec4 v_color;
void main() {
    const int k = gl_VertexIndex % 6;
    const bool last = k == 1 || k >= 4;
    const float side = k == 2 || k == 3 || k == 4 ? 1.0 : -1.0;
    vec4 a = view_projs[EYE] * vec4(from.xyz, 1.0), b = view_projs[EYE] * vec4(to.xyz, 1.0);
    const float least = 1e-3; // (an end behind the eye: where the line passes it)
    if (a.w < least && b.w < least) { gl_Position = vec4(0.0, 0.0, 2.0, 1.0), v_uv = vec2(0.0), v_color = vec4(0.0); return; }
    if (a.w < least) a = mix(b, a, (b.w - least) / (b.w - a.w)); else if (b.w < least) b = mix(a, b, (a.w - least) / (a.w - b.w));
    vec2 along = (b.xy / b.w - a.xy / a.w) * vec2(1.0, to.w);
    along /= max(length(along), 1e-6);
    vec4 p = last ? b : a;
    p.xy += vec2(-along.y * to.w, along.x) * (side * from.w * p.w);
    gl_Position = p, v_uv = vec2(0.0, side * 0.5 + 0.5), v_color = colors[last ? 1 : 0];
}
