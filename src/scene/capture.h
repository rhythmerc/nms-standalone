#pragma once

// A frame that tools/recomp/runtime/scene.c wrote down (NMS_SCENE), read back: to work on the renderer without the game.

#include "render/math3d.h"
#include "scene/sky.h"

#include <map>
#include <memory>

namespace nms {

struct Picture { std::uint32_t format = 0, width = 0, height = 0, levels = 0, layers = 0, depth = 1; std::span<const std::byte> bytes; }; // VkFormat; level by level, 16-aligned

class Capture : public Memory {
public:
    explicit Capture(const char* file); // throws std::runtime_error
    bool read(Address at, void* to, std::size_t size) const override;
    std::span<const std::byte> buffer(std::uint64_t which) const;
    Picture picture(std::uint64_t which) const;
    struct Shape { std::vector<gt3r::render::Vec3> points; std::vector<std::uint32_t> triangles; float radius = 0; }; // within the mesh
    Shape shape(const Item& i) const;
    Scene scene() const;
    Sky sky(const std::array<float, 3>& eye) const { Sky s = nearest_sky(*this, passes_, eye); s.nebulae = space_; return s; }
    const Sunlight& sunlight() const { return sunlight_; }

private:
    void measure(Scene& s) const;
    struct Call { List list; Address at = 0; std::vector<Buffers> buffers; };
    std::vector<std::byte> file_;
    std::map<Address, std::span<const std::byte>> memory_;
    std::unordered_map<std::uint64_t, std::span<const std::byte>> buffers_;
    std::unordered_map<std::uint64_t, Picture> pictures_;
    std::unordered_map<Address, View> views_; // by call
    std::vector<Call> calls_;
    std::map<std::string, Address> passes_; // materials, by name
    Sunlight sunlight_;
    Space space_;
    float clock_ = -1; // the engine's
    Address of_frame_ = 0;
};

} // namespace nms
