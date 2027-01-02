#include "scene/items.h"

#include <algorithm>
#include <cmath>
#include <bit>
#include <cstdio>
#include <cstring>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

namespace nms {
namespace {

// Names' hashes, as the engine keeps them.
constexpr std::uint64_t kLightLayers = 0xd1e01d4cbd0395f4;
constexpr std::uint64_t kRefraction = 0x4fcca4bee8a240cf; // gRefractionParamsVec4
constexpr std::uint64_t kFlags = 0x89f765c5c28aade; // gDynamicFlags
constexpr std::uint64_t kTint = 0xd1c56a9a05fd4721, kTiles = 0x3b612e0713f73aac;
constexpr std::uint64_t kPlanet = 0xb3b0f3ea38e74c37, kAverage = 0xb65cf0a7a73b2241, kScales = 0x3b612e0713f73aac, kDistances = 0x172581fe7e44b3d1, kPalette = 0x476809c08866f07b;

std::string text(const Memory& memory, Address at) { // a std::string of the engine's: short ones are in place
    char s[16]{};
    const auto length = memory.get<std::uint64_t>(at + 0x10);
    if (length > 200) return {};
    if (length < 16) { memory.read(at, s, 15); return s; }
    std::string out(length, '\0');
    return memory.read(memory.get<Address>(at), out.data(), length) ? out : std::string{};
}

// The image of a picture the game draws into, by the engine's number for it (0x141945f70): beside its table of buffers.
std::uint64_t target(const Memory& memory, std::uint32_t n) {
    const auto all = memory.get<Address>(0x146f08f40) + 0xaa8;
    if (n > memory.get<std::uint32_t>(all + 0x89c)) return 0;
    const std::uint32_t k = n - 1, first = memory.get<std::uint32_t>(all + 0x898), later = k - first;
    const Address at = k < first ? memory.get<Address>(all + 8) + 0x1858ull * k : memory.get<Address>(all + 0x18 + 16ull * (later >> 10)) + 0x1858ull * (later & 1023);
    return memory.get<std::uint64_t>(at + 0xab0);
}
// The image in one of a material's places for pictures.
std::uint64_t picture_at(const Memory& memory, Address place) {
    const auto texture = memory.get<Address>(place + 0x48);
    const auto drawn = texture ? memory.get<std::uint32_t>(texture + 0x1e0) : 0; // (one that the game draws itself, as the display's)
    return drawn ? target(memory, drawn) : texture ? memory.get<std::uint64_t>(texture + 0x268) : 0;
}

} // namespace

bool Material::hashed() const { return std::popcount(variant) >= 16; } // (no shader has as many features)
std::array<float, 2> Material::slid(float time) const {
    if (flags & kSlides) return {scroll[0], scroll[1]};
    if (!(flags & kSteps) || time <= 0 || scroll[0] <= 0 || scroll[1] <= 0) return {};
    const float part = scroll[3] > 0 ? std::floor(scroll[3]) : std::fmod(std::floor(time * scroll[2]), std::min(std::floor(1 / (scroll[0] * scroll[1])), 10000.0f));
    const float x = part * scroll[0], row = std::floor(x);
    return {(x - row) / time, (row * scroll[1] - std::floor(row * scroll[1])) / time};
}

bool wanted(const List& l) {
    if (l.casts() || l.around() || l.panel() || l.body() || l.globe() || l.ring()) return true;
    if (l.context == "LIT_FORWARD" && l.pass == 5) return false; // (again what 6 drew into the light, for how it moves and faces)
    if (l.kind == List::Particles || l.kind == List::Emitters) return (l.context.starts_with("MBOIT_") && !l.context.starts_with("MBOIT_ACM")) // (at High the engine draws them twice: how much they cover, then their colors)
        || l.context == "TRANSLUCENT_SOFT" || l.context == "TRNSLCNT_ADDITIVE" || l.context == "HEAVYAIR_SOFT"; // (at Low and Medium once)
    if (l.kind == List::Lines) return l.context == "LIGHTING";
    if (l.kind == List::Grids) return l.context == "SUBSTANCES";
    if (l.galaxy()) return true;
    if (l.kind == List::Stars) return l.context == "PSTREAM_SYSTEM";
    if (l.kind == List::ManyOfOne) return l.context == "LIT_DEFER_INSTANCE" || l.context == "LIT_DEFER_ZE_INSTANCE" || l.context == "LIT_DEFER" || l.context == "LIT_DEFER_ZE";
    return l.kind == List::Ground ? l.context == "LIT_DEFER_STC_T_SPLIT" || l.context == "LIT_DEF_F_STC_T_SPLIT" || l.context == "LIT_DEFER_TESS" || l.context == "LIT_DEFER" || l.rocks()
                    : l.context == "LIT_DEFER" || l.context == "LIT_DEFER_ZE" || l.context == "LIT_FORWARD" || l.context == "LIT_FORWARD_WITH_MASK" || l.context == "MBOIT_LIT_FWD" || l.context == "LIT_FRWD_REFR"; // (the last two: glass, the last in VR and where the engine has no MBOIT)
}

bool nothing_of(const Item& i, const Scene& scene) {
    if (i.fade == 170 || i.fade == 0) return true;
    const auto& p = scene.materials.at(i.material).past;
    const float long_ = std::hypot(p[0], p[1], p[2]);
    if (long_ == 0) return p[3] < 0; // (so the game hides what is the player's own on their back)
    return i.radius > 0 && p[0] * i.world[12] + p[1] * i.world[13] + p[2] * i.world[14] - p[3] - long_ * i.radius > 0.05f;
}

bool moved(const Item& i, const Scene& scene) {
    if (i.world != i.was) return true;
    const auto now = scene.bones.begin() + i.bones;
    return i.bone_rows && !std::equal(now, now + i.bone_rows, now + i.bone_rows);
}

Item mesh_item(const Memory& memory, Address entry, const Mesh& mesh) {
    Item i;
    memory.read(entry, i.world.data(), sizeof i.world);
    for (const int w : {3, 7, 11}) i.world[std::size_t(w)] = 0; // (where the engine keeps something else)
    i.world[15] = 1;
    memory.read(entry + 0x70, i.was.data(), sizeof i.was);
    for (const int w : {3, 7, 11}) i.was[std::size_t(w)] = 0;
    i.was[15] = 1;
    i.mesh = mesh;
    i.material = memory.get<Address>(entry + 0x60);
    i.count = memory.get<std::uint32_t>(entry + 0xd0);
    i.wide = !(memory.get<std::uint8_t>(entry + 0xdf) & 0x40);
    return i;
}

void add_bones(const Memory& memory, Address entry, Scene& scene, Item& item) {
    const auto rows = memory.get<Address>(entry + 0xc8);
    const std::uint32_t count = memory.get<std::uint16_t>(entry + 0xdc);
    if (!rows || !count || item.mesh.joints_at == ~0u || item.mesh.weights_at == ~0u) return;
    const std::size_t at = scene.bones.size();
    scene.bones.resize(at + 2 * count);
    if (memory.read(rows, &scene.bones[at], 32 * count)) item.bones = std::uint32_t(at), item.bone_rows = count;
    else scene.bones.resize(at);
}

static bool same_draw(const Many& a, const Many& b) {
    return a.arguments_at == b.arguments_at && a.numbers_at == b.numbers_at && a.arguments == b.arguments && a.numbers == b.numbers && a.which == b.which && a.item.mesh.places == b.item.mesh.places
        && a.item.mesh.indices == b.item.mesh.indices && a.item.mesh.vertices == b.item.mesh.vertices && a.item.count == b.item.count && a.item.material == b.item.material && a.item.world == b.item.world && a.moved == b.moved;
}

Many many_item(const Memory& memory, Address entry, const Mesh& mesh, std::span<const std::byte> record) {
    struct { std::uint64_t which, numbers, arguments; std::uint32_t numbers_at, arguments_at; float moved[3]; std::uint32_t flags; } r{};
    std::memcpy(&r, record.data(), std::min(sizeof r, record.size()));
    Many m;
    m.item = mesh_item(memory, entry, mesh);
    m.which = r.which, m.numbers = r.numbers, m.arguments = r.arguments, m.numbers_at = r.numbers_at, m.arguments_at = r.arguments_at;
    std::copy_n(r.moved, 3, m.moved.begin());
    if (r.flags & 2) m.item.world = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    else for (std::size_t k = 0; k < 3; k++) m.item.world[12 + k] -= r.moved[k];
    if (!r.which || !r.numbers || !r.arguments) m.item.count = 0;
    return m;
}

Item ground_item(const Memory& memory, Address entry, std::uint64_t vertices) {
    Item i;
    memory.read(entry, i.world.data(), sizeof i.world);
    for (const int w : {3, 7, 11}) i.world[std::size_t(w)] = 0;
    i.world[15] = 1;
    i.mesh.vertices = vertices, i.mesh.stride = 24;
    i.material = memory.get<Address>(entry + 0x60);
    return i;
}

bool mesh_layout(const Memory& memory, Address entry, Mesh& mesh) {
    const auto geometry = memory.get<Address>(entry + 0xc0);
    const auto count = memory.get<std::uint32_t>(geometry + 0x488);
    if (!geometry || !count || count > 16) return false;
    mesh.stride = memory.get<std::uint32_t>(geometry + 0x48c);
    bool found = false;
    for (std::uint32_t k = 0; k < count; k++) { // elements of 12 bytes: whether instanced, OpenGL's type, normalized, offset, meaning, size
        const Address e = geometry + 0x498 + 12 * k;
        const auto what = memory.get<std::uint8_t>(e + 10);
        if (what == 11) mesh.frame_at = memory.get<std::uint8_t>(e + 9), found = true;
        if (what == 4) mesh.color_at = memory.get<std::uint8_t>(e + 9);
        if (what == 5) mesh.joints_at = memory.get<std::uint8_t>(e + 9);
        if (what == 6) mesh.weights_at = memory.get<std::uint8_t>(e + 9);
    }
    return found;
}

static const Material& known_material(const Memory& memory, Address at, Scene& s) { // read once
    const auto [m, fresh] = s.materials.try_emplace(at);
    if (fresh) m->second = material_of(memory, at);
    return m->second;
}

// The engine's record of an emitter of a planet's weather, for drawing: how many at +0x50; at +0x60, +0x70 and +0x80 their places, sizes and colors, two of each, and at +0x94 which.
static Emitter emitter_of(const Memory& memory, Address at, Scene& s) {
    Emitter e;
    const auto count = memory.get<std::uint32_t>(at + 0x50), which = memory.get<std::uint32_t>(at + 0x94);
    if (!count || count > 0x10000 || which > 1) return e;
    std::vector<std::array<float, 4>> all[3];
    for (std::size_t k = 0; k < 3; k++) {
        const auto from = memory.get<Address>(at + 0x60 + 0x10 * k + 8 * which);
        all[k].resize(count);
        if (!from || !memory.read(from, all[k].data(), count * sizeof all[k][0])) return e;
    }
    e.material = memory.get<Address>(at + 0xe0), e.air = true;
    const Material& m = known_material(memory, e.material, s);
    if (const auto more = memory.get<Address>(at + 0xd0)) e.soft = memory.get<float>(more + 0xd4);
    for (std::size_t i = 0; i < count; i++) {
        const auto &p = all[0][i], &size = all[1][i], &c = all[2][i]; // (size: half a side, degrees, seconds)
        if (!(size[0] > 0) || !(c[3] * m.own > 0.0026f)) continue; // (not a number: not alive)
        Particle q{{p[0], p[1], p[2]}, size[0], {0, 0, 0, std::min(c[3], 1.f) * m.own}, size[1] * 0.0174533f, m.scroll[0] > 0 ? size[2] * m.scroll[2] : 0, size[0]};
        for (std::size_t k = 0; k < 3; k++) q.color[k] = std::copysign(std::pow(std::abs(c[k]), std::abs(c[k]) > 1 ? 2.4f : 2.2f), c[k]);
        e.particles.push_back(q);
    }
    return e;
}

// An emitter's node: its material at +0x190, how many at +0x1a0, at +0x350, +0x358 and +0x360 their places in the world, sizes and colors, 16 bytes each;
// at +0x178 what it was made from.
static Emitter emitter_node(const Memory& memory, Address entry, Address at, const float* moved, Scene& s) {
    Emitter e;
    const auto count = memory.get<std::uint32_t>(at + 0x1a0);
    if (!count || count > 0x1000) return e;
    std::vector<std::array<float, 4>> all[3];
    for (std::size_t k = 0; k < 3; k++) {
        const auto from = memory.get<Address>(at + (k == 0 ? 0x350u : k == 1 ? 0x358u : 0x360u));
        all[k].resize(count);
        if (!from || !memory.read(from, all[k].data(), count * sizeof all[k][0])) return e;
    }
    e.material = memory.get<Address>(at + 0x190);
    const Material& m = known_material(memory, e.material, s);
    const auto made = memory.get<Address>(at + 0x178);
    const auto number = [&](Address o) { return memory.get<std::uint32_t>(made + o); };
    e.soft = memory.get<float>(made + 0x5b8);
    for (std::size_t k = 0; k < 2; k++) e.off[k] = 1 - 2 * memory.get<float>(made + 0xc0 + 4 * k);
    std::array<float, 16> world{}, origin{};
    memory.read(entry, world.data(), sizeof world);
    const unsigned stands = number(0x540) & 15, turning = number(0x544) & 3;
    const bool facing = stands == 0 || stands == 7;
    if (!facing && !memory.get<std::uint8_t>(made + 0x5e7)) memory.read(at + 0x270, world.data(), 48);
    memory.read(at + 0x330, origin.data(), 12);
    const auto axis = [&](int k, float sign) { std::array<float, 3> a{}; const float* w = &world[4 * std::size_t(k)]; const float l = std::sqrt(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]); for (std::size_t c = 0; c < 3; c++) a[c] = l > 0 ? sign * w[c] / l : 0; return a; };
    if (!facing) {
        static constexpr struct { int across; float a; int up; float u; } ways[] = {{2, 1, 1, 1}, {0, 1, 2, -1}, {0, -1, 1, 1}, {2, -1, 1, 1}, {0, 1, 2, 1}, {0, 1, 1, 1}};
        const auto& w = ways[stands <= 6 ? stands - 1 : 0]; // (8 and 9 go by the wind: not yet)
        e.stands = turning ? Emitter::Turning : Emitter::Fixed, e.across = axis(w.across, w.a), e.up = axis(w.up, w.u);
        e.edge = memory.get<float>(made + 0x564) / 180;
    }
    const float scale = facing ? std::sqrt(world[0] * world[0] + world[1] * world[1] + world[2] * world[2]) : 1;
    const bool square = memory.get<float>(made + 0x290) != 0 || number(0x278) != 0, by_life = number(0x584) == 2 || number(0x584) == 3;
    for (std::size_t i = 0; i < count; i++) {
        const auto &p = all[0][i], &size = all[1][i], &c = all[2][i]; // (size: half its width, degrees, seconds or how much of its life, half its height)
        if (!(size[0] > 0) || !(c[3] * m.own > 0.0026f)) continue; // (not a number: not alive)
        Particle q;
        for (std::size_t k = 0; k < 3; k++) q.at[k] = p[k] - (origin[k] - moved[k]), q.color[k] = std::copysign(std::pow(std::abs(c[k]), std::abs(c[k]) > 1 ? 2.4f : 2.2f), c[k]);
        q.color[3] = std::min(c[3], 1.f) * m.own, q.turned = size[1] * 0.0174533f;
        q.size = scale * size[0] * (number(0x5d0) == 1 && i % 2 == 0 ? -1.f : 1.f), q.tall = scale * (square ? size[0] : size[3]) * (number(0x5d4) == 1 && i / 2 % 2 == 0 ? -1.f : 1.f);
        if (m.scroll[0] > 0) q.picture = size[2] * (by_life ? 1 / (m.scroll[0] * m.scroll[1]) - 1 : m.scroll[2]);
        if (number(0x584) == 3) q.picture = std::floor(q.picture);
        e.particles.push_back(q);
    }
    return e;
}

