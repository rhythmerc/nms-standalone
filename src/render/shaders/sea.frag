#version 450
#extension GL_GOOGLE_include_directive : require
#include "eyes.glsl"
#include "light.glsl"
// The sea's surface: what it mirrors, and the sun on its waves. What is below it is as light.glsl's through_sea() has it. MARK: only its depth, for the upscaler, where more is seen on it than through it.
layout(location = 0) in vec3 v_world;
#ifndef MARK
layout(set = 2, binding = 0) uniform sampler2D waves;
#endif
void main() {
#ifdef MARK
    // (What is below it goes by otherwise, and much slower. Between the two each pixel takes one of them, another one in each frame.)
    const float steep = abs(dot(normalize(eye.xyz - v_world), normalize(v_world - planet.xyz)));
    if (steep > 0.12 + 0.12 * fract(52.9829189 * fract(dot(gl_FragCoord.xy + glow_how.z * 5.588238, vec2(0.06711056, 0.00583715))))) discard;
    o_color = vec4(vec3(0.0), sqrt(gl_FragCoord.z)), o_bright = vec4(0.0);
#else
    const vec3 to = normalize(eye.xyz - v_world);
    const vec2 at = vec2(dot(v_world - planet.xyz, sea_x.xyz) + sea_x.w, dot(v_world - planet.xyz, sea_z.xyz) + sea_z.w); // meters, that go round after 12500
    const float time = eye.w;
    const vec2 a = texture(waves, at / 12.5 + time * vec2(0.021, 0.013)).xy, b = texture(waves, at.yx / 3.125 + time * vec2(-0.031, 0.043)).xy, c = texture(waves, at / 50.0 - time * vec2(0.008, 0.011)).xy;
    vec2 tilt = (a + b * 0.7 + c * 1.2 - 1.45) * 0.55 * sea_how.y;
    const vec3 upward = normalize(v_world - planet.xyz);
    vec3 n = normalize(upward + sea_x.xyz * tilt.x + sea_z.xyz * tilt.y);
    const bool below = dot(to, upward) < 0.0;
    if (below) n = -n;
    const float nv = clamp(dot(n, to), 0.02, 1.0);
    vec3 back = reflect(-to, n);
    if (!below) back = normalize(back + upward * max(0.05 - dot(back, upward), 0.0)); // (never into the sea)
    float mirrors = below ? smoothstep(0.75, 0.6, nv) : 0.02 + 0.98 * pow(1.0 - nv, 5.0);
    vec3 l = (below ? sea_color(1e3, 10.0, 0.5) : sky(back).rgb);
    if (!below) l += sun_color.rgb * (40.0 * smoothstep(0.994, 0.9995, dot(back, sun.xyz)) * under_clouds(v_world));
    vec3 through = vec3(1.0), sent_ = vec3(0.0);
    if (below) through_sea(v_world, through, sent_);
    const float keeps = dot(through, vec3(1.0 / 3.0)) * (1.0 - mirrors); // (of what is behind: one number for the three, as it is blended)
    // (It is blended after the color tables, which may turn hues round: so what comes is what the two make together with a deep sea behind, less that sea's part.)
    const vec3 deep = below ? vec3(0.0) : sea_color(40.0, 40.0, abs(dot(to, upward)));
    const float share = table_share(v_world);
    const vec3 both = seen(l * mirrors * through + sent_ + deep * keeps, v_world, 0.0, share);
    o_color = vec4(both - (below ? vec3(0.0) : shown(toned(deep), share)) * keeps, 1.0 - keeps), o_bright *= 1.0 - keeps;
#endif
}
