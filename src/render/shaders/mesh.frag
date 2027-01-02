#version 450
#extension GL_GOOGLE_include_directive : require
#include "eyes.glsl"
layout(location = 0) in vec3 v_world;
layout(location = 1) in vec3 v_normal;
layout(location = 2) in vec4 v_uv;
layout(location = 3) in vec4 v_color;
layout(location = 4) in vec3 v_up;
#ifdef MEADOW
layout(location = 5) in vec4 v_round;
layout(location = 6) in vec4 v_gloss;
layout(location = 7) in vec4 v_sun;
layout(location = 8) in vec3 v_behind;
#endif
#define LAMPS
#include "light.glsl"
#ifndef WHOLE
#include "dither.glsl"
#endif
layout(set = 2, binding = 0) uniform sampler2DArray color_map;
layout(set = 2, binding = 1) uniform sampler2DArray normal_map;
layout(set = 2, binding = 11) uniform sampler2DArray masks; // rough, metal (or how much light goes through), glow
layout(set = 2, binding = 12) uniform sampler2DArray paints; // which of its own colors a place has
layout(set = 3, binding = 1) uniform Surface { vec4 tint; vec4 has; vec4 ground[2]; vec4 how; vec4 more; uvec4 kinds; vec4 past; vec4 fade; uvec4 paint; }; // fade: how much of it is there; its pictures' layer; is it painted; // ground's w: how much light goes through, how much of its own normals grass has nearby; kinds: the lamps' that light it, Material::through(), flags: 1 has metal, 2 its normals are drawn towards its stem's
                                                                                                        // how: rough, mirrors, metal, glows; more.x: has masks; y: 1 is not lit, 2 is not lit and only added, 3 lets through; zw: how its picture moves in a second
                                                                                                        // // has: a color map (2: one the game draws), a normal map, holes; 1: vertex colors, 2: the ground's