// A beam's node: its material at +0x40; at +0x80 eight corners, 48 bytes each: where the end is and the beam's length, where the other end is and its width,
// and the color, where the signs say which corner it is; at +0x210 where its places are seen from.
static Line line_node(const Memory& memory, Address at, const float* moved) {
    Line l;
    std::array<float, 12> c{};
    std::array<float, 3> origin{};
    if (!memory.read(at + 0x80, c.data(), sizeof c) || !memory.read(at + 0x210, origin.data(), sizeof origin)) return l;
    const bool last = std::signbit(c[9]);
    for (std::size_t k = 0; k < 3; k++) (last ? l.to : l.from)[k] = c[k] - origin[k] + moved[k], (last ? l.from : l.to)[k] = c[4 + k] - origin[k] + moved[k];
    l.length = c[3], l.width = c[7];
    for (std::size_t k = 0; k < 4; k++) l.color[k] = std::abs(c[8 + k]) - 1;
    l.shakes = memory.get<float>(at + 0x228);
    const auto material = memory.get<Address>(at + 0x40);
    each_value(memory, material, [&](std::uint64_t, std::string_view n, const std::array<float, 4>& v) {
        if (n == "gLaserParamsVec4") l.how = v;
        if (n == "gTextureParamsVec4") l.bolt = v;
        if (n == "gAdditionalParamsVec4") l.more = v;
    });
    each_picture(memory, material, [&](std::string_view n, std::uint64_t image) {
        if (n == "gDiffuseMap") l.picture = image;
        if (n == "gEffectMap") l.lightning = image;
        if (n == "gNoiseMap") l.noise = image;
    });
    return l;
}

