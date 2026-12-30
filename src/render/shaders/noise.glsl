// Which of the ground's two kinds is at a place, from the planet's middle: 0 the first, 1 the second. `scales`: the planet's, for both layers, the second's share, how much of the first there is.
layout(set = 0, binding = 0) uniform sampler3D perlin; // the game's
float second_kind(vec3 at, vec4 scales) {
    const float a = textureLod(perlin, at * scales.x, 0.0).g * 2.0 - 1.0, b = textureLod(perlin, at * scales.y, 0.0).g * 2.0 - 1.0;
    return 1.0 - clamp((a + b * scales.z) * 0.5 + 0.5 + scales.w, 0.0, 1.0);
}
