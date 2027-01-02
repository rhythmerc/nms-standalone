#pragma once

// A planet's sky and the light under it, from the numbers the engine keeps on two of its materials (docs/PLAN.md, "The light").

#include "scene/items.h"

#include <map>
#include <string_view>
#include <vector>

namespace nms {

// Colors here and in the shaders that light are in ACEScg's primaries, as the game's are when they are lit; one of a material is Rec. 709's.
struct Clouds {
    bool known = false;
    std::array<std::array<float, 4>, 3> axis{};                // of the frame they are in: level, up from the planet's middle, level
    std::array<float, 4> light{}, sun_color{}, base_color{};   // light: where it goes
    std::array<float, 4> heights{};                            // [1] bottom, [2] top, [3] the high ones; meters above the sea
    std::array<float, 4> shape{}, detail{}, how{}, scattering{}, lighting{};
    std::array<float, 4> begins{}, wind{}, eye{};              // where their pictures begin and how far the wind took them; eye's [1]: from the planet's middle
    std::array<std::uint64_t, 6> pictures{};                   // clouds.frag's, in its order
};
// What the engine draws the sky behind the air with (scene.c, space_of), as it lies there.
struct Space {
    using Four = std::array<float, 4>;
    Four sky[3]{}, cloud_color{}, sun_color{}, nebula[4]{}, grain{}, how{}, suns[3]{}, scattering{}; // shaders/space.frag
    Four frame[4]{}; // of the nebulae: its axes, as long as they are far, and its middle
    bool nebulae() const { return how[1] > 0 && nebula[3][3] > 0; }
};
static_assert(sizeof(Space) == 19 * 16);
// The sea, from the material the engine draws it with. Per meter; w's: shares of what it scatters back.
// One of the 2048 the game adds up to a planet's waves, as its own memory has it.
struct Wave { std::array<float, 4> along; float steep, length, phase, pad; }; // along: in the planet's space; the height is steep * length / (2 pi)
struct Water {
    bool known = false;
    std::array<float, 4> absorbs{}, scatters{}, fades{}, glows{}, how{}, foam{}, foam_glow{}, caustics{}; // fades: daylight, with the depth; how: [1] of absorbs, [3] the planet's radius
    std::vector<Wave> waves;                 // empty: not known
    std::array<std::uint64_t, 5> pictures{}; // its small waves; two kinds of foam; the lines of light on its ground, and what moves them about
};
struct Sky {
    Water sea;
    Clouds clouds;
    bool known = false;
    Ground ground;
    std::array<float, 3> sun{}, planet{};                                          // towards the sun (which may be below the ground); the planet's middle
    float radius = 1, strength = 0;
    std::array<float, 4> scattering{};                                             // how blue the horizon's band is, thickness (of the radius), gain, density
    std::array<float, 4> horizon{}, color{}, upper{}, upper_how{}, solar{}, sunlight{}, gradient{}; // color: a sky's middle; solar: around the sun; w's: strengths
    std::array<float, 4> fog{}, fog_color{}, low_fog{}, low_fog_color{}, water{};
    std::array<std::array<float, 4>, 2> space{};                                   // behind the air; the second towards the sun, its w how narrowly
    Space nebulae;
    std::uint64_t noise = 0;                                                       // an image, for them
    std::uint64_t perlin = 0;                                                      // 3D: where the ground is of its second kind
    std::array<float, 4> table_how{}, table_strength{};                            // of the three tables after the first
    std::array<std::uint64_t, 4> tables{};                                         // images, 3D: always, far, storm, effect
};
// A planet seen from afar (shaders/globe.frag). Its place is the list's, which is new each frame; the rest changes slowly.
struct Globe {
    using Four = std::array<float, 4>;
    std::array<float, 3> at{};
    float radius = 0;
    bool gas = false;
    Four average{}, palette{};              // of the one tile it is covered with
    Four sea{};                             // its color; w: up to which height of `pictures[2]` it reaches, less than 0: there is none
    Four upper{}, upper_how{}, color{}, solar{}, horizon{}, gradient{}; // its air, as Sky has it
    Four air{};                             // from space: thickness near by and far off, density, gain
    Four rim{};                             // the color of its air before its own edge, whatever the time is here
    Four fog{};                             // z: how much of space's color is before it
    float strength = 0;                     // of the sun on its air
    Four cloud{}, cloud_power{}, cloud_color{}; // where its three layers are, and how many clouds; how sharp; the color of their dark side
    Four flow{};                            // of a gas giant's bands
    std::array<std::uint64_t, 5> pictures{}; // ground, its shape, heights; clouds, their shape
    std::array<std::uint64_t, 3> bands{};    // a gas giant's: their pattern, how they flow, their colors
};
struct Ring {
    std::array<float, 3> at{}, up{};
    float radius = 0; // the planet's
    std::array<float, 4> how{}, color[2]{}, size{}; // size: from, to, half as thick
};
Globe globe_of(const Memory& memory, Address atmosphere);
Ring ring_of(const Memory& memory, Address material);
struct Sunlight { std::array<float, 3> towards{}, color{}; float strength = 0; };  // the light that casts the shadows: a moon's at night

Sky sky_of(const Memory& memory, Address atmosphere, Address last_pass);
Sky nearest_sky(const Memory& memory, const std::map<std::string, Address>& passes, const std::array<float, 3>& eye, std::vector<Address> seas = {}); // of the planet; `seas`: materials with the planets' water; `passes`: materials by name (scene.c, write_passes)
inline constexpr std::string_view kSeaMaterial = "MATERIALS/MESHWATER.MATERIAL.MBIN";
inline constexpr std::string_view kNoises[] = {"TEXTURES/SHADER/CLOUDNOISE.DDS", "TEXTURES/SHADER/NOISEHALF.DDS"}; // the clouds'; what mixes the ground's tiles, and is in the clouds, too
bool is_of_sky(std::string_view name);                                             // among the engine's resources: which `passes` are
bool all_of_sky(const std::map<std::string, Address>& passes); // are all pictures among them (some are loaded later than others)
// The sun's (at night a moon's), if a call with this context is one that is given it: what the solid lists' calls have there is left over from others.
bool sunlight_from(const Memory& memory, std::string_view context, Address call, Sunlight& to);
std::array<float, 3> wide(const std::array<float, 3>& rec709);
std::uint16_t half(float f);
float above_air(const Sky& sky, const std::array<float, 3>& eye); // 0: in it; 1: in space

// The sky as seen from `eye`, as a picture of half floats: across, how far round from the sun (1: at its side); up, the height, finer at the horizon.
struct SkyPicture {
    static constexpr int kSize = 64;
    std::array<std::array<std::uint16_t, 4>, kSize * kSize> half{};
    static constexpr int kSide = 24, kRough = 5;
    std::array<std::array<std::uint16_t, 4>, kSide * kSide * kRough> mirrored{}; // all round, octahedral, with the ground, as a surface mirrors it: one under the other from a mirror to a rough one
    std::array<std::array<float, 4>, 3> ambient{}; // what falls on a surface facing n from all round, over pi: dot(ambient[c], (n, 1))
    std::array<float, 3> upright{};                // and more of it above and below than at the side, by color: times 1.5 (n up)^2 - 0.5
    std::array<float, 3> forward{};                // level, towards the sun
};
// The ground as it stands round the eye (shaders/around.vert), half floats: a: is there any.
struct Around {
    static constexpr int kSize = 64;
    static constexpr float kReach = 1.2f; // of the way from the middle to the horizon
    std::array<float, 3> side{}, ahead{}, up{};
    std::vector<std::array<std::uint16_t, 4>> half; // none: not known
};
SkyPicture sky_picture(const Sky& sky, const Sunlight& light, const std::array<float, 3>& eye, const std::array<float, 3>& ground, const Around& around = {}, const std::array<float, 4>& indoors = {}); // `indoors`: CaveLight's

} // namespace nms
