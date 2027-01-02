#version 450
// The game's display and menus, over the finished picture. Their pictures have no smaller sizes, so four places of one are taken for each of ours.
layout(location = 0) in vec2 v_uv;
layout(set = 2, binding = 0) uniform sampler2DArray picture;
layout(set = 3, binding = 0) uniform How { vec4 how; }; // the alpha's factor; 1: the picture's counts, 2: it says what shows through; 1: into an sRGB target; how much it glows
layout(location = 0) out vec4 o_color;
void main() {
    const vec2 x = dFdx(v_uv) * 0.125, y = dFdy(v_uv) * 0.125;
    const uint kind = uint(how.y);
    // Most of the display is empty: where its middle is, the four are not asked for (a quarter of a millisecond on a Quest 3).
    const float there = textureLod(picture, vec3(v_uv, 0.0), 0.0).a;
    if ((kind & 1u) != 0u && ((kind & 2u) != 0u ? there * how.x > 254.0 / 255.0 : there * how.x < 1.0 / 255.0)) discard;
    vec4 c = (texture(picture, vec3(v_uv + x + 3.0 * y, 0.0)) + texture(picture, vec3(v_uv + 3.0 * x - y, 0.0)) + texture(picture, vec3(v_uv - x - 3.0 * y, 0.0)) + texture(picture, vec3(v_uv - 3.0 * x + y, 0.0))) * 0.25;
    c.a = (kind & 1u) != 0u ? c.a * how.x : how.x;
    if ((kind & 2u) != 0u) c.a = 1.0 - c.a;
    if (c.a < 1.0 / 255.0) discard;
    // (The engine turns these colors from Rec. 709 to its own, though they are as shown already: a little paler.)
    c.rgb = c.rgb * mat3(0.613195, 0.339515, 0.047368, 0.070205, 0.916333, 0.013449, 0.020619, 0.109567, 0.869606);
    c.rgb *= 1.0 + how.w;
    if (how.z > 0.5) { const vec3 s = clamp(c.rgb / c.a, 0.0, 1.0); c.rgb = mix(s / 12.92, pow((s + 0.055) / 1.055, vec3(2.4)), greaterThan(s, vec3(0.04045))) * c.a; }
    o_color = c;
}
