#version 450
#extension GL_GOOGLE_include_directive : require
#define LAMPS
#include "light.glsl"
layout(location = 0) in vec3 v_world;
layout(location = 1) in vec3 v_normal;
layout(location = 2) in vec4 v_uv;
layout(location = 3) in vec4 v_color;
layout(set = 2, binding = 0) uniform sampler2DArray color_map;
layout(set = 2, binding = 1) uniform sampler2DArray normal_map;
layout(set = 2, binding = 9) uniform sampler2DArray masks; // rough, metal (or how much light goes through), glow
layout(set = 3, binding = 1) uniform Surface { vec4 tint; vec4 has; vec4 ground[2]; vec4 how; vec4 more; uvec4 lamps_on; }; // how: rough, mirrors, metal, glows; more.x: has masks; y: 1 is not lit, 2 is not lit and only added, 3 lets through; zw: how its picture moves in a second
                                                                                                        // // has: a color map, a normal map, holes; 1: vertex colors, 2: the ground's
void main() {
    const vec3 uv = vec3(v_uv.xy + fract(more.zw * eye.w), 0.0);
    vec4 t = has.x > 0.0 ? texture(color_map, uv) : vec4(1.0);
    if (has.z > 0.0 && t.a < 0.35) discard;
    if (more.y > 0.5 && has.z <= 0.0) { // lamps, signs and screens
        const vec4 c = t * vec4(linear(tint.rgb), tint.a) * (has.w > 0.5 ? v_color : vec4(1.0));
        const float a = clamp(c.a, 0.0, 1.0);
        const vec3 l = wide(c.rgb) * (1.0 + shining(how.w));
        if (more.y > 1.5 && more.y < 2.5) { // (added to what is shown: so without what the tables make of black)
            glows(l * a, 0.0);
            const vec3 s = max(shown(l * a) - shown(vec3(0.0)), 0.0);
            o_color = vec4(s, 0.0), o_bright.a = 0.0;
        } else o_color = vec4(seen(l, v_world, more.y > 2.5 ? 0.0 : 1.0) * a, a), o_bright *= a;
        return;
    }
    vec3 n = normalize(gl_FrontFacing ? v_normal : -v_normal);
    if (has.y > 0.0) { // the picture's directions on the surface, from how both change over the screen: no tangents are needed
        const vec2 m = texture(normal_map, uv).xy * 2.0 - 1.0;
        const vec3 dx = dFdx(v_world), dy = dFdy(v_world);
        const vec2 ux = dFdx(v_uv.xy), uy = dFdy(v_uv.xy);
        const vec3 a = cross(dy, n), b = cross(n, dx), s = a * ux.x + b * uy.x, u = a * ux.y + b * uy.y;
        const float most = max(dot(s, s), dot(u, u));
        if (most > 0.0) n = normalize(n * sqrt(max(1.0 - dot(m, m), 0.01)) + (s * m.x + u * m.y) * inversesqrt(most));
    }
    if (has.w > 1.5) t.rgb = linear(mix(ground[0].rgb, ground[1].rgb, v_color.a) * mix(1.0, min(max(t.r, max(t.g, t.b)) * 2.0, 1.0), clamp(1.75 - distance(v_world, eye.xyz) / 32.0, 0.0, 1.0)));
    else if (has.w > 0.5) t.rgb *= v_color.rgb;
    const vec3 m = more.x > 0.0 ? texture(masks, uv).xyz : vec3(1.0);
    vec4 g = vec4(how.x * m.x, how.z * m.y, how.y, how.w * m.z);
    if (has.w > 1.5 && g.w > 0.0) { // grass glows in the dark, and wanes and waxes
        const vec3 p = v_world - planet.xyz;
        g.w *= max(sin((eye.w * 0.5 + sin((eye.w + p.x) * 0.7) - sin((0.5 * (p.y + p.z) + eye.w) * 0.3)) * 1.5) * 4.0, 0.0) * forward.w;
    }
    if (more.y > 0.5) { o_color = vec4(seen(hazed(wide(t.rgb * linear(tint.rgb)) * (1.0 + shining(g.w)), v_world), v_world, sqrt(g.w * 0.25)), gl_FragCoord.z); return; }
    layers = lamps_on.x;
    o_color = vec4(lit(t.rgb * linear(tint.rgb), n, v_world, g), gl_FragCoord.z);
}
