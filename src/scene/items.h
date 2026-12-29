#pragma once

// What the engine hands to its draw functions, read out of its memory: the meshes and pieces of ground it found visible, with
// their materials. The places are build 27085133's (docs/PLAN.md, "The visible objects").

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

namespace nms {

using Address = std::uint64_t;

// The game's memory: its own while it runs, or what tools/recomp/runtime/scene.c wrote down of it.
class Memory {
public:
    virtual ~Memory() = default;
    virtual bool read(Address at, void* to, std::size_t size) const = 0;
    template <class T> T get(Address at) const { T v{}; read(at, &v, sizeof v); return v; }
};

struct Material {
    std::string name;
    std::uint64_t color = 0, normal = 0, masks = 0, substance = 0; // the images (Vulkan's numbers for them); 0: none
    std::array<float, 4> tint{1, 1, 1, 1};
    std::array<float, 4> tiles{};                                  // the ground's: scales of the noise its tiles are mixed by
};

struct Mesh {
    std::uint64_t vertices = 0, places = 0, indices = 0; // buffers; `places`: position and texture coordinates, four half floats each
    std::uint32_t stride = 0, frame_at = 0;              // of `vertices`, and where in one its packed normal is
};

struct Item {
    std::array<float, 16> world;  // column-major
    Mesh mesh;
    std::uint32_t count = 0;      // indices; for the ground vertices, three a triangle
    bool wide = false;            // 32-bit indices
    Address material = 0;
};

struct Ground { // what all of a planet's ground shares
    std::array<std::array<float, 4>, 23> average{}, palette{}; // by tile: hue, saturation, value
    std::array<float, 3> planet{};
    bool known = false;
};

struct View { std::array<float, 16> view, projection; }; // column-major, depth reversed

// One call of a draw function: the entries of its list.
struct List {
    std::string context; // the shaders asked for, e.g. LIT_DEFER
    bool ground = false;
    std::vector<Address> entries;
};

struct Scene {
    View view{};
    std::array<float, 3> sun{}; // towards it
    std::vector<Item> meshes, grounds;
    std::unordered_map<Address, Material> materials;
    Ground ground;
};

bool wanted(const List& list); // of the lists in a frame, those that show the scene once, solid
Item mesh_item(const Memory& memory, Address entry, const Mesh& mesh);
Item ground_item(const Memory& memory, Address entry, std::uint64_t vertices);
bool mesh_layout(const Memory& memory, Address entry, Mesh& mesh); // `stride` and `frame_at`
View view_of(const Memory& memory, Address call);
Material material_of(const Memory& memory, Address material);
// The ground's constants among those its draws were given, by the place of a piece that was drawn.
Ground ground_of(std::span<const std::byte> constants, const Item& piece);

} // namespace nms
