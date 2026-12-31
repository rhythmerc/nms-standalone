#version 450
#extension GL_GOOGLE_include_directive : require
#include "eyes.glsl"
// A plant or a rock far off, as a flat picture that faces the eye. The game made pictures of it from all round, n x n in one texture: where one is in
// the texture is the direction it was taken from, as an octahedron's faces are laid flat. The three nearest to the eye's direction each get a share.
layout(location = 0) out vec3 v_world;
layout(location = 1) out vec4 v_two;               // where in the first and the second of them this corner is, 0..1
layout(location = 2) out vec2 v_third;
layout(location = 3) flat out vec4 v_which;        // the first's and the second's place among them; the third's is the first's and one on
layout(location = 4) flat out vec2 v_share;        // the first's and the second's share
layout(location = 5) flat out mat3 v_turned;
layout(set = 1, binding = 0) uniform Frame { mat4 view_projs[2]; vec4 eyes[2]; };
layout(set = 1, binding = 1) uniform Object { mat4 world; vec4 moved; uvec4 first; vec4 card; }; // card: one over its width and height, how high its middle is, how many a side (below 0: from below, too)
struct One { vec4 x, y, z; float bend, far, size, level; vec4 at; vec4 low, high; float levels[4]; uint more[12]; }; // (mesh.vert)
layout(std430, set = 0, binding = 0) readonly buffer Which { One which[]; };
layout(std430, set = 0, binding = 1) readonly buffer Seen { uint seen[]; };
const vec2 kCorners[6] = vec2[6](vec2(-0.5, -0.5), vec2(0.5, -0.5), vec2(0.5, 0.5), vec2(-0.5, -0.5), vec2(0.5, 0.5), vec2(-0.5, 0.5));

#ifdef EYES
const int kLast = 1;
#else
const int kLast = 0;
#endif

vec2 flat_of(vec3 d, bool below) { // 0..1
    if (!below) d.y = max(d.y, 1e-4);
    d /= abs(d.x) + abs(d.y) + abs(d.z);
    if (!below) return vec2(d.x + d.z, d.z - d.x) * 0.5 + 0.5;
    return (d.y < 0.0 ? vec2(d.x < 0.0 ? -1.0 : 1.0, d.z < 0.0 ? -1.0 : 1.0) * (1.0 - abs(d.zx)) : d.xz) * 0.5 + 0.5;
}
vec3 direction(vec2 p, bool below) {
    if (!below) { const vec2 d = vec2(p.x - p.y, p.x + p.y - 1.0); return normalize(vec3(d.x, 1.0 - abs(d.x) - abs(d.y), d.y)); }
    p = p * 2.0 - 1.0;
    const float y = 1.0 - abs(p.x) - abs(p.y);
    if (y < 0.0) p = vec2(p.x < 0.0 ? -1.0 : 1.0, p.y < 0.0 ? -1.0 : 1.0) * (1.0 - abs(p.yx));
    return normalize(vec3(p.x, y, p.y));
}
vec2 within(vec2 picture, float last, bool below, vec3 at, vec3 to) { // where the line of sight through `at` meets the picture
    const vec3 d = direction(picture / last, below), side = normalize(cross(vec3(0.0, 1.0, 0.0), d)), top = cross(d, side);
    const vec3 hit = at - to * (dot(d, at) / dot(d, to));
    return vec2(dot(side, hit) * card.x, -dot(top, hit) * card.y) + 0.5;
}
void main() {
    const uint one = seen[first.x + gl_InstanceIndex], k = one >> 12;
    const vec3 x = which[k].x.xyz, z = which[k].z.xyz;
    const mat4 place = mat4(vec4(x, 0.0), vec4(which[k].y.xyz + x * which[k].x.w + z * which[k].y.w, 0.0), vec4(z, 0.0), vec4(which[k].at.xyz + moved.xyz, 1.0)) * world;
    const mat3 turned = mat3(place), back = inverse(turned);
    const vec3 middle = (place * vec4(0.0, card.z, 0.0, 1.0)).xyz, eye_ = (eyes[0].xyz + eyes[kLast].xyz) * 0.5 - middle;
    // The card stands across the line of sight, as tall and wide as the pictures are. (That from between the eyes: both then see the same card, and only its
    // corners' places on the screen differ. When all of this differed, a Quest's right eye had other colors than its left.)
    const vec3 to = normalize(eye_), side = normalize(cross(turned[1], to)), top = cross(to, side);
    const vec2 corner = kCorners[gl_VertexIndex] / card.xy * vec2(max(length(turned[0]), length(turned[2])), length(turned[1]));
    const vec3 at = side * corner.x + top * corner.y;
    const bool below = card.w < 0.0;
    const float last = abs(card.w) - 1.0;
    const vec3 here = back * at, sight = normalize(back * eye_);
    const vec2 p = flat_of(sight, below) * last, from = min(floor(p), vec2(last - 1.0)), f = p - from;
    const vec3 share = vec3(min(1.0 - f.x, 1.0 - f.y), abs(f.x - f.y), min(f.x, f.y)), sharp = clamp(share * share - 0.01, 0.0, 1.0);
    const vec2 second = from + (f.x > f.y ? vec2(1.0, 0.0) : vec2(0.0, 1.0));
    v_share = sharp.xy / (sharp.x + sharp.y + sharp.z);
    v_which = vec4(from, second);
    v_two = vec4(within(from, last, below, here, sight), within(second, last, below, here, sight));
    v_third = within(from + 1.0, last, below, here, sight);
    v_turned = turned;
    v_world = middle + at;
    gl_Position = view_projs[EYE] * vec4(v_world, 1.0);
    if ((one >> 4 & 255u) < 255u) gl_Position = vec4(0.0, 0.0, -1.0, 1.0); // (on its way in or out: its mesh is still drawn, or already)
}
