// Sun, sky and what the frame's picture holds: the color as it is shown, but linear, and the depth in alpha (render/temporal.h).
layout(set = 3, binding = 0) uniform Light { vec4 sun, sun_color, sky_color, bounce_color, up, eye, haze; }; // haze: color, per meter
vec3 lit(vec3 color, vec3 n, vec3 at) {
    const float day = max(dot(n, sun.xyz), 0.0), high = dot(n, up.xyz) * 0.5 + 0.5;
    const vec3 light = color * (sun_color.rgb * day + mix(bounce_color.rgb, sky_color.rgb, high));
    const vec3 seen = mix(haze.rgb, light, exp(-distance(at, eye.xyz) * haze.w));
    return seen / (seen + 0.8) * 1.5; // (a simple shoulder until the game's exposure and grading are taken over)
}
vec3 linear(vec3 c) { return pow(max(c, 0.0), vec3(2.2)); }
