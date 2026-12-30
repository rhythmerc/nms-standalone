#include "scene/lamps.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace nms {
namespace {

constexpr Address kFrame = 0x14724a010; // the engine's count of frames

float half(std::uint32_t h) {
    const int e = h >> 10 & 31, m = h & 1023;
    const float v = e == 0 ? std::ldexp(float(m), -24) : std::ldexp(float(m | 1024), e - 25);
    return h & 0x8000 ? -v : v;
}

} // namespace

std::vector<Lamp> lamps_of(const Memory& memory, Address of_frame) {
    std::vector<Lamp> lamps;
    const auto renderer = memory.get<Address>(of_frame + 0x13d0);
    const auto all = renderer ? memory.get<Address>(renderer + 0x310) : 0;
    if (!all) return lamps;
    // (Each of its buffers is there three times, a frame's after another's, or once.)
    const auto buffer = [&](Address b) { return memory.get<Address>(b + 0x10 + (memory.get<std::uint8_t>(b + 0x28) ? 8 * (memory.get<std::uint64_t>(kFrame) % 3) : 0)); };
    const Address places = buffer(all), colors = buffer(all + 0x30);
    const std::uint32_t count = memory.get<std::uint32_t>(all + 0xf0) + memory.get<std::uint32_t>(all + 0xf4);
    if (!places || !colors || count > 512) return lamps;
    for (std::uint32_t i = 0; i < count; i++) {
        struct { float at[3], reach; std::uint32_t xy, z_up, up, bits; } p{};
        struct { float color[3], strength; } c{};
        if (!memory.read(places + 32ull * i, &p, sizeof p) || !memory.read(colors + 16ull * i, &c, sizeof c)) break;
        const auto fine = [](float v) { return std::isfinite(v) && std::abs(v) < 1e6f; };
        if (!(p.reach > 0) || !(c.strength > 0) || !fine(p.reach) || !fine(c.strength) || !std::all_of(p.at, p.at + 3, fine) || !std::all_of(c.color, c.color + 3, fine)) continue;
        Lamp l;
        std::copy_n(p.at, 3, l.at.begin()), l.reach = p.reach;
        l.along = {half(p.xy & 0xffff), half(p.xy >> 16), half(p.z_up & 0xffff)};
        l.narrow = p.bits >> 13 & 1 ? float(p.bits & 8191) / 8191 : -2.f;
        for (int k = 0; k < 3; k++) l.color[std::size_t(k)] = c.color[k] * c.strength;
        l.falloff = p.bits >> 14 & 3, l.soft = l.narrow > 0 && (p.bits >> 16 & 255) != 255, l.layers = p.bits >> 24 & 15;
        lamps.push_back(l);
    }
    return lamps;
}

LampDepths depths_of(std::span<const Lamp> lamps, std::span<const std::array<float, 3>> eyes) {
    LampDepths d;
    const auto step = [](float away) { return std::clamp(int(std::log2(std::max(away, 1.f)) * (14.f / 3)), 0, LampDepths::kSteps - 1); };
    for (std::size_t i = 0; i < std::min<std::size_t>(lamps.size(), LampTiles::kLamps); i++) {
        for (const auto& eye : eyes) {
            const Lamp& l = lamps[i];
            const float away = std::hypot(l.at[0] - eye[0], l.at[1] - eye[1], l.at[2] - eye[2]), more = l.reach + 0.01f + away * 1e-4f; // (a little more, as the GPU rounds otherwise)
            for (int k = step(away - more); k <= step(away + more); k++) d.of[std::size_t(k)] |= 1u << i;
        }
    }
    return d;
}

LampTiles tiles_of(std::span<const Lamp> lamps, const View& view) {
    LampTiles tiles;
    const auto &v = view.view, &p = view.projection;
    for (std::size_t i = 0; i < std::min<std::size_t>(lamps.size(), LampTiles::kLamps); i++) {
        const Lamp& l = lamps[i];
        float at[3];
        for (std::size_t r = 0; r < 3; r++) at[r] = v[r] * l.at[0] + v[4 + r] * l.at[1] + v[8 + r] * l.at[2] + v[12 + r];
        if (at[2] > l.reach) continue; // behind
        // Its ball's edges, seen from above and from the side: the tangents of their angles.
        const auto range = [&](int axis, int tiles_there, int& first, int& last) {
            constexpr float kRight = std::numbers::pi_v<float> / 2 - 1e-3f;
            const float away = std::hypot(at[axis], at[2]);
            float low = -1, high = 1;
            if (away > l.reach) {
                const float to = std::atan2(at[axis], -at[2]), wide = std::asin(l.reach / away);
                const auto place = [&](float angle, float none) { return std::abs(angle) < kRight ? std::tan(angle) * p[std::size_t(5 * axis)] - p[std::size_t(8 + axis)] : none; };
                if (to - wide > kRight || to + wide < -kRight) { first = 1, last = 0; return; }
                low = place(to - wide, -1), high = place(to + wide, 1);
                if (p[std::size_t(5 * axis)] < 0) std::swap(low, high);
            }
            first = std::max(int(std::floor((low * 0.5f + 0.5f) * float(tiles_there) - 0.1f)), 0), last = std::min(int(std::floor((high * 0.5f + 0.5f) * float(tiles_there) + 0.1f)), tiles_there - 1);
        };
        int x0, x1, y0, y1;
        range(0, LampTiles::kAcross, x0, x1), range(1, LampTiles::kDown, y0, y1);
        for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) tiles.of[std::size_t((LampTiles::kDown - 1 - y) * LampTiles::kAcross + x)] |= 1u << i;
    }
    return tiles;
}

} // namespace nms
