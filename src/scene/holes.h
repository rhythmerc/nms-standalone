#pragma once

// Whether a picture has holes: texels whose alpha falls under what our shaders take for one. Without any, what it is on is solid and
// needs no look at it for its depth (and no `discard`, which costs a tiled GPU its early rejection).

#include <cstddef>
#include <cstdint>
#include <span>

namespace nms {

constexpr float kHole = 0.35f; // as in shaders/mesh.frag and shadow.frag

// The largest level of a picture's first layer, `format` as Vulkan numbers it. True also where it is not known: another format, too few bytes.
bool has_holes(std::uint32_t format, std::uint32_t width, std::uint32_t height, std::span<const std::byte> bytes);

} // namespace nms
