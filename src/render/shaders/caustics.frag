#version 450
// How much of the sun the waves above let through to a place in the sea: the game's two moving pictures of it, made once a frame into one that repeats,
// so that a place in the sea needs one look, and its smaller levels hold the mean of what is there and not of what it is made from.
layout(set = 2, binding = 0) uniform sampler2DArray lines; // the game's: of one layer
layout(set = 2, binding = 1) uniform sampler2DArray turns; // what moves them about
layout(set = 3, binding = 0) uniform Caustics { vec4 color, how; }; // how.x: the time
layout(location = 0) in vec2 v_at;
layout(location = 0) out vec4 o_light;
// (Of their small levels: the game fills those first, and the large ones only once something of its own asks for them. 128 wide is fine enough for this.)
vec3 of(sampler2DArray p, vec2 at) { return textureLod(p, vec3(at, 0.0), float(max(textureQueryLevels(p) - 8, 0))).rgb; }
void main() {
    const vec2 at = v_at * 0.5 + 0.5;
    const float t = how.x, o = of(turns, at * 2.0 + vec2(7.0 - 0.45 * t, -0.45 * t)).g;
    const vec2 by = vec2(o * 0.25, 1.0 - o * 0.25);
    vec3 c = color.rgb * (of(lines, at + by * 0.12 + vec2(-0.24 * t, 70.0 + 0.2 * t)) + of(lines, at + by * 0.1 + vec2(45.0 + 0.144 * t, -0.18 * t)));
    c *= c;
    o_light = vec4(c * c * 0.2, 1.0);
}
