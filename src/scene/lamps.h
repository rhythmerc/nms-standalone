#pragma once

// The lamps near the player, as the engine packs them for its own light pass each frame (docs/PLAN.md, "Lamps").

#include "scene/items.h"

namespace nms {

// `of_frame`: what a call's memory points to at kOfFrame.
constexpr Address kOfFrame = 0x110;
std::vector<Lamp> lamps_of(const Memory& memory, Address of_frame);

// Which lamps reach which part of the screen: a bit for each of the first 32.
struct LampTiles {
    static constexpr int kAcross = 32, kDown = 18, kLamps = 32;
    std::array<std::uint32_t, kAcross * kDown> of{};
};
LampTiles tiles_of(std::span<const Lamp> lamps, const View& view); // its first row is the picture's top

} // namespace nms
