#version 450
// A square for each particle, turned towards the eye about the picture's upright, and lit at its corners.
layout(set = 1, binding = 0) uniform Frame { mat4 view_proj; vec4 eye; };
layout(set = 1, binding = 1) uniform Facing { vec4 right, top, back, to_sun, sun_color; vec2 depth; }; // the eye's directions; the sun's color is Rec. 709's; depth: from the picture's to a distance
layout(set = 1, binding = 2) uniform Lamps { vec4 lamp_tile; vec4 lamp_at[32], lamp_along[32], lamp_color[32]; }; // as in light.glsl
layout(location = 0) in vec4 at;    // its middle, half its side
layout(location = 1) in vec4 color; // Rec. 709's, linear
layout(location = 2) in vec4 how;   // turned by, which of its pictures and how far to the next, how soft it is where it meets something, its material's lamps; less than 0: not lit
layout(location = 3) in vec4 step_; // of its pictures' coordinates from one to the next
layout(location = 0) out vec4 v_uv;
layout(location = 1) out vec4 v_world; // w: its distance along the view
layout(location = 2) out vec3 v_sun;
layout(location = 3) out vec3 v_lamps;
layout(location = 4) flat out vec4 v_color;
layout(location = 5) flat out vec4 v_how;  // how far to the next picture, how soft; depth
vec2 picture(vec2 in_one, float n) { // the n-th, row by row
    const float along = (n + 0.5) * step_.x;
    return vec2(floor(fract(along) / step_.x), floor(fract((floor(along) + 0.5) * step_.y) / step_.y)) * step_.xy + in_one * step_.xy;
}
void main() {
    const vec2 corner = vec2(gl_VertexIndex == 1 || gl_VertexIndex >= 4 ? 1.0 : -1.0, gl_VertexIndex == 2 || gl_VertexIndex == 3 || gl_VertexIndex == 4 ? 1.0 : -1.0);
    const vec3 to = at.xyz - eye.xyz;
    vec2 level = vec2(dot(to, right.xyz), dot(to, back.xyz));
    level /= max(length(level), 1e-4);
    const float s = sin(how.x), c = cos(how.x);
    const vec2 turned = vec2(c * corner.x + s * corner.y, c * corner.y - s * corner.x) * at.w;
    const vec3 p = at.xyz + (right.xyz * level.y - back.xyz * level.x) * turned.x + top.xyz * turned.y;
    const vec3 n = normalize(p - at.xyz + back.xyz * at.w);
    gl_Position = view_proj * vec4(p, 1.0);
    v_world = vec4(p, gl_Position.w);
    const vec2 in_one = vec2(corner.x, -corner.y) * 0.5 + 0.5;
    v_uv = vec4(picture(in_one, floor(how.y)), picture(in_one, floor(how.y) + 1.0));
    v_color = color;
    v_how = vec4(fract(how.y), how.z, depth);
    v_sun = vec3(1.0), v_lamps = vec3(0.0);
    if (how.w < 0.0) return;
    v_sun = sun_color.rgb * (dot(n, to_sun.xyz) * 0.5 + 0.5) + 0.2;
    for (int k = 0; k < 32 && lamp_at[k].w > 0.0; k++) {
        const vec3 way = lamp_at[k].xyz - p;
        const float d2 = dot(way, way), end = d2 / (lamp_at[k].w * lamp_at[k].w);
        const uint kind = uint(lamp_color[k].w);
        if (end >= 1.0 || (kind >> 2 & 15u & uint(how.w)) == 0u) continue;
        const vec3 from = way * inversesqrt(max(d2, 1e-6));
        const float cone = lamp_along[k].w < -1.5 ? 1.0 : clamp((-dot(lamp_along[k].xyz, from) - lamp_along[k].w) * 5.0, 0.0, 1.0);
        const float near = inversesqrt(d2 + 0.001), fades = 1.0 - pow(end, 8.0);
        const float falls = (kind & 3u) == 0u ? 1.0 : (kind & 3u) == 1u ? near : (kind & 3u) == 2u ? near * sqrt(near) : near * near;
        v_lamps += lamp_color[k].rgb * (falls * fades * fades * cone * clamp(d2 * 0.125, 0.0, 1.0) * (dot(n, from) * 0.5 + 0.5));
    }
}