static Grid grid_node(const Memory& memory, Address entry, Address at, const Buffers& b) {
    Grid g;
    memory.read(entry, g.world.data(), sizeof g.world);
    for (const int w : {3, 7, 11}) g.world[std::size_t(w)] = 0;
    g.world[15] = 1;
    g.corners = b.vertices, g.indices = b.indices, g.count = memory.get<std::uint32_t>(at + 0x58);
    const auto material = memory.get<Address>(at + 0x40);
    each_value(memory, material, [&](std::uint64_t, std::string_view n, const std::array<float, 4>& v) {
        if (n == "gScanParamsPosVec4") g.from = v;
        if (n == "gScanParamsCfg1Vec4") g.now = v;
        if (n == "gScanParamsCfg2Vec4") g.spots = v;
    });
    each_picture(memory, material, [&](std::string_view n, std::uint64_t image) { if (n == "gDiffuseMap") g.picture = image; });
    return g;
}

// The node of the galaxy's points: how many of the stars, the haze and the dark clouds at +0x5c, 16 bits each; at +0x70 the drift and the time, at +0x80 the fade.
static Galaxy galaxy_node(const Memory& memory, Address at, const Buffers& b) {
    Galaxy g;
    const auto many = memory.get<std::array<std::uint16_t, 3>>(at + 0x5c);
    g.stars = {b.vertices, many[0]}, g.haze = {b.places, many[1]}, g.dark = {b.indices, many[2]};
    const auto now = memory.get<std::array<float, 6>>(at + 0x70);
    g.drift = {now[0], now[1], now[2]}, g.time = now[3], g.fade = {now[4], now[5]};
    each_picture(memory, memory.get<Address>(at + 0x40), [&](std::string_view n, std::uint64_t image) {
        if (n == "gDistortMap") g.wave = image;
        if (n == "gFieldMap") g.spot = image;
        if (n == "gPlasmaMap") g.plasma = image;
        if (n == "gStarSparkleMap") g.sparkle = image;
        if (n == "gFlareMap") g.flare = image;
        if (n == "gStarBirthMap") g.birth = image;
    });
    return g;
}

