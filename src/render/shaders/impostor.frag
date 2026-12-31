#version 450
#extension GL_GOOGLE_include_directive : require
#include "eyes.glsl"
#define LAMPS
#define DARK // (too far off for lamps)
#define FAR_OFF // (Too far for the eyes to see it differently, and so both get the same. By each eye's own place a Quest's compiler made it wrong: what goes through leaves was missing in the right one.)
#include "light.glsl"
// Each pixel takes one of the three pictures, by their shares and a noise that changes with each frame: the upscaler makes the mix. Without that
// (several samples a pixel: glow_how.z < 0) it is the one with the largest share.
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
    const float third = 1.0 - v_share.x - v_share.y;
    const float noise = fract(52.9829189 * fract(dot(gl_FragCoord.xy + glow_how.z * 5.588238, vec2(0.06711056, 0.00583715))));
    int which = noise < v_share.x ? 0 : noise < v_share.x + v_share.y ? 1 : 2;
    if (glow_how.z < 0.0) which = v_share.x >= max(v_share.y, third) ? 0 : v_share.y >= third ? 1 : 2;
    const vec2 at = which == 0 ? v_two.xy : which == 1 ? v_two.zw : v_third;
    const vec2 dx = dFdx(v_third) * how.x, dy = dFdy(v_third) * how.x; // (the three are nearly alike in this; which one it is changes from pixel to pixel)
    if (any(lessThan(at, vec2(0.0))) || any(greaterThanEqual(at, vec2(1.0)))) discard;
    const vec3 uv = vec3((at + (which == 0 ? v_which.xy : which == 1 ? v_which.zw : v_which.xy + 1.0)) * how.x, 0.0);
    const vec4 t = textureGrad(color_map, uv, dx, dy);
    if (t.a < 0.33) discard;
    const vec2 e = textureGrad(normal_map, uv, dx, dy).xy * 2.0 - 1.0;
    vec3 n = vec3(e, 1.0 - abs(e.x) - abs(e.y));
    if (n.z < 0.0) n.xy = (1.0 - abs(e.yx)) * vec2(e.x >= 0.0 ? 1.0 : -1.0, e.y >= 0.0 ? 1.0 : -1.0);
    const vec3 m = textureGrad(masks, uv, dx, dy).xyz / t.a;
    through = clamp(m.x, 0.0, 1.0);
    layers = lamps_on.x, own_lamps = 0u;
    o_color = vec4(lit(t.rgb / t.a, normalize(v_turned * n), v_world, vec4(clamp(m.y, 0.0, 1.0), clamp(m.z, 0.0, 1.0), 0.5, 0.0)), sqrt(gl_FragCoord.z));
}
