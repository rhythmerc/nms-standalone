#pragma once

// A frame that tools/recomp/runtime/scene.c wrote down (NMS_SCENE), read back: to work on the renderer without the game.

#include "scene/items.h"

#include <map>
#include <memory>

namespace nms {

struct Picture { std::uint32_t format = 0, width = 0, height = 0, levels = 0, layers = 0; std::span<const std::byte> bytes; }; // VkFormat; level by level, 16-aligned

class Capture : public Memory {
public:
    explicit Capture(const char* file); // throws std::runtime_error
    bool read(Address at, void* to, std::size_t size) const override;
    std::span<const std::byte> buffer(std::uint64_t which) const;
    Picture picture(std::uint64_t which) const;
    Scene scene() const;

private:
    struct Buffers { std::uint64_t vertices, indices, places; };
    struct Call { List list; Address at = 0; std::vector<Buffers> buffers; std::span<const std::byte> constants; };
    std::vector<std::byte> file_;
    std::map<Address, std::span<const std::byte>> memory_;
    std::unordered_map<std::uint64_t, std::span<const std::byte>> buffers_;
    std::unordered_map<std::uint64_t, Picture> pictures_;
    std::unordered_map<Address, View> views_; // by call
    std::vector<Call> calls_;
};

} // namespace nms