// A shader's numbers by name: in the resource at +0x1c8 where they begin and end, 0x60 bytes each: at +0x34 how many, at +0x38 where, at +0x50 the name's hash.
static bool number_of(const Memory& memory, Address resource, std::string_view name, std::array<float, 4>* to, std::uint32_t count) {
    std::uint64_t hash = 0x1505;
    for (const char c : name.substr(0, 31)) hash = hash * 33 + std::uint64_t(c);
    const auto from = memory.get<Address>(resource + 0x1c8), end = memory.get<Address>(resource + 0x1d0);
    if (end - from < 0x60 * 256) for (Address u = from; u < end; u += 0x60)
        if (memory.get<std::uint64_t>(u + 0x50) == hash) return memory.get<std::uint32_t>(u + 0x34) >= count && memory.read(memory.get<Address>(u + 0x38), to, count * sizeof *to);
    return false;
}
Address number_at(const Memory& memory, Address resource, std::string_view name) {
    std::uint64_t hash = 0x1505;
    for (const char c : name.substr(0, 31)) hash = hash * 33 + std::uint64_t(c);
    const auto kind = memory.get<std::uint32_t>(resource + 8);
    if (kind == 7) {
        const auto from = memory.get<Address>(resource + 0x1f8), end = memory.get<Address>(resource + 0x200);
        if (end - from < 0x40 * 64) for (Address c = from; c < end; c += 0x40) {
            char has[64]{};
            if (memory.read(memory.get<Address>(c + 0x30), has, sizeof has - 1) && has == name) return c + 0x10;
        }
    } else if (kind == 6) {
        const auto from = memory.get<Address>(resource + 0x1c8), end = memory.get<Address>(resource + 0x1d0);
        if (end - from < 0x60 * 256) for (Address u = from; u < end; u += 0x60)
            if (memory.get<std::uint64_t>(u + 0x50) == hash) return memory.get<Address>(u + 0x38);
    }
    return 0;
}
bool Effects::reads() const { return low[0] > 0.002f || low[3] > 0.002f || std::abs(std::abs(low[2]) - 0.5f) < 0.499f || hit[0] > 0.002f || hit[1] > 0.002f || hit[3] > 0; }
Effects effects_of(const Memory& memory, Address material) {
    Effects e;
    each_value(memory, material, [&](std::uint64_t, std::string_view n, const std::array<float, 4>& v) {
        if (n == "gVignetteVec4") e.edges = v;
        if (n == "gUILowHealthVignetteVec4") e.low = v;
        if (n == "gCriticalHitPointsVec4") e.hit = v;
        if (n == "gFrontendFlashColourVec4") e.fade = v;
    });
    each_picture(memory, material, [&](std::string_view n, std::uint64_t image) {
        if (n == "gUIFullscreenEffect") e.effect = image;
        if (n == "gUIFullscreenNormal") e.bumps = image;
        if (n == "gUIFullScreenRefraction") e.clear = image;
        if (n == "gUICamoEffect") e.camouflage = image;
        if (n == "gUICamoNormal") e.camouflage_bumps = image;
    });
    return e;
}

bool of_galaxy(const Memory& memory, Address r) {
    std::array<float, 4> any{};
    return r && !(r & 7) && memory.get<std::uint32_t>(r + 8) == 6 && number_of(memory, r, "gBGColourScales", &any, 1);
}
bool rims_of(const Memory& memory, Address r, Rims& to) {
    return r && !(r & 7) && memory.get<std::uint32_t>(r + 8) == 6 && number_of(memory, r, "gaPlanetPositionsVec4", to.at.data(), 6) && number_of(memory, r, "gaPlanetColoursVec4", to.color.data(), 6);
}
void galaxy_colors(const Memory& memory, Address r, Galaxy& g) {
    const auto one = [&](std::string_view name, std::array<float, 4>& to) { return number_of(memory, r, name, &to, 1); };
    g.graded = one("gGalacticScale", g.scale) && one("gBGCellConfig", g.cells) && one("gBGColourScales", g.colors) && one("gBGColourConfig", g.air)
        && one("gCompositeControlBVCG", g.grade) && one("gVignetteLensFlareConfig", g.edge) && number_of(memory, r, "gLargeAreaPrimaryLUT", g.palette.data(), 10);
}

