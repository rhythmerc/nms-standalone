#version 450
#extension GL_GOOGLE_include_directive : require
#include "eyes.glsl"
#include "light.glsl"
// The sea's surface: what it mirrors, and the sun on its waves. What is below it is as light.glsl's through_sea() has it. MARK: only its depth, for the upscaler, where more is seen on it than through it.
layout(location = 0) in vec3 v_world;
#ifndef MARK
#include "heaven.glsl"
layout(set = 2, binding = 14) uniform sampler2DArray waves; // waves.frag's: of 500, 50 and 6.25 m
#endif
void main() {
#ifdef MARK
    // (What is below it goes by otherwise, and much slower. A pattern of both where they meet would show.)
    const float steep = abs(dot(normalize(eye.xyz - v_world), normalize(v_world - planet.xyz)));
    if (steep > 0.18) discard;
    o_color = vec4(vec3(0.0), sqrt(gl_FragCoord.z)), o_bright = vec4(0.0);
#else
    const vec3 to = normalize(eye.xyz - v_world);
    const vec2 at = vec2(dot(v_world - planet.xyz, sea_x.xyz) + sea_x.w, dot(v_world - planet.xyz, sea_z.xyz) + sea_z.w); // meters, that go round after 12500
    const vec4 a = texture(waves, vec3(at / 500.0, 0.0)), b = texture(waves, vec3(at / 50.0, 1.0)), c = texture(waves, vec3(at / 6.25, 2.0));
    const vec2 tilt = -(a.xy + b.xy + c.xy);
    const float rough = max(a.w - dot(a.xy, a.xy), 0.0) + max(b.w - dot(b.xy, b.xy), 0.0) + max(c.w - dot(c.xy, c.xy), 0.0); // (the lean of waves too small to be seen from here, squared)
    const vec3 upward = normalize(v_world - planet.xyz);
    vec3 n = normalize(upward + sea_x.xyz * tilt.x + sea_z.xyz * tilt.y);
    const bool below = dot(to, upward) < 0.0;
    if (below) n = -n;
    const float nv = clamp(sqrt(max(dot(n, to), 0.0) * max(dot(n, to), 0.0) + rough * 0.5), 0.02, 1.0);
    vec3 back = reflect(-to, n);
    if (!below) back = normalize(back + upward * max(max(0.05, sqrt(rough)) - dot(back, upward), 0.0)); // (never into the sea; and off small waves seen flatly it goes up)
    const float out_ = 1.07 * sqrt(1.0 - nv * nv); // (from below: beyond 1 nothing gets out)
    const float mirrors = below && out_ >= 1.0 ? 1.0 : 0.02 + 0.98 * pow(1.0 - (below ? sqrt(1.0 - out_ * out_) : nv), 5.0);
    const vec3 l = below ? sea_color(1e3, 10.0, 0.5, 10.0) : mirror(back, sqrt(rough)); // (as the game: all that is round it, and blurred by the waves. The bare sky at the horizon is another color)
    if (below) { // (what is beyond has the way through the sea in it already)
        vec3 through, sent_;
        through_sea(v_world, through, sent_);
        o_color = vec4(seen(l * through + sent_, v_world, 0.0) * mirrors, mirrors), o_bright *= mirrors;
        return;
    }
    // (What is below has an even sea's mirror image in it already. The color tables may turn hues round, so what the waves change is found after them, as over a deep sea:
    // that is multiplied by what is darker with them, and the rest added.)
    const vec3 deep = sea_color(100.0, 0.0, abs(dot(to, upward)), 100.0);
    const float share = table_share(v_world);
    const vec4 even = sea_mirrors(-to, upward);
    const vec3 before = shown(toned(mix(deep, even.rgb, even.a)), share), now = seen(mix(deep, l, mirrors), v_world, 0.0, share), r = now / max(before, 1e-4);
    const float keeps = clamp(min(r.x, min(r.y, r.z)), 0.0, 1.0);
    o_color = vec4(max(now - before * keeps, 0.0), 1.0 - keeps), o_bright *= 1.0 - keeps;
#endif
}
