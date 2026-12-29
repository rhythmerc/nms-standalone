#include "scene/items.h"

#include <algorithm>
#include <cstring>

namespace nms {
namespace {

// Names' hashes, as the engine keeps them.
constexpr std::uint64_t kTint = 0xd1c56a9a05fd4721, kTiles = 0x3b612e0713f73aac;

std::string text(const Memory& memory, Address at) { // a std::string of the engine's: short ones are in place
    char s[16]{};
    const auto length = memory.get<std::uint64_t>(at + 0x10);
    if (length > 200) return {};
    if (length < 16) { memory.read(at, s, 15); return s; }
    std::string out(length, '\0');
    return memory.read(memory.get<Address>(at), out.data(), length) ? out : std::string{};
}

} // namespace

bool wanted(const List& l) {
    return l.ground ? l.context == "LIT_DEFER_STC_T_SPLIT" || l.context == "LIT_DEF_F_STC_T_SPLIT" || l.context == "LIT_DEFER_TESS" || l.context == "LIT_DEFER"
                    : l.context == "LIT_DEFER" || l.context == "LIT_DEFER_ZE";
}

Item mesh_item(const Memory& memory, Address entry, const Mesh& mesh) {
    Item i;
    memory.read(entry, i.world.data(), sizeof i.world);
    for (const int w : {3, 7, 11}) i.world[std::size_t(w)] = 0; // (where the engine keeps something else)
    i.world[15] = 1;
    i.mesh = mesh;
    i.material = memory.get<Address>(entry + 0x60);
    i.count = memory.get<std::uint32_t>(entry + 0xd0);
    i.wide = !(memory.get<std::uint8_t>(entry + 0xdf) & 0x40);
    return i;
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
    for (std::uint32_t k = 0; k < count; k++) { // elements of 12 bytes: whether instanced, OpenGL's type, normalized, offset, meaning, size
        const Address e = geometry + 0x498 + 12 * k;
        if (memory.get<std::uint8_t>(e + 10) == 11) { mesh.frame_at = memory.get<std::uint8_t>(e + 9); return true; }
    }
    return false;
}

View view_of(const Memory& memory, Address call) {
    View v{};
    memory.read(call + 0x250 + 0x8a0, v.view.data(), sizeof v.view);
    memory.read(call + 0x250 + 0x8e0, v.projection.data(), sizeof v.projection);
    return v;
}

Material material_of(const Memory& memory, Address at) {
    Material m;
    char name[0x100]{};
    memory.read(at + 0xc, name, sizeof name - 1);
    m.name = name;
    const auto constants = memory.get<Address>(at + 0x1f8), constants_end = memory.get<Address>(at + 0x200);
    if (constants_end - constants < 0x40 * 64) for (Address c = constants; c < constants_end; c += 0x40) {
        const auto which = memory.get<std::uint64_t>(c);
        if (which == kTint) memory.read(c + 0x10, m.tint.data(), sizeof m.tint);
        if (which == kTiles) memory.read(c + 0x10, m.tiles.data(), sizeof m.tiles);
    }
    const auto samplers = memory.get<Address>(at + 0x268), samplers_end = memory.get<Address>(at + 0x270);
    if (samplers_end - samplers < 0x68 * 32) for (Address s = samplers; s < samplers_end; s += 0x68) {
        const auto texture = memory.get<Address>(s + 0x48);
        const auto image = texture ? memory.get<std::uint64_t>(texture + 0x268) : 0;
        const std::string n = text(memory, s);
        if (n == "gDiffuseMap") m.color = image;
        else if (n == "gNormalMap") m.normal = image;
        else if (n == "gMasksMap") m.masks = image;
        else if (n == "gSubstanceDiffuseMap") m.substance = image;
    }
    return m;
}

Ground ground_of(std::span<const std::byte> constants, const Item& piece) {
    // The terrain shaders' block: the piece's matrix, the planet's place, the tiles' colors in the picture and on this planet.
    enum { kPlace = 256 + 48, kPlanet = 400, kAverage = 1152, kPalette = 1520, kSize = 2112 };
    Ground g;
    for (std::size_t at = 0; at + kSize <= constants.size(); at += 16) {
        if (std::memcmp(constants.data() + at + kPlace, piece.world.data() + 12, 12)) continue;
        std::memcpy(g.planet.data(), constants.data() + at + kPlanet, sizeof g.planet);
        std::memcpy(g.average.data(), constants.data() + at + kAverage, sizeof g.average);
        std::memcpy(g.palette.data(), constants.data() + at + kPalette, sizeof g.palette);
        g.known = std::any_of(g.palette.begin(), g.palette.end(), [](const auto& c) { return c[2] > 0; });
        if (g.known) break;
    }
    return g;
}

} // namespace nms
