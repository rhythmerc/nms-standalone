#version 450
#extension GL_GOOGLE_include_directive : require
#include "light.glsl"
layout(location = 0) in vec3 v_world;
layout(location = 1) in vec3 v_normal;
layout(location = 2) in vec4 v_uv;
layout(set = 2, binding = 0) uniform sampler2DArray color_map;
layout(set = 2, binding = 1) uniform sampler2DArray normal_map;
layout(set = 3, binding = 1) uniform Surface { vec4 tint; vec4 has; }; // has: a color map (2: in sRGB still), a normal map, holes
layout(location = 0) out vec4 o_color;
void main() {
    const vec3 uv = vec3(v_uv.xy, 0.0);
    vec4 t = has.x > 0.0 ? texture(color_map, uv) : vec4(1.0);
    if (has.x > 1.5) t.rgb = linear(t.rgb);
    if (has.z > 0.0 && t.a < 0.35) discard;
    vec3 n = normalize(gl_FrontFacing ? v_normal : -v_normal);
    if (has.y > 0.0) { // the picture's directions on the surface, from how both change over the screen: no tangents are needed
        const vec2 m = texture(normal_map, uv).xy * 2.0 - 1.0;
        const vec3 dx = dFdx(v_world), dy = dFdy(v_world);
        const vec2 ux = dFdx(v_uv.xy), uy = dFdy(v_uv.xy);
        const vec3 a = cross(dy, n), b = cross(n, dx), s = a * ux.x + b * uy.x, u = a * ux.y + b * uy.y;
        const float most = max(dot(s, s), dot(u, u));
        if (most > 0.0) n = normalize(n * sqrt(max(1.0 - dot(m, m), 0.01)) + (s * m.x + u * m.y) * inversesqrt(most));
    }
    o_color = vec4(lit(t.rgb * linear(tint.rgb), n, v_world), gl_FragCoord.z);
}
