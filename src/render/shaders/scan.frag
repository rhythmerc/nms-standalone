#version 450
#extension GL_GOOGLE_include_directive : require
#include "eyes.glsl"
#include "light.glsl"
// A scan's wave over all that is solid: a shell that grows round where it began, with a white front and lines across the picture behind it. Drawn only while there is one.
#ifdef EYES
#define AT_PIXEL ivec3(gl_FragCoord.xy, gl_ViewIndex)
#else
#define AT_PIXEL ivec2(gl_FragCoord.xy)
#endif
layout(set = 2, binding = 1) uniform OF_EYES solid;
layout(set = 3, binding = 1) uniform Scan {
    vec4 middle[2], right[2], top[2]; // as decal.frag's
    vec4 from;   // where it began; w: the front's radius is `inside`'s w to the third over this
    vec4 front;  // the color at the front and of the lines; how much there is of it all
    vec4 inside; // the color behind it; how far it is
    vec4 depth;  // the picture's is x / distance - y
};
void main() {
    const vec2 p = (gl_FragCoord.xy - vec2(middle[0].w, middle[1].w)) * vec2(right[0].w, right[1].w) - 1.0;
    const float d = texelFetch(solid, AT_PIXEL, 0).r;
    if (d <= 0.0) discard;
    const vec3 at = eye.xyz + (middle[EYE].xyz + right[EYE].xyz * p.x - top[EYE].xyz * p.y) * (depth.x / (d + depth.y));
    const float far = max(distance(at, from.xyz), 1e-3), radius = pow(max(inside.w, 0.0), 3.0) / from.w, behind = 2.0 * (radius - far) / far, off = abs(behind);
    const float sharp = 1.0 - 6.0 * off, edge = clamp(sharp, 0.0, 1.0), share = smoothstep(0.0, 1.1, pow(clamp(sharp + 5.8 * behind, 0.0, 1.0), 8.0));
    if (share <= 0.002) discard;
    const float lines = clamp(0.8 * sin((p.y * 0.5 + 0.5) * 1500.0 + eye.w * 5.0), 0.0, 1.0) * share, most = 0.9 * front.w;
    const vec3 c = mix(mix(inside.rgb, front.rgb, clamp(off * 3.0, 0.0, 1.0)) * share, front.rgb, lines) + 5.0 * smoothstep(0.88, 0.98, edge * edge);
    const float dark = clamp(1.0 - dot(c, vec3(0.3, 0.59, 0.11)), 0.0, 1.0) * lines * front.w, stays = (1.0 - most) * (1.0 - dark) + most * (1.0 - share) * (1.0 - lines), a = 1.0 - stays;
    glows(c * most, 0.0), o_bright.rgb *= 0.05; // (its front is far thinner in the game than what the glow makes of it)
    o_bright.a = a;
    o_color = vec4(shown(toned(c * most / max(a, 1e-3)), table_share(at)) * a, a);
}
