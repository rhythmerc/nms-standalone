#pragma once

// The last of the game's picture, after its color tables: from light in ACEScg's primaries to what is shown. The same for every scene, so a table is made once.

#include <array>
#include <cstdint>
#include <vector>

namespace nms {

// By the logarithm the game's tables are in (light.glsl, shown), from kFrom to kTo each way: half floats, light as shown (a display's, before its gamma of 2.2).
struct Film {
    static constexpr int kSize = 48;
    static constexpr float kFrom = 0.0729055f, kTo = 0.77f;
    std::vector<std::array<std::uint16_t, 4>> half;
};
Film film();
std::array<float, 3> filmed(const std::array<float, 3>& acescg); // the same without the table

} // namespace nms