// A node of lines: its material at +0x40; two lists of them, the second kept twice, in turns (+0x54, unless +0x58): how many and where, at +0x84 and +0x88, 16 bytes each.
// A line, 64 bytes: its points, or in pairs that are to be added; its points' colors, or none; a color; how many points; its width; is it seen.
static void path_node(const Memory& memory, Address at, const float* moved, Scene& s) {
    std::uint64_t picture = 0;
    each_picture(memory, memory.get<Address>(at + 0x40), [&](std::string_view n, std::uint64_t image) { if (n == "gDiffuseMap") picture = image; });
    const auto turn = memory.get<std::uint8_t>(at + 0x58) ? 0u : (memory.get<std::uint32_t>(at + 0x54) - 1) & 1;
    for (const Address k : {0u, 1 + 2 * turn}) {
        const auto count = memory.get<std::uint32_t>(at + 0x84 + 16 * k);
        const auto lines = memory.get<Address>(at + 0x88 + 16 * k);
        if (count < 4096) for (std::uint32_t i = 0; i < count; i++) {
            const Address l = lines + 0x40 * i;
            const auto n = memory.get<std::uint32_t>(l + 0x30);
            if (!memory.get<std::uint8_t>(l + 0x38) || n < 2 || n > 4096) continue;
            Path p;
            p.width = memory.get<float>(l + 0x34) * 0.5f, p.picture = picture;
            const auto points = memory.get<Address>(l), pairs = memory.get<Address>(l + 8), colors = memory.get<Address>(l + 0x10);
            const auto color = memory.get<std::array<float, 4>>(l + 0x20);
            p.points.resize(n), p.colors.assign(n, color);
            bool there = true;
            if (points) there = memory.read(points, p.points.data(), n * 16);
            else {
                std::vector<std::array<float, 4>> two(2 * n);
                there = pairs && memory.read(pairs, two.data(), n * 32);
                for (std::uint32_t j = 0; j < n; j++) for (std::size_t c = 0; c < 3; c++) p.points[j][c] = two[2 * j][c] + two[2 * j + 1][c];
            }
            if (colors && memory.read(colors, p.colors.data(), n * 16)) for (auto& c : p.colors) for (std::size_t j = 0; j < 4; j++) c[j] *= color[j];
            for (auto& q : p.points) for (std::size_t c = 0; c < 3; c++) q[c] += moved[c];
            if (there) s.paths.push_back(std::move(p));
        }
    }
}

// Some shaders ask for values of the piece's own (gUserDataVec4).
static std::array<float, 4> times_of(const Memory& memory, Address entry, const Material& m) {
    if (!m.hashed()) return {1, 1, 1, 1};
    const auto v = memory.get<std::array<float, 4>>(entry + 0xb0);
    switch (m.variant) {
    case 0x73a366d5193e9474: return v;                           // the edge of the menu by the hand
    case 0x5d402875fb758465: return {v[0], v[0], v[0], v[0]};    // lamps that are switched
    case 0x7e58eae90bc25839: {                                   // those of lockers, in one of four colors
        std::array<float, 4> c{0.5f, 0.279f, 0.065f, 1};
        const std::array<float, 3> others[] = {{0.174f, 0.736f, 1}, {0.325f, 1, 0.324f}, {1, 0.354f, 0.218f}};
        for (std::size_t o = 0; o < 3; o++) for (std::size_t k = 0; k < 3; k++) c[k] += (others[o][k] - c[k]) * v[o];
        return c;
    }
    case 0x71a33c50a5b6fc86: case 0x600d11e1b173d554: case 0x78edfeb60cdfa78f: case 0x4a1014705af34adb: case 0x49127b982be067c3: case 0x4bc2f7bdb1170d93: return {1, 1, 1, v[3]};
    }
    return {1, 1, 1, 1};
}

