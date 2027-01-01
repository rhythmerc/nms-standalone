#version 450
#extension GL_GOOGLE_include_directive : require
#include "eyes.glsl"
// The glow round what is bright (render/glow.h): smaller and smaller pictures of it, then added up from the smallest.
#ifdef EYES
#define OF_EYES sampler2DArray
#define SEEN_AT(uv) vec3(uv, float(gl_ViewIndex))
#else
#define OF_EYES sampler2D
#define SEEN_AT(uv) (uv)
#endif
layout(location = 0) in vec2 v_at;
layout(set = 2, binding = 0) uniform OF_EYES from;
layout(set = 2, binding = 1) uniform OF_EYES other; // the last step: how strong
layout(set = 2, binding = 2) uniform OF_EYES last; // the last step: the last frame's
layout(set = 3, binding = 0) uniform Step { vec4 part, within; vec4 how; vec4 turned[6]; }; // of `from`: the part used, where it begins and its size; its first and last whole texels. how.x: which step; how.y: times; how.zw: one texel
layout(location = 0) out vec4 o_color;
vec3 turned_(int e, vec3 p) { // (three columns of three, one after another)
    const mat3 m = mat3(turned[e].xyz, vec3(turned[e].w, turned[e + 1].xy), vec3(turned[e + 1].zw, turned[e + 2].x));
    return m * p;
}
vec3 at(vec2 uv) { const vec3 c = textureLod(from, SEEN_AT(clamp(uv, within.xy, within.zw)), 0.0).rgb; return any(isnan(c)) ? vec3(0.0) : min(c, 256.0); }
void main() {
    const vec2 uv = part.xy + (v_at * 0.5 + 0.5) * part.zw;
    if (how.x == 2.0) { // how strong all of it is to be: the less, the more there is
        vec3 sum = vec3(0.0);
        for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) sum += sqrt(at(part.xy + (vec2(x, y) + 0.5) / 8.0 * part.zw)) * 3.0;
        o_color = vec4(4.0 * mix(0.015, 0.485, clamp(8.0 / max(max(sum.r, max(sum.g, sum.b)), 1e-4), 0.0, 1.0)) * how.y);
        return;
    }
    vec3 c = vec3(0.0), least = vec3(1e9), most = vec3(0.0);
    if (how.x == 0.0) { // smaller
        for (float y = -1.0; y < 2.0; y += 2.0) for (float x = -1.0; x < 2.0; x += 2.0) c += at(uv + vec2(x, y) * how.zw);
        c *= 0.25;
    } else { // larger: a tent
        for (int y = -1; y < 2; y++) for (int x = -1; x < 2; x++) {
            const vec3 one = at(uv + vec2(x, y) * how.zw);
            c += one * float((2 - abs(x)) * (2 - abs(y))), least = min(least, one), most = max(most, one);
        }
        c /= 16.0;
        if (how.x >= 3.0) { const float times = textureLod(other, SEEN_AT(vec2(0.5)), 0.0).r; c *= times, least *= times, most *= times; }
    }
    if (how.x == 4.0) { // most of the last one, where this direction was in it
        const int e = EYE * 3;
        const vec3 p = turned_(e, vec3(v_at.x, -v_at.y, 1.0));
        const vec2 was = vec2(p.x, -p.y) / max(p.z, 1e-3) * 0.5 + 0.5;
        if (p.z > 0.0 && all(greaterThanEqual(was, vec2(0.0))) && all(lessThanEqual(was, vec2(1.0)))) { const vec3 l = textureLod(last, SEEN_AT(was), 0.0).rgb; if (!any(isnan(l))) c = mix(clamp(l, least * 0.75, most * 1.25), c, 0.4); } // (what is near goes elsewhere as one walks: not past what is about here now, or it is drawn out behind)
    }
    o_color = vec4(c * how.y, 1.0);
}
