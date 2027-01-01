#pragma once

// The game's display and menus: meshes in the world with a picture each, which the game draws itself (NanoVG) at a size of its own.
// They go over the finished picture, after the upscaler, so their text is as sharp as the eyes are; only the player's body can hide them.

#include "render/lenses.h"
#include "scene/items.h"

#include <SDL3/SDL_gpu.h>

#include <array>
#include <map>
#include <span>

namespace gt3r::render { class GpuContext; struct EyeViews; }

namespace nms {

class Resources;

class Panels {
public:
    Panels(gt3r::render::GpuContext& gpu, SDL_GPUTextureFormat format, bool srgb, int width, int height, int eyes); // throws std::runtime_error
    ~Panels();
    Panels(const Panels&) = delete;
    Panels& operator=(const Panels&) = delete;
    // Scene::panels, hidden by Scene::body, into `target`. `clear`: over black, else over what is there. `views`: without jitter.
    // `effects`: under them, over the whole picture; `before`: that picture, if they need it (Effects::reads), and nothing is in `target` yet.
    void draw(SDL_GPUCommandBuffer* cmd, const Scene& scene, Resources& resources, const gt3r::render::EyeViews& views, SDL_GPUTexture* target, bool clear,
              const Effects* effects = nullptr, SDL_GPUTexture* before = nullptr);
    void shown(int width, int height) { shown_w_ = width, shown_h_ = height; } // as much of the target is drawn, at its top left (0: all)
    static constexpr std::uint32_t kTiles = 16; // of an eye's view, a side (effects.vert)
    gt3r::render::Lenses::Numbers lenses; // what of the views is seen: only there are effects laid
    int empty = 0; // so many draws of nothing, for the driver to draw directly, not in tiles (Cuts::empty)
    int drawn = 0, left_out = 0; // of the last draw(); left out: their pictures or meshes were not there

private:
    SDL_GPUGraphicsPipeline* pipeline(bool picture, const Mesh* skinned);
    void lay(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass, const Effects& effects, Resources& resources, SDL_GPUTexture* before);
    SDL_GPUBuffer* rows(SDL_GPUCommandBuffer* cmd, std::span<const std::array<float, 4>> bones);
    gt3r::render::GpuContext& gpu_;
    SDL_GPUDevice* device_;
    SDL_GPUTextureFormat format_;
    bool srgb_;
    int width_, height_, eyes_, shown_w_ = 0, shown_h_ = 0;
    SDL_GPUShader *vertex_ = nullptr, *skinned_ = nullptr, *fragment_ = nullptr, *none_ = nullptr;
    std::map<std::array<std::uint32_t, 4>, SDL_GPUGraphicsPipeline*> pipelines_;
    SDL_GPUGraphicsPipeline* effects_[2]{}; // the second one reads
    SDL_GPUSampler* sampler_ = nullptr;
    SDL_GPUTexture* depth_ = nullptr;
    SDL_GPUBuffer* rows_ = nullptr;
    SDL_GPUBuffer* nothing_ = nullptr; // `empty` draws of it
    SDL_GPUTransferBuffer* rows_up_ = nullptr;
    std::uint32_t rows_room_ = 0; // bytes
};

} // namespace nms