void add_entry(const Memory& memory, List::Kind kind, Address entry, Address group, const Buffers& b, std::uint32_t there, Scene& s) {
    if (kind == List::Paths) {
        float moved[3];
        if (b.many.size() < 44) return;
        std::memcpy(moved, &b.many[32], sizeof moved);
        return path_node(memory, group, moved, s);
    }
    if (kind == List::Stars) {
        if (b.indices) s.galaxy = galaxy_node(memory, group, b); // (else those of a system)
        const std::uint32_t side = memory.get<std::uint32_t>(group + 0x94);
        Stars stars{b.vertices, memory.get<std::uint16_t>(group + 0x5c), side == ~0u ? 0 : side, {}};
        memory.read(entry, stars.turned.data(), sizeof stars.turned);
        for (std::size_t k = 0; k < 16; k++) if (k % 4 == 3 || k > 11) stars.turned[k] = k == 15;
        if (b.indices || side != ~0u) s.stars = stars; else if (stars.places && stars.count) s.neighbors.push_back(stars);
        return;
    }
    if (kind == List::Particles) {
        if (Emitter e = emitter_of(memory, group, s); !e.particles.empty()) s.emitters.push_back(std::move(e));
        return;
    }
    if (kind == List::Emitters) {
        float moved[3];
        if (b.many.size() < 44) return;
        std::memcpy(moved, &b.many[32], sizeof moved);
        if (Emitter e = emitter_node(memory, entry, group, moved, s); !e.particles.empty()) s.emitters.push_back(std::move(e));
        return;
    }
    if (kind == List::Lines) {
        float moved[3];
        if (b.many.size() < 44) return;
        std::memcpy(moved, &b.many[32], sizeof moved);
        if (const Line l = line_node(memory, group, moved); l.length > 0 && l.width > 0 && l.picture) s.lines.push_back(l);
        return;
    }
    if (kind == List::Grids) {
        if (const Grid g = grid_node(memory, entry, group, b); g.corners && g.indices && g.count && g.picture) s.grids.push_back(g);
        return;
    }
    Item i;
    if (kind == List::Ground) {
        i = ground_item(memory, entry, b.vertices), i.count = there;
        if (group) if (const auto n = memory.get<std::uint32_t>(group + 0x50)) i.count = std::min(i.count, n);
    } else {
        Mesh m{b.vertices, b.places, b.indices};
        if (kind == List::ManyOfOne && b.many.size() >= 48 && std::to_integer<unsigned>(b.many[44]) & 1) { // (its flat pictures: no mesh)
            const Many card = many_item(memory, entry, {}, b.many);
            if (!card.item.count || std::any_of(s.cards.begin(), s.cards.end(), [&](const Many& o) { return same_draw(o, card); })) return;
            if (known_material(memory, card.item.material, s).card[0] > 0) s.cards.push_back(card);
            return;
        }
        if (!b.vertices || !b.places || !b.indices || !mesh_layout(memory, entry, m)) return;
        if (kind == List::ManyOfOne) {
            if (b.many.empty()) return;
            Many m2 = many_item(memory, entry, m, b.many);
            if (!m2.item.count) return;
            // The engine's list has an entry for each patch of ground they stand on, all with the same draw; it is made once.
            if (std::any_of(s.many.begin(), s.many.end(), [&](const Many& o) { return same_draw(o, m2); })) return;
            m2.item.decal = known_material(memory, m2.item.material, s).decal;
            s.many.push_back(m2);
            return;
        }
        i = mesh_item(memory, entry, m);
    }
    const Material& its = known_material(memory, i.material, s);
    i.decal = its.decal;
    if (kind == List::Meshes) {
        i.times = times_of(memory, entry, its);
        if (its.painted()) memory.read(entry + 0xb0, i.paint.data(), sizeof i.paint);
        if (its.many_pictures()) i.layer = float(memory.get<std::uint8_t>(entry + 0xdf) & 0x3f);
        i.fade = memory.get<std::uint8_t>(entry + 0xde);
        if (its.skinned()) add_bones(memory, entry, s, i);
    }
    (kind == List::Ground ? s.grounds : s.meshes).push_back(i);
}

void join(Scene& f, Scene&& part, const List& list, const View& view) {
    const auto bones = std::uint32_t(f.bones.size());
    for (Item& i : part.meshes) i.bones += bones;
    f.bones.insert(f.bones.end(), part.bones.begin(), part.bones.end());
    if (f.materials.empty()) std::swap(f.materials, part.materials); else f.materials.merge(part.materials);
    if (list.galaxy()) {
        if (list.kind == List::Stars) f.galaxy = part.galaxy;
        for (Path& p : part.paths) f.paths.push_back(std::move(p));
        return;
    }
    if (list.kind == List::Stars) { if (part.stars.places) f.stars = part.stars; f.neighbors.insert(f.neighbors.end(), part.neighbors.begin(), part.neighbors.end()); return; }
    for (Emitter& e : part.emitters) e.added = list.context.find("_ADD") != std::string::npos, f.emitters.push_back(std::move(e));
    f.lines.insert(f.lines.end(), part.lines.begin(), part.lines.end()), f.grids.insert(f.grids.end(), part.grids.begin(), part.grids.end());
    if (list.kind == List::Particles || list.kind == List::Emitters || list.kind == List::Lines || list.kind == List::Grids) return;
    if (list.panel() || list.body()) {
        auto& to = list.panel() ? f.panels : f.body;
        to.insert(to.end(), part.meshes.begin(), part.meshes.end());
        return;
    }
    if (list.globe() || list.ring()) { // (for each eye, and into more than one picture)
        auto& to = list.globe() ? f.globes : f.rings;
        for (Item& i : part.meshes) i.gas = list.context.find("GASGIANT") != std::string::npos || list.context.find("_GG") != std::string::npos;
        for (const Item& i : part.meshes) if (std::none_of(to.begin(), to.end(), [&](const Item& o) { return o.material == i.material; })) to.push_back(i);
        return;
    }
    if (list.context == "LIT_FORWARD_WITH_MASK") {
        for (Item& i : part.meshes) if (f.materials.at(i.material).ghost_color[3] > 0) i.way = Item::Ghost, f.over.push_back(i);
        return;
    }
    if (list.context == "LIT_FORWARD" || list.context == "MBOIT_LIT_FWD" || list.context == "LIT_FRWD_REFR") {
        for (Item& i : part.meshes) {
            i.way = list.context != "LIT_FORWARD" ? Item::Through : f.materials.at(i.material).shines ? Item::Light : Item::Added;
            f.over.push_back(i);
        }
        return;
    }
    bool decals = false;
    for (Item& i : part.meshes) if (i.decal) { if (decals = true, i.way = Item::Decal; !list.casts() && !list.around()) f.over.push_back(i); }
    if (decals) std::erase_if(part.meshes, [](const Item& i) { return i.decal; });
    std::erase_if(part.many, [](const Many& m) { return m.item.decal; }); // (many of one decal, as in some buildings: not drawn yet)
    std::vector<Item>*meshes = &f.meshes, *grounds = &f.grounds;
    std::vector<Many>* many = &f.many;
    if (list.casts()) {
        if (part.meshes.empty() && part.grounds.empty() && part.many.empty()) return;
        auto c = std::find_if(f.cascades.begin(), f.cascades.end(), [&](const Cascade& o) { return o.view.projection[0] <= view.projection[0]; });
        if (c == f.cascades.end() || c->view.projection[0] != view.projection[0]) c = f.cascades.insert(c, Cascade{view, {}, {}, {}});
        meshes = &c->meshes, grounds = &c->grounds, many = &c->many;
    } else if (list.around()) grounds = &f.around;
    else if (list.rocks()) grounds = &f.rocks;
    else f.view = view, f.cards.insert(f.cards.end(), part.cards.begin(), part.cards.end());
    meshes->insert(meshes->end(), part.meshes.begin(), part.meshes.end());
    many->insert(many->end(), part.many.begin(), part.many.end());
    if (!part.grounds.empty()) { // (its lists have pieces in common)
        static thread_local std::unordered_set<std::uint64_t> had;
        had.clear();
        for (const Item& o : *grounds) had.insert(o.mesh.vertices);
        for (const Item& i : part.grounds) if (had.insert(i.mesh.vertices).second) grounds->push_back(i);
    }
}

