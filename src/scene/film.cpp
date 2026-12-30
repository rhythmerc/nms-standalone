#include "scene/film.h"

#include "scene/sky.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace nms {
namespace {

using V = std::array<float, 3>;
constexpr int kHues = 360;

// Oklab (Björn Ottosson's), from and to linear Rec. 709.
V lab(const V& c) {
    const float l = std::cbrt(0.4122214708f * c[0] + 0.5363325363f * c[1] + 0.0514459929f * c[2]), m = std::cbrt(0.2119034982f * c[0] + 0.6806995451f * c[1] + 0.1073969566f * c[2]),
                s = std::cbrt(0.0883024619f * c[0] + 0.2817188376f * c[1] + 0.6299787005f * c[2]);
    return {0.2104542553f * l + 0.7936177850f * m - 0.0040720468f * s, 1.9779984951f * l - 2.4285922050f * m + 0.4505937099f * s, 0.0259040371f * l + 0.7827717662f * m - 0.8086757660f * s};
}
V rgb(const V& c) {
    const auto cube = [](float x) { return x * x * x; };
    const float l = cube(c[0] + 0.3963377774f * c[1] + 0.2158037573f * c[2]), m = cube(c[0] - 0.1055613458f * c[1] - 0.0638541728f * c[2]), s = cube(c[0] - 0.0894841775f * c[1] - 1.2914855480f * c[2]);
    return {4.0767416621f * l - 3.3077115913f * m + 0.2309699292f * s, -1.2684380046f * l + 2.6097574011f * m - 0.3413193965f * s, -0.0041960863f * l - 0.7034186147f * m + 1.7076147010f * s};
}

// By hue: how saturated (over lightness) a color of Rec. 709's can be, and how many times that one of ACEScg's.
struct Limits {
    std::array<std::array<float, 2>, kHues + 1> of{};
    Limits() {
        for (int h = 0; h <= kHues; h++) {
            const float a = float(h) * 2 * std::numbers::pi_v<float> / kHues, x = std::cos(a), y = std::sin(a);
            const auto most = [&](bool wider) {
                float s = 0;
                for (float step = 0.05f; step > 1e-5f; step /= 2) for (;;) {
                    V c = rgb({1, (s + step) * x, (s + step) * y});
                    if (wider) c = wide(c);
                    if (std::min({c[0], c[1], c[2]}) < 0 || s > 8) break;
                    s += step;
                }
                return s;
            };
            of[std::size_t(h)][0] = most(false), of[std::size_t(h)][1] = most(true) / of[std::size_t(h)][0];
        }
    }
    std::array<float, 2> at(float turn) const {
        const float h = (turn - std::floor(turn)) * kHues;
        const auto i = std::min(std::size_t(h), std::size_t(kHues - 1));
        const float f = h - float(i);
        return {std::lerp(of[i][0], of[i + 1][0], f), std::lerp(of[i][1], of[i + 1][1], f)};
    }
};

V squeezed(const V& c) { // what a display cannot show brought in: the last tenth of the way to its most makes room for all that is beyond
    static const Limits limits;
    const V o = lab(c);
    const float chroma = std::hypot(o[1], o[2]);
    if (o[0] <= 1e-6f || chroma <= 1e-8f) return c;
    const auto [most, beyond] = limits.at(std::atan2(o[2], o[1]) / (2 * std::numbers::pi_v<float>));
    const float full = chroma / (o[0] * most);
    if (full <= 0.9f) return c;
    const float k = 0.1f / std::sqrt(std::clamp(beyond, 1.001f, 2.5f) - 1), now = std::min(k * std::sqrt(0.25f * k * k + full - 0.9f) - 0.5f * k * k + 0.9f, 1.f);
    return rgb({o[0], o[1] * now / full, o[2] * now / full});
}
float curved(float x) {
    // The game smooths edges with quick approximations of sRGB's curve there and back, which are not quite each other's reverse: near black there is less.
    const float t = x / (1 + x), a = std::sqrt(t), b = std::sqrt(a), e = std::max(0.662002687f * a + 0.684122060f * b - 0.323583601f * std::sqrt(b) - 0.0225411470f * t, 0.f);
    const float u = e * (e * (e * 0.305306011f + 0.682171111f) + 0.012522878f);
    x = std::max(u / std::max(1 - u, 1e-6f), 0.f);
    return std::clamp(((x * (0.22f * x + 0.03f) + 0.002f) / (x * (0.22f * x + 0.3f) + 0.06f) - 1 / 30.f) * 2.49283f, 0.f, 1.f); // Hable's
}

} // namespace

V filmed(const V& c) {
    const V d{1.704858f * c[0] - 0.621716f * c[1] - 0.083299f * c[2], -0.130076f * c[0] + 1.140735f * c[1] - 0.010559f * c[2], -0.023964f * c[0] - 0.128975f * c[1] + 1.153014f * c[2]};
    const V s = squeezed(d);
    return {curved(std::max(s[0], 0.f)), curved(std::max(s[1], 0.f)), curved(std::max(s[2], 0.f))};
}

Film film() {
    Film f;
    constexpr int N = Film::kSize;
    f.half.resize(std::size_t(N * N * N));
    std::array<float, N> light;
    for (int i = 0; i < N; i++) {
        const float x = std::lerp(Film::kFrom, Film::kTo, float(i) / float(N - 1));
        light[std::size_t(i)] = std::max(x <= 0.1552511f ? (x - 0.0729055f) / 10.5402377f : std::exp2(x * 17.52f - 9.72f), 0.f);
    }
    for (std::size_t b = 0; b < N; b++) for (std::size_t g = 0; g < N; g++) for (std::size_t r = 0; r < N; r++) {
        const V c = filmed({light[r], light[g], light[b]});
        f.half[(b * N + g) * N + r] = {half(c[0]), half(c[1]), half(c[2]), 0};
    }
    return f;
}

} // namespace nms
