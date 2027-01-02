#include "scene/sky.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <numbers>

namespace nms {
namespace {

using V = std::array<float, 3>;
V operator+(V a, V b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2]}; }
V operator-(V a, V b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
V operator*(V a, float s) { return {a[0] * s, a[1] * s, a[2] * s}; }
V operator*(V a, V b) { return {a[0] * b[0], a[1] * b[1], a[2] * b[2]}; }
float dot(V a, V b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
V cross(V a, V b) { return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; }
V normal(V a) { const float l = dot(a, a); return l > 0 ? a * (1 / std::sqrt(l)) : a; }
V xyz(const std::array<float, 4>& a) { return {a[0], a[1], a[2]}; }
float clamp01(float x) { return std::clamp(x, 0.f, 1.f); }
float smooth(float a, float b, float x) { const float t = clamp01((x - a) / (b - a)); return t * t * (3 - 2 * t); }
template <class F> V mix(V a, V b, F t) { V r; for (std::size_t c = 0; c < 3; c++) { const float w = clamp01(t(c)); r[c] = a[c] + (b[c] - a[c]) * w; } return r; }

// Places are in planets' radii here, and the air is 0.08 of one high; its density falls to 1/e in `height`.
// How much air the sunlight came through, by how high it arrives and how steeply: in steps that grow, as it thins out quickly.
struct Shade {
    static constexpr int kHigh = 24, kSteep = 48;
    std::array<float, kHigh * kSteep> passed{};
    float height;
    explicit Shade(float h) : height(h) {
        for (int y = 0; y < kHigh; y++) for (int x = 0; x < kSteep; x++) {
            const float r = 0.99f + 0.09f * float(y) / (kHigh - 1), steep = float(x) / (kSteep - 1) * 2 - 1;
            float& sum = passed[std::size_t(y * kSteep + x)];
            for (int k = 0; k < 10; k++) {
                const auto to = [](int n) { const float t = float(n) / 10; return t * t * t; };
                const float t = (to(k) + to(k + 1)) / 2;
                sum += std::exp((1 - std::sqrt(r * r + t * t + 2 * r * t * steep)) / height) * (to(k + 1) - to(k));
            }
        }
    }
    float at(float r, float steep) const {
        const float y = std::clamp((r - 0.99f) / 0.09f, 0.f, 1.f) * (kHigh - 1), x = std::clamp(steep * 0.5f + 0.5f, 0.f, 1.f) * (kSteep - 1);
        const int j = std::min(int(y), kHigh - 2), i = std::min(int(x), kSteep - 2);
        const float v = y - float(j), u = x - float(i);
        const float* const p = &passed[std::size_t(j * kSteep + i)];
        return (p[0] * (1 - u) + p[1] * u) * (1 - v) + (p[kSteep] * (1 - u) + p[kSteep + 1] * u) * v;
    }
};

// Light scattered once towards `from` along `d`.
float scattered(const Shade& shade, V from, V d, V sun, float density) {
    const float along = dot(from, d), in = along * along + 1.08f * 1.08f - dot(from, from);
    if (in < 0) return 0;
    const float step = std::max(-along + std::sqrt(in), 0.f) / 8, weight = step * 0.5f;
    float sum = 0, passed = 0;
    for (int i = 0; i < 8; i++) {
        const V p = from + d * (step * float(i));
        const float r = std::sqrt(dot(p, p)), here = std::exp((1 - r) / shade.height);
        passed += here;
        sum += here * std::exp(-density * 4 * std::numbers::pi_v<float> * (shade.at(r, dot(p, sun) / r) + (i ? passed * weight : passed))); // (the first place hardly counts: the game does not scale its air by the step)
    }
    return std::isfinite(sum) ? sum * weight : 0;
}

// The air is a shell round the planet, to 1.08 of its radius. Where a look along `d` is in it: from, to; the ground ends it. Nothing: none.
struct Way { float from = 0, to = 0; bool ground = false; };
Way through_air(V from, V d) {
    const float along = dot(from, d), size = dot(from, from), top = along * along + 1.08f * 1.08f - size, solid = along * along + 1 - size;
    if (top <= 0 || -along + std::sqrt(top) <= 0) return {};
    Way w{std::max(-along - std::sqrt(top), 0.f), -along + std::sqrt(top)};
    if (along < 0 && solid > 0 && size > 1) w.to = std::max(-along - std::sqrt(solid), w.from), w.ground = true;
    return w;
}

struct Seen { V color; float cover; }; // cover: of what is behind the air

Seen color_towards(const Sky& s, const Shade& shade, V from, V d, V lit_from) { // lit_from: the light's, which at night is not the sun
    const float light = scattered(shade, from, d, lit_from, s.scattering[3]), to_sun = dot(s.sun, d), to_light = dot(lit_from, d), round = 1 + to_sun * to_sun;
    const float ray = s.strength * s.scattering[3] * 0.75f * (1 + to_light * to_light) * light, g = s.upper[3];
    const float glow = 1.5f * (1 - g * g) / (2 + g * g) * round / std::pow(std::max(1 + g * g - 2 * g * to_sun, 1e-4f), 1.5f);
    const V fast = xyz(s.gradient), bright{s.color[3], s.color[3], s.color[3]}, horizon = xyz(s.horizon) * s.horizon[3];
    V c = mix(xyz(s.upper) * bright, xyz(s.color) * bright, [&](std::size_t k) { return fast[k] * std::max(ray - s.upper_how[0], 0.f) * s.gradient[3]; });
    c = mix(c, xyz(s.solar) * bright, [&](std::size_t k) { return s.sunlight[k] * s.solar[3] * glow * light * fast[k]; });
    c = mix(c, horizon, [&](std::size_t k) {
        const float e = fast[k] * std::min(s.scattering[0], 0.35f);
        return smooth(std::min(0.1f + e, 0.45f), std::max(0.8f - e, 0.451f), ray * s.scattering[2]) * fast[k];
    });
    const float down = smooth(0, 0.2f, -dot(d, normal(from)));
    c = mix(c, horizon, [&](std::size_t) { return down; });
    return {{clamp01(c[0]), clamp01(c[1]), clamp01(c[2])}, std::lerp(s.color[3], s.horizon[3], smooth(0.1f, 0.55f, ray * s.scattering[2]))};
}

constexpr std::string_view kNoise = kNoises[0], kPerlin = kNoises[1];
constexpr std::string_view kCloudMaterial = "MATERIALS/NEWCLOUD.MATERIAL.MBIN";
constexpr std::string_view kCloudPictures[] = {"TEXTURES/SHADER/COVERAGE_SDF.DDS", "TEXTURES/LUT/HEIGHT_GRADIENTS_LUT.DDS", "TEXTURES/LUT/MIE_LUT_CUSTOM.DDS", "TEXTURES/SHADER/CLOUDSHIGHRGB.DDS", "TEXTURES/SHADER/SQUASHED_PERLIN_WORLEY.DDS", "TEXTURES/SHADER/DETAILWORLEY3D.DDS"};

// The names' hashes, as the materials have them.
enum : std::uint64_t {
    kFog = 0x43acc22646365bbe, kFogColor = 0x43aaaf192f36acee, kLowFog = 0x6f9672242b913157, kLowFogColor = 0x6f945f1714918287, kScattering = 0x0d950eeab3dda1d6,
    kSunlight = 0x74ee154f02474d88, kSun = 0x71e811f728eb7869, kHorizon = 0x7add33ced5d8f5bb, kColor = 0x6e26521ed3c17189, kGradient = 0x482d41ad40c19ed4,
    kUpper = 0x6e1edfb8f8aa4d95, kUpperHow = 0x6e20f2c60fa9fc65, kSolar = 0x258f0d1275919cea, kPlanet = 0xb3b0f3ea38e74c37, kWater = 0x15718d919d12afdd,
    kSpace = 0x0b644a0710c15fa6, kSpaceSun = 0x0b644a0710d37827,
};

} // namespace

std::uint16_t half(float f) {
    f = std::clamp(f, 0.f, 65504.f);
    if (f < 6.1e-5f) return std::uint16_t(f * 16777216.f);
    std::uint32_t b;
    std::memcpy(&b, &f, 4);
    return std::uint16_t((b - 0x38000000u + 0x1000u) >> 13);
}
static float whole(std::uint16_t h) { const int e = h >> 10 & 31; return e ? std::ldexp(1 + float(h & 1023) / 1024, e - 15) : std::ldexp(float(h & 1023) / 1024, -14); }
V wide(const V& c) {
    return {0.613097f * c[0] + 0.339523f * c[1] + 0.047379f * c[2], 0.070194f * c[0] + 0.916354f * c[1] + 0.013452f * c[2], 0.020616f * c[0] + 0.109570f * c[1] + 0.869815f * c[2]};
}

Sky sky_of(const Memory& memory, Address atmosphere, Address last_pass) {
    Sky s;
    std::array<float, 4> planet{}, sun{};
    each_value(memory, atmosphere, [&](std::uint64_t which, std::string_view, const std::array<float, 4>& v) {
        switch (which) {
        case kFog: s.fog = v; break;
        case kFogColor: s.fog_color = v; break;
        case kLowFog: s.low_fog = v; break;
        case kLowFogColor: s.low_fog_color = v; break;
        case kScattering: s.scattering = v; break;
        case kSunlight: s.sunlight = v; break;
        case kSun: sun = v; break;
        case kHorizon: s.horizon = v; break;
        case kColor: s.color = v; break;
        case kGradient: s.gradient = v; break;
        case kUpper: s.upper = v; break;
        case kUpperHow: s.upper_how = v; break;
        case kSolar: s.solar = v; break;
        case kPlanet: planet = v; break;
        case kWater: s.water = v; break;
        case kSpace: s.space[0] = v; break;
        case kSpaceSun: s.space[1] = v; break;
        }
    });
    s.sun = normal(xyz(sun)), s.strength = sun[3], s.planet = xyz(planet), s.radius = planet[3];
    each_value(memory, last_pass, [&](std::uint64_t, std::string_view name, const std::array<float, 4>& v) {
        if (name == "gColourLUTParamsVec4") s.table_how = v;
        if (name == "gColourLUTStrengthsVec4") s.table_strength = v;
    });
    each_picture(memory, last_pass, [&](std::string_view name, std::uint64_t image) {
        constexpr std::string_view names[] = {"gColourLUTBase", "gColourLUTFar", "gColourLUTStorm", "gColourLUTEffect"};
        for (std::size_t k = 0; k < 4; k++) if (name == names[k]) s.tables[k] = image;
    });
    s.ground = ground_of(memory, atmosphere);
    s.known = s.radius > 0 && s.color[3] > 0;
    return s;
}

Globe globe_of(const Memory& memory, Address atmosphere) {
    Globe g;
    Globe::Four water{}, scattering{}, space{}, far{}, distances{}, tone[2]{}, how{}, much{};
    const std::pair<std::string_view, Globe::Four*> all[] = {
        {"gWaterFogVec4", &water}, {"gWaterAlbedoVec4", &g.sea}, {"gSkyUpperColourVec4", &g.upper}, {"gSkyUpperParamsVec4", &g.upper_how}, {"gSkyColourVec4", &g.color}, {"gSkySolarColourVec4", &g.solar},
        {"gHorizonColourVec4", &g.horizon}, {"gSkyGradientSpeedVec4", &g.gradient}, {"gSpaceScatteringParamsVec4", &scattering}, {"gSpaceSkyColourVec4", &space}, {"gSpaceHorizonColourVec4", &far},
        {"gSpaceFogParamsVec4", &g.fog}, {"gTerrainDistancesVec4", &distances}, {"gPlanetCloudParamsVec4", &g.cloud}, {"gPlanetCloudParams2Vec4", &g.cloud_power},
        {"gPlanetCloudParams3Vec4", &how}, {"gPlanetCloudParams4Vec4", &much}, {"gPlanetCloudColourVec4", &tone[0]}, {"gPlanetCloudAmbientVec4", &tone[1]}, {"gPlanetGasGiantFlowParamsVec4", &g.flow}};
    each_value(memory, atmosphere, [&](std::uint64_t, std::string_view name, const std::array<float, 4>& v) { for (const auto& [n, to] : all) if (n == name) *to = v; });
    const Ground ground = ground_of(memory, atmosphere);
    g.average = ground.average[1], g.palette = ground.palette[1];
    g.radius = water[3], g.sea[3] = water[0] > 0 && distances[1] > 0 ? water[0] / distances[1] : -1;
    g.air = {scattering[1], far[3], scattering[3], scattering[2]}, g.strength = space[3];
    for (std::size_t k = 0; k < 3; k++) {
        float c[2];
        for (int t = 0; t < 2; t++) c[t] = std::lerp(1.f, tone[t][k] / std::max({tone[t][0], tone[t][1], tone[t][2], 1e-4f}), much[0]);
        g.cloud_color[k] = std::lerp(1.f, std::lerp(c[0], c[1], much[1]), much[2]) * how[0];
    }
    std::array<std::uint64_t, 3> bands{};
    each_picture(memory, atmosphere, [&](std::string_view name, std::uint64_t image) {
        constexpr std::string_view names[] = {"gDiffuseMap", "gNormalMap", "gWaterMap", "gCloudMap", "gCloudNormalMap"}, gas[] = {"gGasGiantLookupMap", "gGasGiantFlowMap", "gGasGiantGradientMap"};
        for (std::size_t k = 0; k < 5; k++) if (name == names[k]) g.pictures[k] = image;
        for (std::size_t k = 0; k < 3; k++) if (name == gas[k]) bands[k] = image;
    });
    g.bands = bands;
    return g;
}

Ring ring_of(const Memory& memory, Address material) {
    Ring r;
    each_value(memory, material, [&](std::uint64_t, std::string_view name, const std::array<float, 4>& v) {
        if (name == "gRingParamsVec4") r.how = v;
        if (name == "gRingParams2Vec4") r.size = v;
        if (name == "gRingColour1Vec4") r.color[0] = v;
        if (name == "gRingColour2Vec4") r.color[1] = v;
        if (name == "gWaterFogVec4") r.radius = v[3];
    });
    return r;
}

bool is_of_sky(std::string_view name) {
    return name == "MATERIALS/POSTPROCESS.MATERIAL.MBIN" || name == kCloudMaterial || name == kSeaMaterial || name == kNoise || name == kPerlin || (name.starts_with("PLANET") && name.find("ATMOS.") == 7) || std::find(std::begin(kCloudPictures), std::end(kCloudPictures), name) != std::end(kCloudPictures);
}
bool all_of_sky(const std::map<std::string, Address>& passes) {
    const auto there = [&](std::string_view name) { return passes.contains(std::string(name)); };
    return there(kNoise) && there(kPerlin) && std::all_of(std::begin(kCloudPictures), std::end(kCloudPictures), there);
}

namespace {
Clouds clouds_of(const Memory& memory, const std::map<std::string, Address>& passes) {
    Clouds c;
    const auto m = passes.find(std::string(kCloudMaterial));
    if (m == passes.end()) return c;
    const std::pair<std::string_view, std::array<float, 4>*> all[] = {
        {"gPlanetTangentAtCamera1", &c.axis[0]}, {"gPlanetNormalAtCamera", &c.axis[1]}, {"gPlanetTangentAtCamera2", &c.axis[2]}, {"gLightConeParamsVec4", &c.light}, {"gSunColourVec4", &c.sun_color},
        {"gCloudBaseColour", &c.base_color}, {"gAtmosphereParamsVec4", &c.heights}, {"gModelingBaseParamsVec4", &c.shape}, {"gModelingDetailParamsVec4", &c.detail}, {"gOptimisationParamsVec4", &c.how},
        {"gLightScatteringParamsVec4", &c.scattering}, {"gLightingParamsVec4", &c.lighting}, {"gSampleOffset", &c.begins}, {"gWindOffset", &c.wind}, {"gTangentSpaceCameraPosition", &c.eye}};
    each_value(memory, m->second, [&](std::uint64_t, std::string_view name, const std::array<float, 4>& v) { for (const auto& [n, to] : all) if (n == name) *to = v; });
    c.known = c.how[0] > 0.01f && c.how[2] > 1 && c.how[3] > 1 && c.heights[2] > c.heights[1];
    for (std::size_t k = 0; k < 6; k++) {
        const auto t = passes.find(std::string(kCloudPictures[k]));
        c.pictures[k] = t == passes.end() ? 0 : memory.get<std::uint64_t>(t->second + 0x268);
        c.known = c.known && c.pictures[k];
    }
    return c;
}
Water water_of(const Memory& memory, Address material) {
    Water w;
    const std::pair<std::string_view, std::array<float, 4>*> all[] = {{"gWaterAbsorptionVec4", &w.absorbs}, {"gWaterScatterVec4", &w.scatters}, {"gWaterKFunctionVec4", &w.fades}, {"gWaterEmissionVec4", &w.glows},
        {"gWaterFogVec4", &w.how}, {"gFoamColourVec4", &w.foam}, {"gFoamEmissionVec4", &w.foam_glow}, {"gWaterCausticsColourVec4", &w.caustics}};
    each_value(memory, material, [&](std::uint64_t, std::string_view name, const std::array<float, 4>& v) {
        for (const auto& [n, to] : all) if (n == name) *to = v;
    });
    w.known = w.scatters[0] + w.scatters[1] + w.scatters[2] > 0 && w.absorbs[0] + w.absorbs[1] + w.absorbs[2] > 0;
    return w;
}
} // namespace

Sky nearest_sky(const Memory& memory, const std::map<std::string, Address>& passes, const std::array<float, 3>& eye, std::vector<Address> seas) {
    Sky nearest;
    float least = 0;
    const auto last = passes.find("MATERIALS/POSTPROCESS.MATERIAL.MBIN");
    for (const auto& [name, at] : passes) {
        if (!name.starts_with("PLANET")) continue;
        const Sky s = sky_of(memory, at, last == passes.end() ? 0 : last->second);
        const float high = std::hypot(eye[0] - s.planet[0], eye[1] - s.planet[1], eye[2] - s.planet[2]) - s.radius;
        if (s.known && (!nearest.known || high < least)) nearest = s, least = high;
    }
    nearest.clouds = clouds_of(memory, passes);
    for (const auto& [name, at] : passes) if (name.starts_with("SEA")) seas.push_back(at); // (a captured scene's)
    if (nearest.water[0] > 0) for (const Address at : seas) if (const Water w = water_of(memory, at); w.known && std::abs(w.how[3] - nearest.radius - nearest.water[0]) < 1) nearest.sea = w;
    if (const auto m = passes.find(std::string(kSeaMaterial)); m != passes.end()) each_picture(memory, m->second, [&](std::string_view name, std::uint64_t image) {
        constexpr std::string_view names[] = {"gNormalMap", "gFoam1Map", "gFoam2Map", "gCausticMap", "gCausticOffsetMap"};
        for (std::size_t k = 0; k < 5; k++) if (name == names[k]) nearest.sea.pictures[k] = image;
    });
    if (const auto n = passes.find(std::string(kNoise)); n != passes.end()) nearest.noise = memory.get<std::uint64_t>(n->second + 0x268);
    if (const auto n = passes.find(std::string(kPerlin)); n != passes.end()) nearest.perlin = memory.get<std::uint64_t>(n->second + 0x268);
    return nearest;
}

bool sunlight_from(const Memory& memory, std::string_view context, Address call, Sunlight& to) {
    if (context != "SHADOW_FADE" && context != "SHADOW_INSTANCE_FADE" && context != "LIT_FORWARD" && context != "MBOIT_LIT_FWD") return false;
    Sunlight l;
    memory.read(call + 0x30, l.towards.data(), 12), memory.read(call + 0x50, l.color.data(), 12);
    l.strength = memory.get<float>(call + 0x64);
    const float size = dot(l.towards, l.towards);
    if (!(l.strength > 0 && size > 0.9f && size < 1.1f)) return false;
    to = l;
    return true;
}

float above_air(const Sky& sky, const std::array<float, 3>& eye) {
    const V from = (eye - sky.planet) * (1 / sky.radius);
    return clamp01((std::sqrt(dot(from, from)) - 1.04f) / 0.06f);
}

SkyPicture sky_picture(const Sky& sky, const Sunlight& light, const V& eye, const V& ground, const Around& around, const std::array<float, 4>& indoors) {
    SkyPicture p;
    const V from = (eye - sky.planet) * (1 / sky.radius), up = normal(from);
    const V towards = normal(xyz(std::array<float, 4>{light.towards[0], light.towards[1], light.towards[2], 0})), lit_from = dot(towards, towards) > 0.5f ? towards : sky.sun;
    p.forward = normal(lit_from - up * dot(lit_from, up));
    if (dot(p.forward, p.forward) < 0.5f) p.forward = normal(std::abs(up[0]) < 0.7f ? V{1, 0, 0} - up * up[0] : V{0, 1, 0} - up * up[1]);
    const V side{up[1] * p.forward[2] - up[2] * p.forward[1], up[2] * p.forward[0] - up[0] * p.forward[2], up[0] * p.forward[1] - up[1] * p.forward[0]};
    const Shade shade(std::max(sky.scattering[1], 1e-3f) / 12.5f);
    constexpr int N = SkyPicture::kSize;
    std::array<V, N * N> seen;
    for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
        const float round = (float(x) + 0.5f) / float(N) * 2 - 1, v = (float(y) + 0.5f) / float(N) * 2 - 1, high = v * std::abs(v), level = std::sqrt(std::max(1 - high * high, 0.f));
        const V d = up * high + (p.forward * round + side * std::sqrt(std::max(1 - round * round, 0.f))) * level;
        // (On the way up the air thins out overhead, and from space only that before and beside a planet is seen.)
        const Way way = through_air(from, d);
        Seen air = color_towards(sky, shade, from + d * way.from, d, lit_from);
        const float thick = std::min((way.to - way.from) / 0.04f, 1.f);
        air.cover *= thick;
        const V c = wide(air.color); // (the game's sky and haze are Rec. 709's until they are put into the picture; what lights the rest it takes as they are)
        const float cover = air.cover;
        p.half[std::size_t(y * N + x)] = {half(c[0]), half(c[1]), half(c[2]), half(cover)};
        const float narrow = std::pow(std::max(dot(d, sky.sun), 0.f), std::max(sky.space[1][3], 1e-3f));
        seen[std::size_t(y * N + x)] = air.color * thick + mix(xyz(sky.space[0]), xyz(sky.space[1]), [&](std::size_t) { return narrow; }) * (0.9f * (1 - clamp01(cover)));
    }
    if (const float out = above_air(sky, eye); out > 0) for (auto& c : p.half) c[3] = half(whole(c[3]) * (1 - out)); // (from space it is drawn with the planet: shaders/globe.frag)
    // All round: the sky above, and below the ground, lit by the same sky and sun.
    std::vector<std::array<float, 4>> hills(around.half.size());
    for (std::size_t i = 0; i < hills.size(); i++) for (std::size_t k = 0; k < 4; k++) hills[i][k] = whole(around.half[i][k]);
    const auto look_up = [&](V d) {
        const float high = dot(d, up); const V flat = normal(d - up * high);
        const int x = std::clamp(int((dot(flat, p.forward) * 0.5f + 0.5f) * float(N)), 0, N - 1), y = std::clamp(int((std::copysign(std::sqrt(std::abs(high)), high) * 0.5f + 0.5f) * float(N)), 0, N - 1);
        return seen[std::size_t(y * N + x)];
    };
    const auto hill = [&](V d) { // a: is there one
        const float high = dot(d, around.up), k = 1 / (std::max(1 + high, 1e-3f) * Around::kReach);
        const int x = int(std::floor((dot(d, around.side) * k * 0.5f + 0.5f) * Around::kSize)), y = int(std::floor((0.5f - dot(d, around.ahead) * k * 0.5f) * Around::kSize));
        if (hills.empty() || high < -0.15f || x < 0 || y < 0 || x >= Around::kSize || y >= Around::kSize) return std::array<float, 4>{};
        return hills[std::size_t(y * Around::kSize + x)];
    };
    V below{};
    const bool on_ground = dot(from, from) < 1.01f * 1.01f;
    const auto outside = [&](V d) {
        const auto h = hill(d);
        const V c = (on_ground ? dot(d, up) > 0 : !through_air(from, d).ground) ? look_up(d) : below;
        return h[3] > 0.5f ? V{h[0], h[1], h[2]} : c;
    };
    // (Under a roof the engine lays a light from all sides over the whole picture, by the world's own upright.)
    const float roofed = clamp01(indoors[3]);
    const auto look = [&](V d) { return outside(d) * (1 - roofed) + V{indoors[0], indoors[1], indoors[2]} * (roofed * (0.15f + 0.25f * clamp01(d[1] * 0.5f + 0.5f))); };
    constexpr int kRays = 512;
    const auto ray = [&](int i) { const float z = 1 - (float(i) + 0.5f) * 2 / float(kRays), r = std::sqrt(1 - z * z), a = float(i) * 2.3999632f; return V{r * std::cos(a), r * std::sin(a), z}; };
    V above{};
    for (int i = 0; i < kRays; i++) if (const V d = ray(i); dot(d, up) > 0) above = above + outside(d) * (4 * dot(d, up) / float(kRays)); // over pi
    below = ground * (above + wide(light.color) * (light.strength * std::max(dot(light.towards, up), 0.f) / std::numbers::pi_v<float>));
    for (int i = 0; i < kRays; i++) {
        const V d = ray(i), c = look(d);
        for (std::size_t k = 0; k < 3; k++) for (std::size_t a = 0; a < 4; a++) p.ambient[k][a] += c[k] * (a < 3 ? 2 * d[a] : 1) / float(kRays);
        for (std::size_t k = 0; k < 3; k++) p.upright[k] += c[k] * 1.25f * (1.5f * dot(d, up) * dot(d, up) - 0.5f) / float(kRays);
    }
    for (int k = 0; k < SkyPicture::kRough; k++) for (int y = 0; y < SkyPicture::kSide; y++) for (int x = 0; x < SkyPicture::kSide; x++) {
        float u = (float(x) + 0.5f) / SkyPicture::kSide * 2 - 1, v = (float(y) + 0.5f) / SkyPicture::kSide * 2 - 1;
        const float high = 1 - std::abs(u) - std::abs(v);
        if (high < 0) { const float a = u; u = (1 - std::abs(v)) * (a < 0 ? -1.f : 1.f), v = (1 - std::abs(a)) * (v < 0 ? -1.f : 1.f); }
        const V d = normal(side * u + p.forward * v + up * high);
        const V a = normal(cross(std::abs(d[2]) < 0.9f ? V{0, 0, 1} : V{1, 0, 0}, d)), b = cross(d, a);
        const float rough = float(k) / (SkyPicture::kRough - 1), a2 = rough * rough * rough * rough;
        const int rays = k ? 24 : 1;
        V sum{};
        float all = 0;
        for (int i = 0; i < rays; i++) { // (GGX's)
            const float u = (float(i) + 0.5f) / float(rays), c = k ? std::sqrt((1 - u) / (1 + (a2 - 1) * u)) : 1, s = std::sqrt(std::max(1 - c * c, 0.f)), turn = float(i) * 2.3999632f;
            const V h = d * c + a * (s * std::cos(turn)) + b * (s * std::sin(turn)), l = h * (2 * c) - d;
            const float w = k ? dot(l, d) : 1;
            if (w > 0) sum = sum + look(l) * w, all += w;
        }
        sum = sum * (1 / std::max(all, 1e-4f));
        p.mirrored[std::size_t((k * SkyPicture::kSide + y) * SkyPicture::kSide + x)] = {half(sum[0]), half(sum[1]), half(sum[2]), 0};
    }
    return p;
}

} // namespace nms