View view_of(const Memory& memory, Address call) {
    View v{};
    memory.read(call + 0x250 + 0x8a0, v.view.data(), sizeof v.view);
    memory.read(call + 0x250 + 0x8e0, v.projection.data(), sizeof v.projection);
    return v;
}

std::uint32_t of_pass(const Memory& memory, Address call) { return memory.get<std::uint32_t>(call + 0xf0); }

std::array<View, 2> eyes_of(const Memory& memory, Address frame) {
    std::array<View, 2> eyes{};
    for (std::size_t k = 0; k < 2; k++) {
        std::array<float, 16> there{}; // the eye in the world
        memory.read(frame + 0x1f00 + 0x8a0 * k, there.data(), sizeof there);
        auto& [view, projection] = eyes[k];
        memory.read(frame + 0x1f40 + 0x8a0 * k, projection.data(), sizeof projection);
        for (std::size_t r = 0; r < 3; r++) for (std::size_t c = 0; c < 3; c++) view[4 * c + r] = there[4 * r + c], view[12 + r] -= there[4 * r + c] * there[12 + c];
        view[15] = 1;
        projection[0] *= 2, projection[8] = 2 * projection[8] + (k ? 1.0f : -1.0f); // (they are for halves of a picture)
    }
    return eyes;
}

// Which of a material's values and pictures are wanted, and where: found by their names once, as those stay. (A frame has a few hundred materials in dozens of lists, and
// this is read on the engine's own thread: by the names each time it took it milliseconds.) A material is the same if its name, its shader and all its tables' places are.
namespace {
struct Shape {
    std::array<Address, 6> tables{};
    std::uint64_t variant = 0;
    std::array<char, 0x100> name{};
    std::vector<std::pair<Address, std::array<float, 4> Material::*>> values;
    std::vector<std::pair<Address, std::uint64_t Material::*>> pictures;
    Address own = 0, card = 0, sides = 0, layers = 0, flags = 0;
    bool from_below = false;
};
}
CaveLight cave_light(const Memory& memory) {
    static thread_local struct { Address ground = 0, indoors = 0; std::uint32_t wait = 0; } at; // the shaders
    constexpr auto key = [](std::string_view name) { std::uint64_t h = 0x1505; for (const char c : name.substr(0, 31)) h = h * 33 + std::uint64_t(c); return h; }; // (the engine's: 0x141883da0)
    const auto is = [&](Address t, std::string_view name) {
        char n[48]{};
        return t && memory.get<std::uint32_t>(t + 8) == 6 && memory.read(t + 0xc, n, sizeof n - 1) && name == n;
    };
    const auto value = [&](Address t, std::uint64_t name, std::array<float, 4>& to) { // what the engine has set for a whole shader
        const auto from = memory.get<Address>(t + 0x1c8), end = memory.get<Address>(t + 0x1d0);
        if (!from || end <= from || end - from > 0x60 * 512) return;
        for (Address c = from; c < end; c += 0x60) if (memory.get<std::uint64_t>(c + 0x50) == name) { if (const auto v = memory.get<Address>(c + 0x38)) memory.read(v, to.data(), 16); return; }
    };
    constexpr std::string_view kGround = "SHADERS/TERRAIN.SHADER.BIN", kIndoors = "SHADERS/IMAGEBASEDLIGHTING.SHADER.BIN";
    if (!is(at.ground, kGround) || !is(at.indoors, kIndoors)) { // (looked for now and then: there are tens of thousands of things)
        if (at.wait && at.wait--) return {};
        at = {0, 0, 240};
        const auto all = memory.get<Address>(0x146f08f20);
        const auto list = memory.get<Address>(all + 0x60);
        const auto count = std::min(memory.get<std::uint32_t>(all + 0x5c), 1u << 17);
        for (std::uint32_t k = 0; k < count && !(at.ground && at.indoors); k++) {
            const auto t = memory.get<Address>(list + 8ull * k);
            if (is(t, kGround)) at.ground = t;
            else if (is(t, kIndoors)) at.indoors = t;
        }
        std::fprintf(stderr, "render: the caves' light: %s, %s\n", at.ground ? "found" : "not found", at.indoors ? "found" : "not found");
        if (!at.ground || !at.indoors) return {};
    }
    CaveLight l;
    value(at.ground, key("gAuxLightColourVec4"), l.color), value(at.ground, key("gAuxLightDirectionVec4"), l.along), value(at.indoors, key("gGenericParam1Vec4"), l.indoors);
    return l;
}
Material material_of(const Memory& memory, Address at) {
    Material m;
    struct { std::array<char, 0x100> name{}; std::array<Address, 6> tables{}; } now;
    memory.read(at + 0xc, now.name.data(), now.name.size() - 1);
    std::fill(std::find(now.name.begin(), now.name.end(), '\0'), now.name.end(), '\0');
    memory.read(at + 0x1f8, &now.tables[0], 16), memory.read(at + 0x230, &now.tables[2], 16), memory.read(at + 0x268, &now.tables[4], 16);
    m.name = now.name.data();
    m.variant = memory.get<std::uint64_t>(at + 0x1d0);
    const auto kind = memory.get<std::uint8_t>(at + 0x1cf);
    m.shines = kind == 0x13, m.decal = kind == 0x0c || kind == 0x0d;
    static thread_local std::unordered_map<Address, Shape> known;
    if (known.size() > 8192) known.clear();
    Shape& f = known[at];
    if (f.tables != now.tables || f.variant != m.variant || f.name != now.name) {
        f = {}, f.tables = now.tables, f.variant = m.variant, f.name = now.name;
        f.from_below = m.name.find("/SPACE/") != std::string::npos; // (the mesh says from where its pictures were taken, by a value not found yet: so far only of what floats in space also from below)
        const auto [values, values_end, numbers, numbers_end, pictures, pictures_end] = f.tables;
        if (values_end - values < 0x40 * 64) for (Address c = values; c < values_end; c += 0x40) {
            char n[64]{};
            memory.read(memory.get<Address>(c + 0x30), n, sizeof n - 1);
            const std::string_view name = n;
            const auto which = memory.get<std::uint64_t>(c);
            if (name == "gMaterialParamsVec4") f.values.push_back({c + 0x10, &Material::how});
            if (name == "gMaterialParams2Vec4") f.values.push_back({c + 0x10, &Material::more});
            if (name == "gMaterialSFXVec4") f.values.push_back({c + 0x10, &Material::ghost});
            if (name == "gMaterialSFX2Vec4") f.values.push_back({c + 0x10, &Material::ghost_own});
            if (name == "gMaterialSFXColVec4") f.values.push_back({c + 0x10, &Material::ghost_color});
            if (name == "gDissolveDataVec4") f.values.push_back({c + 0x10, &Material::past});
            if (name == "gUVScrollStepVec4") f.values.push_back({c + 0x10, &Material::scroll});
            if (which == kTint) f.values.push_back({c + 0x10, &Material::tint});
            if (which == kTiles) f.values.push_back({c + 0x10, &Material::tiles});
            if (which == kRefraction && m.variant >> 29 & 1 && !m.hashed()) f.own = c + 0x1c;
            if (name == "gOctahedralImposterDataVec4") f.card = c + 0x10;
            if (name == "gImposterDataVec4") f.sides = c + 0x10;
        }
        if (numbers_end - numbers < 0x38 * 32) for (Address u = numbers; u < numbers_end; u += 0x38) { // (its values that are whole numbers)
            if (memory.get<std::uint64_t>(u) == kLightLayers) f.layers = u + 8;
            if (memory.get<std::uint64_t>(u) == kFlags) f.flags = u + 8;
        }
        if (pictures_end - pictures < 0x68 * 32) for (Address u = pictures; u < pictures_end; u += 0x68) {
            const std::string n = text(memory, u);
            for (const auto& [name, to] : {std::pair<const char*, std::uint64_t Material::*>{"gDiffuseMap", &Material::color}, {"gNormalMap", &Material::normal}, {"gMasksMap", &Material::masks}, {"gColouriseMaskMap", &Material::paints}, {"gSubstanceDiffuseMap", &Material::substance}, {"gSubstanceNormalMap", &Material::substance_normal}})
                if (n == name) f.pictures.push_back({u, to});
        }
    }
    for (const auto& [from, to] : f.values) memory.read(from, (m.*to).data(), sizeof(m.*to));
    if (f.own) m.own = memory.get<float>(f.own);
    if (f.card) memory.read(f.card, m.card.data(), 12);
    if (f.sides) m.card[3] = memory.get<float>(f.sides) * (f.from_below ? -1.f : 1.f);
    if (f.layers) m.layers = memory.get<std::uint32_t>(f.layers);
    if (f.flags) m.flags = memory.get<std::uint32_t>(f.flags), m.panel = memory.get<std::uint32_t>(f.flags + 4), m.whole = (m.panel & (Material::kSeen | Material::kSeenByPicture)) != (Material::kSeen | Material::kSeenByPicture);
    if (!(m.panel & Material::kParts) || !(m.panel & Material::kSeen) || (m.past[3] >= 0 && !m.past[0] && !m.past[1] && !m.past[2])) m.past = {};
    if (!(m.flags & (Material::kSteps | Material::kSlides)) && (m.hashed() || !(m.variant >> 12 & 1))) m.scroll = {};
    for (const auto& [from, to] : f.pictures) m.*to = picture_at(memory, from);
    return m;
}

