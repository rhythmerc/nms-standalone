// The numbers of a planet's clouds (scene/sky.h, Clouds). Places are in the frame of the engine's: x and z level, y from the planet's middle; so are directions.
layout(set = 3, binding = 0) uniform CloudHow {
    vec4 light, sun_color, base_color; // light: where it goes. sun_color's w: how much more is swallowed
    vec4 eye;                          // x: blue noise; y: from the middle; z: the new one's share of the map; w: the planet's radius
    vec4 heights;                      // bottom, top, the high ones; how far below level the map goes
    vec4 shape;                        // cover, which of the high ones, how many of them, how much shows at all
    vec4 step_;                        // through them, towards the light; what this frame adds to the noise; how much light goes round
    vec4 at, at_noise, at_detail;      // where the pictures begin, in pictures; at.zw: the high ones'
    vec4 then;                         // clouds_moved.glsl, for the last map
};
