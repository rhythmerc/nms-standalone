#pragma once

// The galaxy as the game shows it while it loads and on its map (scene/items.h, Galaxy): haze, dark clouds, stars and lines, in both eyes at once.

#include "scene/items.h"

#include <SDL3/SDL_gpu.h>

namespace gt3r::render { class GpuContext; struct EyeViews; }

namespace nms {

class Resources;

class GalaxyPicture {
public:
    GalaxyPicture(gt3r::render::GpuContext& gpu, SDL_GPUTextureFormat format, bool srgb, int width, int height); // of the targets, which have two layers; throws std::runtime_error
    ~GalaxyPicture();
    GalaxyPicture(const GalaxyPicture&) = delete;
    GalaxyPicture& operator=(const GalaxyPicture&) = delete;
    // Scene::galaxy and Scene::paths, into all of `target`. False: its points are not there, and nothing was done.
    bool draw(SDL_GPUCommandBuffer* cmd, const Scene& scene, Resources& resources, const gt3r::render::EyeViews& views, SDL_GPUTexture* target);

private:
    enum Kind { Haze, Soft, Ground, Dark, Stars, Lines, Shown, kKinds };
    SDL_GPUGraphicsPipeline* make(SDL_GPUShader* vertex, SDL_GPUShader* fragment, SDL_GPUTextureFormat to, bool points, SDL_GPUBlendOp op, bool blended);
    gt3r::render::GpuContext& gpu_;
    SDL_GPUDevice* device_;
    bool srgb_;
    int width_, height_;
    SDL_GPUGraphicsPipeline* pipelines_[kKinds]{};
    SDL_GPUTexture *haze_ = nullptr, *soft_ = nullptr, *picture_ = nullptr; // the picture: as a display shows it, before it goes into the target
    SDL_GPUSampler *wrapped_ = nullptr, *clamped_ = nullptr;
};

} // namespace nms
