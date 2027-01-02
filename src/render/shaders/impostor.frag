#version 450
#extension GL_GOOGLE_include_directive : require
#include "eyes.glsl"
#define LAMPS
#define DARK // (too far off for lamps)
#define FAR_OFF // (Too far for the eyes to see it differently, and so both get the same. By each eye's own place a Quest's compiler made it wrong: what goes through leaves was missing in the right one.)
#include "light.glsl"
// The three pictures' colors are mixed by their shares; how it faces and what it is made of is that of the one with most of it here. (One of them by a noise in each pixel was blocks where
// several pixels are shaded as one.)
layout(location = 0) in vec3 v_world;
layout(location = 1) in vec4 v_two;
layout(location = 2) in vec2 v_third;
layout(location = 3) flat in vec4 v_which;
layout(location = 4) flat in vec2 v_share;
layout(location = 5) flat in mat3 v_turned;
layout(set = 2, binding = 0) uniform sampler2DArray color_map;   // (its colors are linear)
layout(set = 2, binding = 1) uniform sampler2DArray normal_map;  // octahedral, in the plant's own directions
layout(set = 2, binding = 11) uniform sampler2DArray masks;      // how much light goes through, rough, metal
layout(set = 3, binding = 1) uniform Card { vec4 how; uvec4 lamps_on; }; // how.x: one over how many pictures a side
void main() {
    const vec2 dx = dFdx(v_third) * how.x, dy = dFdy(v_third) * how.x; // (the three are nearly alike in this)
    const vec3 share = vec3(v_share, 1.0 - v_share.x - v_share.y);
    const vec2 at[3] = vec2[3](v_two.xy, v_two.zw, v_third), cell[3] = vec2[3](v_which.xy, v_which.zw, v_which.xy + 1.0);
    vec4 t = vec4(0.0);
    float most = 0.0, there = 1.0;
    vec3 uv = vec3(0.0);
    for (int k = 0; k < 3; k++) if (share[k] > 0.02 && all(equal(at[k], clamp(at[k], 0.0, 1.0)))) {
        const vec3 from = vec3((at[k] + cell[k]) * how.x, 0.0);
        const vec4 c = textureGrad(color_map, from, dx, dy);
        t += c * share[k];
        if (c.a * share[k] > most) most = c.a * share[k], there = c.a, uv = from;
    }
    if (t.a < 0.33) discard;
    const vec2 e = textureGrad(normal_map, uv, dx, dy).xy * 2.0 - 1.0;
    vec3 n = vec3(e, 1.0 - abs(e.x) - abs(e.y));
    if (n.z < 0.0) n.xy = (1.0 - abs(e.yx)) * vec2(e.x >= 0.0 ? 1.0 : -1.0, e.y >= 0.0 ? 1.0 : -1.0);
    const vec3 m = textureGrad(masks, uv, dx, dy).xyz / there;
    through = clamp(m.x, 0.0, 1.0);
    layers = lamps_on.x, own_lamps = 0u;
    o_color = vec4(lit(t.rgb / t.a, normalize(v_turned * n), v_world, vec4(clamp(m.y, 0.0, 1.0), clamp(m.z, 0.0, 1.0), 0.5, 0.0)), sqrt(gl_FragCoord.z));
}
