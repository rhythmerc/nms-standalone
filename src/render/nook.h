#pragma once

// How much is free above a place, for grass and the ground under it: one pass over the last frame's depth at a sixth of the size a side (shaders/nook.frag),
// each picture mixed into the one before, and looked up at the grass's corners. The engine's render/occlusion.h is for every surface, by its own direction and with contact
// shadows; a Quest 3 took 2 ms of 29 for it.

#include "render/math3d.h"

#include <SDL3/SDL_gpu.h>

#include <array>
#include <cstdint>

namespace gt3r::render { class GpuContext; }

namespace nms {

class Nook {
public:
    static constexpr int kSmaller = 6;
    Nook(gt3r::render::GpuContext& gpu, SDL_GPUShader* vertex, int width, int height, int eyes); // throws std::runtime_error
    ~Nook();
    Nook(const Nook&) = delete;
    Nook& operator=(const Nook&) = delete;
    struct Eye { gt3r::render::Mat4 projection, view; gt3r::render::Vec3 up; }; // how the depth was seen; up: in the world
    // `part`: of `depth`, width x height of it.
    void make(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* depth, int width, int height, const SDL_Rect& part, const Eye* eyes, float around, float strength);
    SDL_GPUTexture* picture() const { return pictures_[now_]; } // of the whole view
    void shifted(const gt3r::render::Mat4& back); // the world's origin moved
    void restart() { made_ = false; }

private:
    SDL_GPUDevice* device_;
    int w_, h_, eyes_;
    bool made_ = false;
    std::size_t now_ = 0;
    std::uint32_t frame_ = 0;
    std::array<SDL_GPUTexture*, 2> pictures_{};
    std::array<gt3r::render::Mat4, 2> seen_{}; // of picture(): from the world to it
    SDL_GPUShader* fragment_ = nullptr;
    SDL_GPUGraphicsPipeline* pipeline_ = nullptr;
    SDL_GPUSampler *nearest_ = nullptr, *smooth_ = nullptr;
};

} // namespace nms
