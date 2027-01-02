#pragma once

// For tests (NMS_TUNE): our shaders can be changed while the game runs, instead of a start that takes minutes. Beside the tune file, swap/<number>.spv
// stands for the shader built in whose bytes have that number (64-bit FNV-1a); tools/quest/shaders.sh puts them there, and then swap/now, which has all made again.
// Only what a shader does may change: not what is bound to it.

#include "render/gpu_context.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

namespace nms {

inline std::filesystem::path swap_folder() {
    const char* const tune = std::getenv("NMS_TUNE");
    return tune ? std::filesystem::path(tune).parent_path() / "swap" : std::filesystem::path();
}

inline gt3r::render::ShaderCode swapped(const unsigned char* code, std::size_t size) {
    static std::map<std::uint64_t, std::vector<unsigned char>> kept; // (a shader is made from them at once, but by whom they are still read is not ours to know)
    if (const auto folder = swap_folder(); !folder.empty()) {
        std::uint64_t number = 0xcbf29ce484222325u;
        for (std::size_t k = 0; k < size; k++) number = (number ^ code[k]) * 0x100000001b3u;
        char name[32];
        std::snprintf(name, sizeof name, "%016llx.spv", static_cast<unsigned long long>(number));
        if (std::ifstream in(folder / name, std::ios::binary); in) {
            auto& v = kept[number];
            v.assign(std::istreambuf_iterator<char>(in), {});
            if (!v.empty() && v.size() % 4 == 0) return {v.data(), v.size(), nullptr, nullptr, nullptr, nullptr};
        }
    }
    return {code, size, nullptr, nullptr, nullptr, nullptr};
}

} // namespace nms