#ifdef COVER
#include "cover.glsl"
#endif
float past_ = 0.0;
void main() {
    const vec3 uv = vec3(v_uv.xy + fract(more.zw * eye.w), fade.y);
    vec4 t = has.x > 0.0 ? texture(color_map, uv) : vec4(1.0);
    if (has.x > 1.5) t = vec4(linear(t.rgb), 1.0); // (Resources::Texture::drawn)
#ifndef WHOLE
    if (fade.x < 1.0) { // coming, going, or changing for a finer one, which has the other dots
        const float dot_ = dots_of_fading();
        if (fade.x < 0.0 ? 1.0 - dot_ > fade.x + 2.0 : dot_ >= fade.x) discard;
    }
    past_ = past != vec4(0.0) ? max(dot(past.xyz, v_world) - past.w, 0.0) * 20.0 : 0.0;
    if (past_ > 1.0) discard;
#endif
#ifndef WHOLE // (its depth was drawn before, with its holes: so none is hidden, and nothing hidden is lit)
#ifdef COVER
    const int in_ = has.z > 0.5 ? covered(t.a) : 15;
    if (in_ == 0) discard;
    gl_SampleMask[0] = in_;
#else
    if (has.z > 0.5 && t.a < 0.35) discard;
#endif
#endif
    if (more.y > 0.5 && has.z <= 0.0) { // lamps, signs and screens
        const vec4 c = t * vec4(linear(tint.rgb), tint.a) * (has.w > 0.5 ? v_color : vec4(1.0));
        const float a = clamp(c.a, 0.0, 1.0);
        const vec3 l = wide(c.rgb) * (1.0 + shining(how.w));
        if (more.y > 1.5 && more.y < 2.5) { // (added to what is shown: so without what the tables make of black)
            glows(l * a, 0.0);
            const float share = table_share(v_world);
            const vec3 s = max(shown(toned(l * a), share) - shown(vec3(0.0), share), 0.0);
            o_color = vec4(s, 0.0), o_bright.a = 0.0;
        } else o_color = vec4(seen(l, v_world, more.y > 2.5 ? 0.0 : 1.0) * a, a), o_bright *= a;
        return;
    }
    vec3 n = normalize(gl_FrontFacing ? v_normal : -v_normal);
#ifndef MEADOW // (its light is its corners')
    if (has.y > 0.0) { // the picture's directions on the surface, from how both change over the screen: no tangents are needed
        const vec2 m = texture(normal_map, uv).xy * 2.0 - 1.0;
        const vec3 dx = dFdx(v_world), dy = dFdy(v_world);
        const vec2 ux = dFdx(v_uv.xy), uy = dFdy(v_uv.xy);
        const vec3 a = cross(dy, n), b = cross(n, dx), s = a * ux.x + b * uy.x, u = a * ux.y + b * uy.y;
        const float most = max(dot(s, s), dot(u, u));
        if (most > 0.0) n = normalize(n * sqrt(max(1.0 - dot(m, m), 0.01)) + (s * m.x + u * m.y) * inversesqrt(most));
    }
#endif
#if defined(LEAN) && !defined(MEADOW)
    if (has.w > 1.5) foot = length(v_up);
#endif
    if (has.w > 1.5) t.rgb = linear(mix(ground[0].rgb, ground[1].rgb, v_color.a) * mix(1.0, min(max(t.r, max(t.g, t.b)) * 2.0, 1.0), clamp(1.75 - distance(v_world, eye.xyz) / 32.0, 0.0, 1.0)));
    else if (has.w > 0.5) t.rgb *= v_color.rgb;
    if (fade.z > 0.0) {
        const int k = 4 - int(texture(paints, uv).x * 4.0 + 0.5);
        if (k < 4) t.rgb *= unpackUnorm4x8(paint[k]).wzy;
    }
    const vec3 m = more.x > 0.0 ? texture(masks, uv).xyz : vec3(1.0);
    vec4 g = vec4(how.x * m.x, (kinds.z & 1u) != 0u ? m.y : how.z, how.y, how.w * m.z);
    t.rgb = mix(t.rgb, vec3(1.0), past_), g.w = mix(g.w, 4.0, past_); // (its edge glows)
    if (kinds.y > 0u) {
        const float t_ = clamp(m.y * ground[0].w, 0.0, 1.0), to_eye = dot(n, normalize(eye.xyz - v_world));
        through = kinds.y == 1u ? t_ : kinds.y == 2u ? clamp((1.0 - t_ * pow(max(to_eye, 0.0), 0.75)) * 2.0, 0.0, 1.0) : clamp(1.0 - t_ * (to_eye + 0.6), 0.0, 1.0);
    }
    if ((kinds.z & 2u) != 0u) n = normalize(mix(v_up, n, mix(1.0, (1.0 - clamp((distance(v_world, eye.xyz) - 24.0) / 32.0, 0.0, 1.0)) * ground[1].w, 0.75)));
    if (has.w > 1.5 && g.w > 0.0) { // grass glows in the dark, and wanes and waxes
        const vec3 p = v_world - planet.xyz;
        g.w *= max(sin((eye.w * 0.5 + sin((eye.w + p.x) * 0.7) - sin((0.5 * (p.y + p.z) + eye.w) * 0.3)) * 1.5) * 4.0, 0.0) * forward.w;
    }
    if (more.y > 0.5) { o_color = vec4(seen(hazed(wide(t.rgb * linear(tint.rgb)) * (1.0 + shining(g.w)), v_world), v_world, sqrt(g.w * 0.25)), sqrt(gl_FragCoord.z)); return; }
    layers = kinds.x, own_lamps = kinds.w;
#ifdef MEADOW
    { // (light_of() in light.glsl, with what mesh.vert has of it, LIT)
        const vec3 c = wide(t.rgb * linear(tint.rgb)), body = c * (1.0 - g.y), e = c - 0.8, k = -(1.9 - c + 3.5 * e * e) * (0.75 * (1.0 - through * through) + 0.03125);
        const float wraps = through / 3.0, k_ = 1.0 / (1.0 + wraps);
        vec3 light_ = body * v_round.rgb * (v_sun.w / (1.0 - body * (1.0 - v_sun.w))) + v_gloss.rgb + body * v_sun.rgb * (clamp((v_round.w + wraps) * k_ * k_, 0.0, 1.0) * v_gloss.w);
        if (through > 0.0) light_ += body * (exp(k) + 3.0 * exp(k / 3.0)) * (0.25 * clamp(through * 16.0, 0.0, 1.0)) * v_behind;
#ifndef DARK
        light_ += of_lamps(n, v_world) * body;
#endif
        o_color = vec4(seen(hazed(light_ + c * shining(g.w), v_world), v_world, sqrt(max(g.w, 0.0) * 0.25)), sqrt(gl_FragCoord.z));
        return;
    }
#endif
    o_color = vec4(lit(t.rgb * linear(tint.rgb), n, v_world, g), sqrt(gl_FragCoord.z));
}
