#pragma once

// A planet's sky and the light under it, from the numbers the engine keeps on two of its materials (docs/PLAN.md, "The light").

#include "scene/items.h"

#include <map>

namespace nms {

// Colors here and in the shaders that light are in ACEScg's primaries, as the game's are when they are lit; one of a material is Rec. 709's.
struct Sky {
    bool known = false;
    Ground ground;
    std::array<float, 3> sun{}, planet{};                                          // towards the sun (which may be below the ground); the planet's middle
    float radius = 1, strength = 0;
    std::array<float, 4> scattering{};                                             // how blue the horizon's band is, thickness (of the radius), gain, density
    std::array<float, 4> horizon{}, color{}, upper{}, upper_how{}, solar{}, sunlight{}, gradient{}; // color: a sky's middle; solar: around the sun; w's: strengths
    std::array<float, 4> fog{}, fog_color{}, low_fog{}, low_fog_color{}, water{};
    std::array<std::array<float, 4>, 2> space{};                                   // behind the air; the second towards the sun, its w how narrowly
    std::array<float, 4> table_how{}, table_strength{};                            // of the three tables after the first
    std::array<std::uint64_t, 4> tables{};                                         // images, 3D: always, far, storm, effect
};
struct Sunlight { std::array<float, 3> towards{}, color{}; float strength = 0; };  // the light that casts the shadows: a moon's at night

Sky sky_of(const Memory& memory, Address atmosphere, Address last_pass);
Sky nearest_sky(const Memory& memory, const std::map<std::string, Address>& passes, const std::array<float, 3>& eye); // of the planet; `passes`: materials by name (scene.c, write_passes)
Sunlight sunlight_of(const Memory& memory, Address call);                          // `call`: a draw's (scene.c, A(7))
std::array<float, 3> wide(const std::array<float, 3>& rec709);

// The sky as seen from `eye`, as a picture of half floats: across, how far round from the sun (1: at its side); up, the height, finer at the horizon.
struct SkyPicture {
    static constexpr int kSize = 64;
    std::array<std::array<std::uint16_t, 4>, kSize * kSize> half{};
    std::array<std::array<float, 4>, 3> ambient{}; // what falls on a surface facing n from all round, over pi: dot(ambient[c], (n, 1))
    std::array<float, 3> forward{};                // level, towards the sun
};
SkyPicture sky_picture(const Sky& sky, const Sunlight& light, const std::array<float, 3>& eye, const std::array<float, 3>& ground);

} // namespace nms
