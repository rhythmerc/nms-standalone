#pragma once

// The glow round bright things. The scene's shaders write what is bright into bright() beside their colors; make() blurs it, and the next frame's
// shaders add picture() to their light, before the color tables: so it needs no pass over the whole picture of its own.

#include <SDL3/SDL_gpu.h>

#include <array>

namespace gt3r::render { class GpuContext; }

namespace nms {

class Glow {
public:
    static int passes(bool smaller) { return smaller ? 9 : 11; } // of make()
    static constexpr SDL_GPUTextureFormat kFormat = SDL_GPU_TEXTUREFORMAT_R11G11B10_UFLOAT;
    Glow(gt3r::render::GpuContext& gpu, SDL_GPUShader* vertex, int width, int height, int eyes = 1); // eyes 2: both in one pass, each in a layer of every picture; throws std::runtime_error
    ~Glow();
    Glow(const Glow&) = delete;
    Glow& operator=(const Glow&) = delete;
    SDL_GPUTexture* bright() const { return bright_; }
    SDL_GPUTexture* picture() const { return finished_[first_][now_]; } // a quarter of its size a side, or an eighth; of the whole view, whatever part of bright() was drawn
    // `turned`: for each eye, by columns, from a place of the view (-1..1, up, and 1) to where that direction was in the last one (x, y, times w): most of the last glow stays, there.
    // `smaller`: it begins with an eighth of the size a side.
    using Turned = std::array<std::array<float, 12>, 2>;
    void make(SDL_GPUCommandBuffer* cmd, const SDL_Rect& part, const Turned& turned, bool smaller = false);
    bool made() const { return made_; }

private:
    static constexpr int kLevels = 5; // a fourth, an eighth, ... a 64th
    struct Size { int w, h; };
    void step(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* from, Size whole, const SDL_Rect& part, SDL_GPUTexture* to, int kind, float times, float keep, const Turned* turned = nullptr);
    SDL_GPUDevice* device_;
    Size size_;
    int eyes_;
    bool made_ = false;
    SDL_GPUTexture *bright_ = nullptr, *strength_ = nullptr;
    std::array<SDL_GPUTexture*, kLevels + 1> pictures_{}; // (0: none), then the levels
    std::array<std::array<SDL_GPUTexture*, 2>, 2> finished_{}; // this frame's and the last one's; for make() as it is and for `smaller`
    std::size_t now_ = 0, first_ = 0;
    std::array<Size, kLevels> sizes_{};
    SDL_GPUShader* fragment_ = nullptr;
    SDL_GPUGraphicsPipeline *mixed_ = nullptr, *strong_ = nullptr;
    SDL_GPUSampler* sampler_ = nullptr;
};

} // namespace nms