Ground ground_of(const Memory& memory, Address material) {
    Ground g;
    std::array<float, 4> planet{};
    for (Address c = memory.get<Address>(material + 0x1f8), end = memory.get<Address>(material + 0x200), n = 0; c < end && n < 64; c += 0x40, n++) {
        const auto which = memory.get<std::uint64_t>(c);
        const auto row = memory.get<Address>(c + 0x20);
        if (which == kPlanet) memory.read(c + 0x10, planet.data(), sizeof planet);
        if (which == kScales) memory.read(c + 0x10, g.scales.data(), sizeof g.scales);
        if (which == kDistances) g.distance = memory.get<float>(c + 0x10);
        if (which == kAverage) memory.read(row, g.average.data(), sizeof g.average);
        if (which == kPalette) g.known = memory.read(row, g.palette.data(), sizeof g.palette);
    }
    std::copy_n(planet.begin(), 3, g.planet.begin());
    return g;
}

void each_value(const Memory& memory, Address material, const std::function<void(std::uint64_t, std::string_view, const std::array<float, 4>&)>& tell) {
    const auto from = memory.get<Address>(material + 0x1f8), end = memory.get<Address>(material + 0x200);
    if (end - from < 0x40 * 64) for (Address c = from; c < end; c += 0x40) {
        std::array<float, 4> v{};
        char name[64]{};
        memory.read(c + 0x10, v.data(), sizeof v), memory.read(memory.get<Address>(c + 0x30), name, sizeof name - 1);
        tell(memory.get<std::uint64_t>(c), name, v);
    }
}

void each_picture(const Memory& memory, Address material, const std::function<void(std::string_view, std::uint64_t)>& tell) {
    const auto from = memory.get<Address>(material + 0x268), end = memory.get<Address>(material + 0x270);
    if (end - from < 0x68 * 32) for (Address s = from; s < end; s += 0x68) {
        tell(text(memory, s), picture_at(memory, s));
    }
}

} // namespace nms
