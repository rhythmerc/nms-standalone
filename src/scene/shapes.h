#pragma once

// What a mesh of the game's is like, from the bytes of its buffers.

#include "render/math3d.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace nms {

struct Shape { std::vector<gt3r::render::Vec3> points; std::vector<std::uint32_t> triangles; float radius = 0; }; // within the mesh; the radius about its own middle, 0,0,0

// `places`: 16 bytes a corner, its place first, half floats. Empty if there are fewer indices than `count`, or one names a corner that is not there.
Shape shape_of(std::span<const std::byte> places, std::span<const std::byte> indices, std::uint32_t count, bool wide);
float reach_of(std::span<const std::byte> corners, std::size_t stride); // the farthest corner's distance from the middle
float reach_of(std::span<const std::byte> corners, std::size_t stride, const gt3r::render::Vec3& along); // only how far that way
// Its triangles where details closer together than its width over `across` are one; `known` false: not worth it, there are nearly as many. (None at all: it is too small to be seen.)
struct Coarser { std::vector<std::uint32_t> triangles; bool known = false; };
Coarser coarser(const Shape& shape, int across);
float largest_axis(const std::array<float, 16>& matrix); // how many times larger it makes a thing, at the most
constexpr float kBent = 1.5f; // and how much farther than its shape a thing may reach that its bones move

} // namespace nms
