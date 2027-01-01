#version 450
#extension GL_GOOGLE_include_directive : require
#include "eyes.glsl"
#include "light.glsl"
layout(location = 0) in vec4 v_uv;
layout(location = 1) in vec4 v_world;
layout(location = 2) in vec3 v_sun;
layout(location = 3) in vec3 v_lamps;
layout(location = 4) flat in vec4 v_color;
layout(location = 5) flat in vec4 v_how;
layout(set = 2, binding = 0) uniform sampler2DArray color_map;
#ifdef HALF // half as many pixels a side, in a picture of their own (smoke.frag lays it over the scene)
#define AT_PIXEL ivec3(ivec2(gl_FragCoord.xy) * 2, gl_ViewIndex)
#elif defined(EYES)
#define AT_PIXEL ivec3(gl_FragCoord.xy, gl_ViewIndex)
#else
#define AT_PIXEL ivec2(gl_FragCoord.xy)
#endif
layout(set = 2, binding = 1) uniform OF_EYES solid; // the depth of what is
layout(set = 3, binding = 1) uniform How { vec4 added; };
void main() {
    const float behind = v_how.w / max(texelFetch(solid, AT_PIXEL, 0).r + v_how.z, 1e-7) - v_world.w;
    if (behind <= 0.0) discard;
    const vec4 t = mix(texture(color_map, vec3(v_uv.xy, 0.0)), texture(color_map, vec3(v_uv.zw, 0.0)), v_how.x) * v_color;
    const float a = clamp(t.a * (v_how.y < 0.0 ? clamp(v_world.w * 0.07, 0.0, 1.0) : 1.0) * clamp(behind * abs(v_how.y), 0.0, 1.0), 0.0, 1.0);
    if (a < 0.0026) discard;
    const vec3 c = t.rgb * (v_sun + v_lamps); // (the game takes their Rec. 709 for what the picture has)
    const float share = clamp(tables.z * (behind + v_world.w), 0.0, 1.0); // (by what is behind it, as in the game)
    if (added.x > 0.0) {
        glows(c * a, 0.0);
        o_color = vec4(laid_over(c * a, share), 0.0), o_bright.a = 0.0;
        o_color.a = laid_depth(o_color.rgb, texelFetch(solid, AT_PIXEL, 0).r);
    } else o_color = vec4(seen(hazed(c, v_world.xyz), v_world.xyz, 0.0, share) * a, a), o_bright *= a;
}
