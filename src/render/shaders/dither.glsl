// Numbers, 0..1, for what takes one of several things in each pixel and leaves the mix of them to the upscaler: four, for as many choices.
// After light.glsl. By a slope (interleaved gradient noise) or by blue noise (SceneRenderer::dots), and other ones in each frame.
layout(set = 2, binding = 13) uniform sampler2D even_noise; // render/even_noise.h
vec4 slope(vec2 at) { return fract(fract(52.9829189 * fract(dot(at, vec2(0.06711056, 0.00583715)))) + vec4(0.0, 0.7548777, 0.5698403, 0.3247180)); }
vec4 dots() {
    return fract((dots_how.x > 0.5 ? texelFetch(even_noise, ivec2(gl_FragCoord.xy) & 63, 0) + 0.5 / 256.0 : slope(gl_FragCoord.xy + dots_how.y)) + dots_now);
}
float dots_of_fading() { // (of what comes or goes: alike in all frames, or not)
    return fract((dots_how.x > 0.5 ? texelFetch(even_noise, ivec2(gl_FragCoord.xy) & 63, 0).x + 0.5 / 256.0 : slope(gl_FragCoord.xy).x) + dots_how.z);
}
