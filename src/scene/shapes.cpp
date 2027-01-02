#include "scene/shapes.h"

#include "render/simplify.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace nms {

static gt3r::render::Vec3 place(const std::byte* at) { // three half floats
    const auto value = [](std::uint16_t x) { const int e = x >> 10 & 31, m = x & 1023; const float v = e ? std::ldexp(float(m | 1024), e - 25) : std::ldexp(float(m), -24); return x & 0x8000 ? -v : v; };
    std::uint16_t h[3];
    std::memcpy(h, at, sizeof h);
    return {value(h[0]), value(h[1]), value(h[2])};
}

Shape shape_of(std::span<const std::byte> places, std::span<const std::byte> indices, std::uint32_t count, bool wide) {
    const std::size_t each = wide ? 4 : 2, points = places.size() / 16;
    Shape s;
    if (indices.size() < count * each) return s;
    s.triangles.resize(count);
    for (std::size_t k = 0; k < count; k++) {
        std::memcpy(&s.triangles[k], &indices[k * each], each);
        if (s.triangles[k] >= points) return {};
    }
    s.points.resize(points);
    for (std::size_t k = 0; k < points; k++) s.points[k] = place(&places[k * 16]);
    for (const std::uint32_t k : s.triangles) s.radius = std::max(s.radius, gt3r::render::length(s.points[k]));
    return s;
}

float reach_of(std::span<const std::byte> corners, std::size_t stride) {
    float r = 0;
    for (std::size_t at = 0; at + stride <= corners.size(); at += stride) r = std::max(r, gt3r::render::length(place(&corners[at])));
    return r;
}

float reach_of(std::span<const std::byte> corners, std::size_t stride, const gt3r::render::Vec3& along) {
    float r = 0;
    for (std::size_t at = 0; at + stride <= corners.size(); at += stride) r = std::max(r, gt3r::render::dot(place(&corners[at]), along));
    return r;
}

Coarser coarser(const Shape& shape, int across) {
    if (shape.triangles.empty()) return {};
    Coarser c{gt3r::render::simplified(shape.points, shape.triangles, 2 * shape.radius / float(across)), true};
    if (c.triangles.size() * 5 > shape.triangles.size() * 4) return {};
    return c;
}

float largest_axis(const std::array<float, 16>& m) {
    float w = 0;
    for (std::size_t c = 0; c < 3; c++) w = std::max(w, std::hypot(m[4 * c], m[4 * c + 1], m[4 * c + 2]));
    return w;
}

} // namespace nms
