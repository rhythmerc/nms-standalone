#include "scene/holes.h"

#include <algorithm>
#include <bit>
#include <cstring>

namespace nms {

namespace {

struct Block {
    std::uint64_t low = 0, high = 0;
    unsigned bits(unsigned at, unsigned count) const {
        const std::uint64_t v = at >= 64 ? high >> (at - 64) : at ? low >> at | high << (64 - at) : low;
        return unsigned(v & ((1ull << count) - 1));
    }
};
Block read(const std::byte* p, std::size_t size) { Block b; std::memcpy(&b, p, size); return b; }

// The least alpha that one of its texels may have: those between two ends lie between them.
float least_bc1(const Block& b) {
    if (b.bits(0, 16) > b.bits(16, 16)) return 1;
    for (unsigned k = 0; k < 16; k++) if (b.bits(32 + 2 * k, 2) == 3) return 0;
    return 1;
}
float least_bc3(const Block& b) {
    const unsigned a = b.bits(0, 8), c = b.bits(8, 8);
    if (a <= c) for (unsigned k = 0; k < 16; k++) if (b.bits(16 + 3 * k, 3) == 6) return 0;
    return float(std::min(a, c)) / 255;
}
float least_bc7(const Block& b) {
    const auto two = [&](unsigned at, unsigned bits) { return float(std::min(b.bits(at, bits), b.bits(at + bits, bits))) / float((1u << bits) - 1); };
    switch (const unsigned mode = unsigned(std::countr_zero(b.low | 1ull << 63)); mode) {
    case 0: case 1: case 2: case 3: return 1;
    case 4: { const unsigned turned = b.bits(5, 2); return turned ? two(8 + (turned - 1) * 10, 5) : two(38, 6); } // (alpha may have changed places with a color)
    case 5: { const unsigned turned = b.bits(6, 2); return turned ? two(8 + (turned - 1) * 14, 7) : two(50, 8); }
    case 6: return float(std::min(b.bits(49, 7) << 1 | b.bits(63, 1), b.bits(56, 7) << 1 | b.bits(64, 1))) / 255;
    case 7: {
        unsigned least = 63;
        for (unsigned k = 0; k < 4; k++) least = std::min(least, b.bits(74 + 5 * k, 5) << 1 | b.bits(94 + k, 1));
        return float(least) / 63;
    }
    default: return 0;
    }
}

} // namespace

bool has_holes(std::uint32_t format, std::uint32_t width, std::uint32_t height, std::span<const std::byte> bytes) {
    constexpr float kLeast = kHole + 0.01f;
    float (*least)(const Block&) = nullptr;
    std::size_t size = 16;
    switch (format) {
    case 131: case 132: return false; // BC1 without alpha
    case 133: case 134: least = least_bc1, size = 8; break;
    case 137: case 138: least = least_bc3; break;
    case 145: case 146: least = least_bc7; break;
    default: return true;
    }
    const std::size_t blocks = std::size_t((width + 3) / 4) * ((height + 3) / 4);
    if (!blocks || bytes.size() < blocks * size) return true;
    for (std::size_t k = 0; k < blocks; k++) if (least(read(&bytes[k * size], size)) < kLeast) return true;
    return false;
}

} // namespace nms
